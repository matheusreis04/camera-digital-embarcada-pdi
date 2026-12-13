/* gui.h — desenho num framebuffer RGB565 (a "tela" da câmera, em memória).
 *
 * Tudo o que aparece na tela é desenhado aqui primeiro; depois o app copia o
 * framebuffer para onde houver tela:
 *   - LCD de verdade (hoje a 0,96" 160x80, que mostra o recorte central;
 *     depois a 1,8" 160x128, que mostra tudo);
 *   - tela simulada no PC, pelo USB (usb_link_envia_tela).
 *
 * Tamanho fixo de 160x128: a LCD de 1,8" (ST7735 128x160) deitada. A imagem da
 * câmera (4:3) ocupa 160x120 e sobra uma barra de 8 linhas em cima.
 *
 * Código portável PC/MCU: sem malloc; o buffer é do chamador (gui_inicia).
 * Pixels RGB565 na ordem de bytes da CPU (como sai do ISP).
 */
#ifndef GUI_H
#define GUI_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GUI_L 160 /* largura */
#define GUI_A 128 /* altura */

#define GUI_RGB(r, g, b) \
    ((uint16_t)((((uint16_t)(r) & 0xF8u) << 8) | (((uint16_t)(g) & 0xFCu) << 3) | ((uint16_t)(b) >> 3)))

#define GUI_PRETO 0x0000u
#define GUI_BRANCO 0xFFFFu
#define GUI_CINZA GUI_RGB(120, 120, 120)
#define GUI_CINZA_ESCURO GUI_RGB(40, 40, 40)
#define GUI_VERMELHO GUI_RGB(255, 60, 60)
#define GUI_VERDE GUI_RGB(60, 220, 100)
#define GUI_AZUL GUI_RGB(70, 140, 250)
#define GUI_AMARELO GUI_RGB(255, 220, 60)

#define GUI_SEM_FUNDO (-1) /* fundo transparente em gui_texto */

/* Fonte 5x7 (ASCII 32..126), cada caractere ocupa 6x8 vezes a escala. */
#define GUI_CHAR_L 6
#define GUI_CHAR_A 8

/* fb: GUI_L * GUI_A pixels. */
void gui_inicia(uint16_t *fb);
uint16_t *gui_fb(void);

void gui_limpa(uint16_t cor);
void gui_retangulo(int x, int y, int w, int h, uint16_t cor);  /* cheio */
void gui_moldura(int x, int y, int w, int h, uint16_t cor);    /* só a borda */

/* Escreve s em (x, y). fundo = cor ou GUI_SEM_FUNDO. Devolve a largura em pixels.
 * Caracteres fora de 32..126 (ex.: acentos em UTF-8) viram '?'. */
int gui_texto(int x, int y, const char *s, uint16_t cor, int32_t fundo, int escala);
int gui_largura_texto(const char *s, int escala);
/* Centralizado na horizontal. */
void gui_texto_centro(int y, const char *s, uint16_t cor, int32_t fundo, int escala);

/* Copia uma imagem RGB565 (w x h, passo = pixels por linha na origem) para (x, y),
 * reduzida por "reducao" (1 = igual, 2 = metade: média de cada bloco 2x2). */
void gui_imagem(int x, int y, const uint16_t *src, int w, int h, int passo, int reducao);

#ifdef __cplusplus
}
#endif

#endif /* GUI_H */
