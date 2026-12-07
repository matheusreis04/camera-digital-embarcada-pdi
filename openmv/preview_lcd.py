# preview_lcd.py — teste: mostra na telinha 0,96" o que a câmera está vendo.
#
# Roda na WeAct STM32H743 com firmware OpenMV 4.8.1 (sensor OV7725).
# Abra no OpenMV IDE e clique em Run (não precisa salvar no SD).
#
# A tela do kit WeAct é uma LCD 0,96" de 80x160 ligada por SPI (controlador tipo
# ST7735). A inicialização abaixo é a do exemplo oficial da WeAct
# (SDK/openmv/Example/lcd_0.96.py), que usa o módulo `display` desta versão.
#
# O que deve acontecer: a imagem da câmera aparece na tela (girada 90°, para
# ocupar a tela em pé), com o FPS escrito no canto, e o FPS também no terminal.

import display
import image
import time

# QQVGA (160x120) já é maior que a tela; mais que isso só deixa o preview lento.
try:
    import csi  # API nova (firmware 4.8.x)

    cam = csi.CSI()
    cam.reset()
    cam.pixformat(csi.RGB565)
    cam.framesize(csi.QQVGA)
    cam.snapshot(time=1000)  # deixa exposição e WB automáticos convergirem
    captura = cam.snapshot
except ImportError:
    import sensor  # API antiga, caso o módulo csi não exista

    sensor.reset()
    sensor.set_pixformat(sensor.RGB565)
    sensor.set_framesize(sensor.QQVGA)
    sensor.skip_frames(time=1000)
    captura = sensor.snapshot

# ---------------------------------------------------------------- tela
# Valores copiados do exemplo da WeAct: espelhamento, ordem BGR e os ajustes do
# painel (inversão de cores, janela com deslocamento 26/1, potência e gama).
lcd = display.SPIDisplay(vflip=True, hmirror=True, bgr=True, width=80, height=160)

lcd.bus_write(0x21)  # inversão de cores (painel IPS)
xPos = 26
yPos = 1
lcd.bus_write(cmd=0x2A, args=bytearray([0, xPos & 0xFF, 0, xPos + 80 - 1]))
lcd.bus_write(cmd=0x2B, args=bytearray([0, yPos & 0xFF, 0, yPos + 160 - 1]))
lcd.bus_write(0x2C)
lcd.bus_write(cmd=0xC0, args=bytearray([0xAB, 0x0B]))
lcd.bus_write(cmd=0xC1, args=bytearray([0xC5]))
lcd.bus_write(cmd=0xC2, args=bytearray([0x0D, 0x00]))
lcd.bus_write(cmd=0xC4, args=bytearray([0x8D, 0xEE]))
lcd.bus_write(cmd=0xC5, args=bytearray([0x0F]))
lcd.bus_write(cmd=0xE0, args=bytearray([0x07, 0x0E, 0x08, 0x07, 0x10, 0x07, 0x02,
                                        0x07, 0x09, 0x0F, 0x25, 0x36, 0x00, 0x08, 0x04, 0x10]))
lcd.bus_write(cmd=0xE1, args=bytearray([0x0A, 0x0D, 0x08, 0x07, 0x0F, 0x07, 0x02,
                                        0x07, 0x09, 0x0F, 0x25, 0x35, 0x00, 0x09, 0x04, 0x10]))

lcd.backlight(0)  # igual ao exemplo da WeAct; se a tela ficar apagada, troque por 1

# ---------------------------------------------------------------- laço
clock = time.clock()
n = 0
while True:
    clock.tick()
    img = captura()
    img.draw_string(2, 2, "%.0f fps" % clock.fps(), color=(255, 255, 0))
    lcd.write(img, hint=image.CENTER | image.SCALE_ASPECT_KEEP | image.ROTATE_90)
    n += 1
    if n % 30 == 0:
        print("%.1f fps" % clock.fps())
