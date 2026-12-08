"""extrai_slots.py — lê o cartão SD da câmera (sistema de arquivos de slots, firmware/fs)
e salva cada foto como PNG.

Uso:
    py pc/extrai_slots.py cartao.img                  # imagem do cartão (arquivo)
    py pc/extrai_slots.py cartao.img --saida fotos/   # pasta de saída (padrão: resultados/cartao)
    py pc/extrai_slots.py \\\\.\\PhysicalDrive2         # o cartão direto (Windows, como administrador)
    py pc/extrai_slots.py cartao.img --listar         # só lista, sem salvar

Para achar o número do disco no Windows: PowerShell -> Get-Disk (o cartão aparece com o
tamanho dele). Cuidado para não escolher o disco do sistema; este script só LÊ.

Mais simples, sem tirar o cartão da placa: no monitor serial, mande "LISTA" e "SLOT n";
a placa manda a foto pelo USB e o placa.py a salva em capturas/.

Formato (ver firmware/fs/fs.h; tudo little-endian):
    bloco 0: "PDICAMFS" | versão u32 | w u16 | h u16 | fmt u8 | 3 x pad | blocos_por_slot u32 |
             n_slots u32 | bloco_tabela u32 | blocos_tabela u32 | bloco_slots u32 | crc32 u32
    tabela:  n_slots x u32 (nº de sequência, 0 = livre)
    slot:    bloco de cabeçalho (56 B usados) + pixels
"""

import argparse
import os
import struct
import sys
import zlib

import numpy as np

BLOCO = 512
SUPER = struct.Struct("<8sIHHB3xIIIII")      # 40 bytes + crc32
CAB = struct.Struct("<4sIHHBBHIII3ii2i")     # 52 bytes + crc32
FMT_BAYER8, FMT_RGB16, FMT_RGB888, FMT_RGB565 = range(4)
BYTES_PX = {FMT_BAYER8: 1, FMT_RGB16: 6, FMT_RGB888: 3, FMT_RGB565: 2}
MODOS = ["ISP completo", "Crua", "Sem WB", "Sem contraste", "Sem gama"]  # app.c


class Cartao:
    def __init__(self, caminho):
        self.f = open(caminho, "rb", buffering=0)

    def le(self, bloco, n=1):
        # dispositivos crus no Windows só aceitam leituras alinhadas em blocos
        self.f.seek(bloco * BLOCO)
        dados = b""
        while len(dados) < n * BLOCO:
            pedaco = self.f.read(n * BLOCO - len(dados))
            if not pedaco:
                break
            dados += pedaco
        return dados.ljust(n * BLOCO, b"\0")

    def fecha(self):
        self.f.close()


def le_super(c):
    b = c.le(0)
    campos = SUPER.unpack(b[:SUPER.size])
    crc = struct.unpack("<I", b[SUPER.size:SUPER.size + 4])[0]
    if campos[0] != b"PDICAMFS" or crc != zlib.crc32(b[:SUPER.size]):
        return None
    nomes = ("assinatura", "versao", "w", "h", "fmt", "blocos_por_slot", "n_slots",
             "bloco_tabela", "blocos_tabela", "bloco_slots")
    return dict(zip(nomes, campos))


def le_tabela(c, sb):
    dados = c.le(sb["bloco_tabela"], sb["blocos_tabela"])
    return list(struct.unpack(f"<{sb['n_slots']}I", dados[:4 * sb["n_slots"]]))


def le_slot(c, sb, slot, seq_tabela):
    """Devolve (cabeçalho dict, pixels bytes, problema str ou None)."""
    inicio = sb["bloco_slots"] + slot * sb["blocos_por_slot"]
    b = c.le(inicio)
    campos = CAB.unpack(b[:CAB.size])
    crc_cab = struct.unpack("<I", b[CAB.size:CAB.size + 4])[0]
    (magico, seq, w, h, fmt, modo, _, n, crc, tempo, g0, g1, g2, preto, c0, c1) = campos
    cab = {"seq": seq, "w": w, "h": h, "fmt": fmt, "modo": modo, "n_bytes": n, "crc": crc,
           "tempo_ms": tempo, "ganhos_wb": (g0 / 1000, g1 / 1000, g2 / 1000),
           "preto": preto / 1000, "contraste": (c0 / 1000, c1 / 1000)}
    if magico != b"SLOT" or crc_cab != zlib.crc32(b[:CAB.size]):
        return cab, None, "cabeçalho inválido"
    if seq != seq_tabela:
        return cab, None, f"sequência {seq} != {seq_tabela} da tabela"
    if n > (sb["blocos_por_slot"] - 1) * BLOCO:
        return cab, None, "tamanho inválido"
    pixels = c.le(inicio + 1, (n + BLOCO - 1) // BLOCO)[:n]
    if zlib.crc32(pixels) != crc:
        return cab, pixels, "CRC dos pixels não confere"
    return cab, pixels, None


def para_rgb(cab, pixels):
    w, h, fmt = cab["w"], cab["h"], cab["fmt"]
    if fmt == FMT_RGB565:
        v = np.frombuffer(pixels, "<u2").reshape(h, w).astype(np.uint32)
        r, g, b = (v >> 11) & 31, (v >> 5) & 63, v & 31
        return np.stack([r * 255 // 31, g * 255 // 63, b * 255 // 31], axis=2).astype(np.uint8)
    if fmt == FMT_RGB888:
        return np.frombuffer(pixels, np.uint8).reshape(h, w, 3)
    if fmt == FMT_BAYER8:
        return np.frombuffer(pixels, np.uint8).reshape(h, w)
    raise ValueError(f"formato {fmt} não suportado")


def le_cartao(caminho):
    """Lê tudo: devolve (superbloco, [(slot, cab, pixels, problema), ...]) em ordem de sequência."""
    c = Cartao(caminho)
    try:
        sb = le_super(c)
        if sb is None:
            return None, []
        tabela = le_tabela(c, sb)
        fotos = []
        for slot, seq in sorted(enumerate(tabela), key=lambda t: t[1]):
            if seq:
                fotos.append((slot, *le_slot(c, sb, slot, seq)))
        return sb, fotos
    finally:
        c.fecha()


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("cartao", help="arquivo .img ou dispositivo (ex.: \\\\.\\PhysicalDrive2)")
    ap.add_argument("--saida", default=os.path.join(os.path.dirname(__file__), "..",
                                                    "resultados", "cartao"))
    ap.add_argument("--listar", action="store_true", help="só lista as fotos")
    args = ap.parse_args()

    sb, fotos = le_cartao(args.cartao)
    if sb is None:
        sys.exit("Não achei o superbloco 'PDICAMFS': o cartão não foi formatado pela câmera.")
    print(f"Cartão: {sb['n_slots']} slots de {sb['blocos_por_slot']} blocos "
          f"({sb['w']}x{sb['h']}, formato {sb['fmt']}); {len(fotos)} foto(s)")
    if not args.listar:
        os.makedirs(args.saida, exist_ok=True)
    for slot, cab, pixels, problema in fotos:
        modo = MODOS[cab["modo"]] if cab["modo"] < len(MODOS) else str(cab["modo"])
        linha = (f"  slot {slot:3d}  seq {cab['seq']:5d}  {cab['w']}x{cab['h']}  "
                 f"t={cab['tempo_ms'] / 1000:.1f}s  modo: {modo}  "
                 f"WB {cab['ganhos_wb'][0]:.3f}/{cab['ganhos_wb'][1]:.3f}/{cab['ganhos_wb'][2]:.3f}")
        if problema:
            linha += f"  [{problema}]"
        print(linha)
        if args.listar or pixels is None:
            continue
        import matplotlib.image
        nome = os.path.join(args.saida, f"foto_{cab['seq']:05d}.png")
        rgb = para_rgb(cab, pixels)
        matplotlib.image.imsave(nome, rgb, **({"cmap": "gray"} if rgb.ndim == 2 else {}))
    if fotos and not args.listar:
        print("Salvas em", os.path.abspath(args.saida))


if __name__ == "__main__":
    main()
