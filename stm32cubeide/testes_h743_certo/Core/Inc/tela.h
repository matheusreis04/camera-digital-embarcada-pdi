/* tela.h — LCD 0,96" do kit WeAct: controlador ST7735, 160x80, ligada no SPI4.
 *
 * Pinos: SCK PE12, MOSI PE14, CS PE11, DC PE13, luz de fundo PE10 (acende em 0).
 * Sem pino de reset: a inicialização usa o reset por software (SWRESET).
 * Usada deitada (paisagem): 160 de largura x 80 de altura.
 */
#ifndef TELA_H
#define TELA_H

#include <stdint.h>

#define TELA_LARGURA 160
#define TELA_ALTURA 80

/* Cores RGB565 úteis */
#define TELA_PRETO 0x0000u
#define TELA_BRANCO 0xFFFFu
#define TELA_VERMELHO 0xF800u
#define TELA_VERDE 0x07E0u
#define TELA_AZUL 0x001Fu

void tela_inicia(void);
void tela_luz(int ligada);
void tela_preenche(uint16_t cor);

/* Desenha um retângulo de pixels RGB565 (na ordem de bytes da CPU, como sai do ISP).
 * passo = quantos pixels pular entre o começo de uma linha e o da próxima na origem
 * (permite desenhar um recorte de uma imagem maior sem copiar). */
void tela_desenha(uint16_t x, uint16_t y, uint16_t w, uint16_t h, const uint16_t *pixels,
                  uint32_t passo);

#endif /* TELA_H */
