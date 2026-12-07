from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
TESTS = ROOT / "tests"
ITEMS = [
    ("Original", "sintetica_rgb.ppm"),
    ("Gray World", "resultado_gray.ppm"),
    ("White Patch", "resultado_white.ppm"),
    ("Gamma Correction", "resultado_gamma.ppm"),
    ("Contrast Stretching", "resultado_stretch.ppm"),
    ("Equalizacao", "resultado_equalize.ppm"),
]

font = ImageFont.load_default()
panel_w, image_h, hist_h = 500, 190, 90
row_h = 32 + image_h + hist_h + 18
cols, rows = 2, (len(ITEMS) + 1) // 2
canvas = Image.new("RGB", (cols * panel_w, rows * row_h), "white")
draw = ImageDraw.Draw(canvas)

def draw_histogram(target, image, x, y, width, height):
    pixels = image.convert("RGB").getdata()
    hist = [[0] * 256 for _ in range(3)]
    for r, g, b in pixels:
        hist[0][r] += 1
        hist[1][g] += 1
        hist[2][b] += 1
    max_value = max(max(h) for h in hist) or 1
    # RGB histograms are drawn in their respective channel colors.
    colors = [(220, 45, 45), (30, 160, 70), (45, 90, 220)]
    draw.rectangle((x, y, x + width, y + height), outline=(190, 190, 190))
    for channel, color in zip(hist, colors):
        points = []
        for i, value in enumerate(channel):
            px = x + int(i * (width - 1) / 255)
            py = y + height - 1 - int(value * (height - 2) / max_value)
            points.append((px, py))
        draw.line(points, fill=color, width=1)

missing = []
for index, (title, filename) in enumerate(ITEMS):
    path = TESTS / filename
    if not path.exists():
        missing.append(filename)
        continue
    image = Image.open(path).convert("RGB")
    image.save(TESTS / (Path(filename).stem + ".png"))
    col, row = index % cols, index // cols
    x, y = col * panel_w, row * row_h
    draw.text((x + 12, y + 8), title, fill="black", font=font)
    preview = image.copy()
    preview.thumbnail((panel_w - 24, image_h - 8), Image.Resampling.NEAREST)
    px = x + (panel_w - preview.width) // 2
    py = y + 30 + (image_h - preview.height) // 2
    canvas.paste(preview, (px, py))
    draw_histogram(canvas, image, x + 12, y + 30 + image_h, panel_w - 24, hist_h)
    draw.text((x + 12, y + row_h - 15), "Histograma RGB (R, G, B)", fill=(70, 70, 70), font=font)

out = TESTS / "comparacao_isp.png"
canvas.save(out)
print(f"Comparacao salva em: {out}")
if missing:
    print("Ainda faltam estes resultados (execute os comandos no README):")
    for name in missing:
        print(f" - {name}")
