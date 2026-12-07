# captura_raw.py — Fase 2 do projeto Câmera Digital Embarcada
#
# Roda na WeAct STM32H743 com firmware OpenMV 4.8.1 (sensor OV7725).
# Para cada cena, salva no cartão SD:
#   cena_XX_ref.bmp  -> imagem RGB565 com o ISP interno do sensor (referência)
#   cena_XX.raw      -> frame RAW Bayer cru, 1 byte por pixel, sem cabeçalho
#   cena_XX.txt      -> metadados (largura, altura, formato)
#
# Os arquivos .raw são processados no PC pelo script pc/processa_raw.py.
# Precisa de um cartão microSD inserido (os arquivos vão para a raiz dele).

import csi
import time

N_CENAS = 5            # quantas cenas capturar
PAUSA_ENTRE_CENAS = 8  # segundos para mudar a cena entre uma captura e outra
QUADROS_ESTABILIZAR = 10

cam = csi.CSI()
cam.reset()
cam.framesize(csi.QVGA)  # 320x240: 75 KB em RAW, 150 KB em RGB565


def tenta(nome_metodo, *args):
    # Alguns ajustes podem não existir em todas as versões do firmware.
    try:
        getattr(cam, nome_metodo)(*args)
    except Exception as e:
        print("aviso: %s%s falhou: %s" % (nome_metodo, args, e))


def descarta_quadros(n):
    for _ in range(n):
        cam.snapshot()


def captura_referencia(prefixo):
    # RGB565 com os automáticos do sensor ligados: é o "ISP do fabricante".
    cam.pixformat(csi.RGB565)
    tenta("auto_whitebal", True)
    tenta("auto_gain", True)
    tenta("auto_exposure", True)
    cam.snapshot(time=1500)  # deixa exposição e WB automáticos convergirem
    img = cam.snapshot()
    img.save(prefixo + "_ref.bmp")
    return img.width(), img.height()


def captura_raw(prefixo):
    # Desliga o WB automático para o RAW sair "desbalanceado", como deve ser.
    # Ganho e exposição ficam travados no valor que a referência encontrou.
    tenta("auto_whitebal", False)
    tenta("auto_gain", False)
    tenta("auto_exposure", False)
    cam.pixformat(csi.BAYER)
    descarta_quadros(QUADROS_ESTABILIZAR)
    img = cam.snapshot()
    dados = img.bytearray()
    w, h = img.width(), img.height()
    if len(dados) != w * h:
        print("aviso: esperava %d bytes, veio %d" % (w * h, len(dados)))
    with open(prefixo + ".raw", "wb") as f:
        f.write(dados)
    with open(prefixo + ".txt", "w") as f:
        f.write("largura=%d\naltura=%d\nformato=bayer8\nsensor=OV7725\n" % (w, h))
    return w, h


for i in range(N_CENAS):
    prefixo = "cena_%02d" % i
    print("Cena %d de %d: capturando..." % (i + 1, N_CENAS))
    wr, hr = captura_referencia(prefixo)
    wb, hb = captura_raw(prefixo)
    print("  salvo %s_ref.bmp (%dx%d) e %s.raw (%dx%d)" % (prefixo, wr, hr, prefixo, wb, hb))
    if i < N_CENAS - 1:
        print("  mude a cena: proxima captura em %d s" % PAUSA_ENTRE_CENAS)
        time.sleep(PAUSA_ENTRE_CENAS)

print("Pronto. Copie os arquivos cena_* do cartao SD para o PC.")
