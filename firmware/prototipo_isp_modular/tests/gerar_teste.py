# Gera uma imagem Bayer sintética PGM (RGGB) e uma RGB PPM para testar o executável.
from pathlib import Path
w, h = 64, 48
raw = bytearray()
for y in range(h):
    for x in range(w):
        # Cena sintética com gradiente e cores diferentes por posição Bayer
        base = 35 + int(150*x/(w-1)) + int(35*y/(h-1))
        if y % 2 == 0 and x % 2 == 0:      # R
            v = base + 20
        elif y % 2 == 1 and x % 2 == 1:    # B
            v = base - 20
        else:                              # G
            v = base
        raw.append(max(0, min(255, v)))
Path("tests/sintetica_bayer.pgm").write_bytes(f"P5\n{w} {h}\n255\n".encode()+raw)

rgb = bytearray()
for y in range(h):
    for x in range(w):
        rgb.extend((min(255, 40+3*x), min(255, 60+2*y), min(255, 180-x)))
Path("tests/sintetica_rgb.ppm").write_bytes(f"P6\n{w} {h}\n255\n".encode()+rgb)
print("Imagens de teste criadas.")
