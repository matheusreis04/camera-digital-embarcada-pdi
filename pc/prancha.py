"""prancha.py — monta uma prancha com imagens lado a lado e o histograma RGB de cada uma.

Baseado no visualize.py do protótipo (firmware/prototipo_isp_modular), mas aceita
qualquer lista de arquivos e usa matplotlib em vez de Pillow.

Uso:
    py pc/prancha.py a.ppm b.png c.bmp -o comparacao.png
    py pc/prancha.py firmware/isp/teste/saida/*_final.ppm -o finais.png --colunas 3

Formatos: PPM (P6), PGM (P5) e o que o matplotlib abrir (PNG, BMP, JPG).
O título de cada painel é o nome do arquivo (ou use --titulos "A" "B" ...).
"""

import argparse
import math
import os

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402
import numpy as np  # noqa: E402


def le_pnm(caminho):
    """Lê PPM P6 / PGM P5 de 8 bits (com comentários '#') e devolve um array RGB uint8."""
    with open(caminho, "rb") as f:
        dados = f.read()
    campos, pos = [], 0
    while len(campos) < 4:
        while dados[pos:pos + 1].isspace():
            pos += 1
        if dados[pos:pos + 1] == b"#":
            pos = dados.index(b"\n", pos) + 1
            continue
        fim = pos
        while not dados[fim:fim + 1].isspace():
            fim += 1
        campos.append(dados[pos:fim])
        pos = fim
    tipo, w, h, maximo = campos[0], int(campos[1]), int(campos[2]), int(campos[3])
    if maximo != 255 or tipo not in (b"P5", b"P6"):
        raise ValueError(f"{caminho}: só PPM/PGM binário de 8 bits")
    canais = 3 if tipo == b"P6" else 1
    px = np.frombuffer(dados, np.uint8, w * h * canais, pos + 1).reshape(h, w, canais)
    return np.repeat(px, 3, axis=2) if canais == 1 else px


def le_imagem(caminho):
    if caminho.lower().endswith((".ppm", ".pgm", ".pnm")):
        return le_pnm(caminho)
    img = plt.imread(caminho)
    if img.dtype != np.uint8:  # PNG vem em float 0..1
        img = np.round(np.clip(img, 0, 1) * 255).astype(np.uint8)
    if img.ndim == 2:
        img = np.repeat(img[..., None], 3, axis=2)
    return img[..., :3]


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("imagens", nargs="+")
    ap.add_argument("-o", "--saida", default="prancha.png")
    ap.add_argument("--colunas", type=int, default=0, help="padrão: todas numa linha (máx. 4)")
    ap.add_argument("--titulos", nargs="*")
    args = ap.parse_args()

    n = len(args.imagens)
    cols = args.colunas or min(n, 4)
    linhas = math.ceil(n / cols)
    fig, ax = plt.subplots(2 * linhas, cols, figsize=(3.4 * cols, 5.0 * linhas), squeeze=False)
    for a in ax.ravel():
        a.axis("off")
    for i, caminho in enumerate(args.imagens):
        img = le_imagem(caminho)
        lin, col = divmod(i, cols)
        titulo = args.titulos[i] if args.titulos and i < len(args.titulos) else \
            os.path.basename(caminho)
        a_img, a_hist = ax[2 * lin, col], ax[2 * lin + 1, col]
        a_img.imshow(img)
        a_img.set_title(titulo, fontsize=9)
        a_hist.axis("on")
        for c, cor in enumerate("rgb"):
            a_hist.plot(np.bincount(img[..., c].ravel(), minlength=256), color=cor, lw=0.8)
        a_hist.set_xlim(0, 255)
        a_hist.set_yticks([])
        a_hist.set_title("Histograma RGB", fontsize=8)
    fig.tight_layout()
    fig.savefig(args.saida, dpi=120)
    print(f"Prancha salva em {args.saida}")


if __name__ == "__main__":
    main()
