"""testa_fs.py — compila e roda teste_fs.c (firmware/fs no PC, cartão = arquivo .img) e
confere o cartão resultante com o leitor em Python (pc/extrai_slots.py).

    py firmware/fs/teste/testa_fs.py [--cc "gcc"]
"""

import argparse
import os
import subprocess
import sys

import numpy as np

AQUI = os.path.dirname(os.path.abspath(__file__))
RAIZ = os.path.abspath(os.path.join(AQUI, "..", "..", ".."))
sys.path.insert(0, os.path.join(RAIZ, "pc"))
sys.path.insert(0, os.path.join(RAIZ, "firmware", "isp", "teste"))
import extrai_slots  # noqa: E402
from compara import SEM_JANELA, acha_compilador  # noqa: E402

SAIDA = os.path.join(AQUI, "saida")
EXE = os.path.join(SAIDA, "teste_fs.exe" if os.name == "nt" else "teste_fs")
IMG = os.path.join(SAIDA, "cartao.img")


def gera(k, w=320, h=240):
    """Mesma imagem de gera() em teste_fs.c, em RGB565."""
    y, x = np.mgrid[0:h, 0:w]
    r = x * 31 // (w - 1)
    g = (y * 63 // (h - 1) + k * 9) % 64
    b = (k * 7 + x // 40) % 32
    return ((r << 11) | (g << 5) | b).astype("<u2")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cc")
    args = ap.parse_args()
    os.makedirs(SAIDA, exist_ok=True)

    cmd = acha_compilador(args.cc) + ["-std=c99", "-O2", "-Wall", "-Wextra", "-Wconversion",
                                      "-I", os.path.join(AQUI, ".."), "-o", EXE,
                                      os.path.join(AQUI, "teste_fs.c"),
                                      os.path.join(AQUI, "..", "fs.c")]
    r = subprocess.run(cmd, capture_output=True, text=True, creationflags=SEM_JANELA)
    if r.stdout or r.stderr:
        print(r.stdout + r.stderr)
    if r.returncode != 0:
        sys.exit("Falha na compilação.")

    r = subprocess.run([EXE, IMG], capture_output=True, text=True, creationflags=SEM_JANELA)
    print(r.stdout + r.stderr)
    if r.returncode != 0:
        sys.exit("O teste em C falhou.")

    print("Conferindo o cartão com pc/extrai_slots.py ...")
    sb, fotos = extrai_slots.le_cartao(IMG)
    erros = 0
    if sb is None or sb["n_slots"] != 3 or len(fotos) != 3:
        sys.exit(f"  FALHOU: superbloco {sb}, {len(fotos)} fotos")
    esperado = {6: (320, 240), 7: (100, 75), 8: (320, 240)}  # seq -> tamanho (teste_fs.c)
    for slot, cab, pixels, problema in fotos:
        w, h = esperado.get(cab["seq"], (0, 0))
        ok = problema is None and (cab["w"], cab["h"]) == (w, h)
        if ok:
            # o C grava os primeiros w*h pixels do buffer 320x240 gerado
            referencia = gera(cab["seq"]).ravel()[:w * h]
            ok = np.array_equal(np.frombuffer(pixels, "<u2"), referencia)
        print(f"  slot {slot} seq {cab['seq']} {cab['w']}x{cab['h']}: "
              f"{'ok' if ok else 'FALHOU ' + str(problema)}")
        erros += not ok
    if erros:
        sys.exit(f"{erros} foto(s) diferentes do esperado.")
    print("OK: o leitor em Python lê o que o C gravou.")


if __name__ == "__main__":
    main()
