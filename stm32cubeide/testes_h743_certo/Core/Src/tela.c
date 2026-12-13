/* tela.c — driver do ST7735 (LCD 0,96" 160x80). Ver tela.h.
 *
 * Sequência de inicialização e ajustes do painel (inversão, deslocamento da janela,
 * orientação) conferidos no exemplo 08-DCMI2LCD da WeAct, que usa este mesmo painel
 * ("HannStar", 0,96") em paisagem girada 180°.
 */
#include "tela.h"

#include "main.h"
#include "spi.h"

/* Comandos do ST7735 */
#define SWRESET 0x01
#define SLPOUT 0x11
#define NORON 0x13
#define INVON 0x21
#define DISPON 0x29
#define CASET 0x2A
#define RASET 0x2B
#define RAMWR 0x2C
#define MADCTL 0x36
#define COLMOD 0x3A
#define FRMCTR1 0xB1
#define FRMCTR2 0xB2
#define FRMCTR3 0xB3
#define INVCTR 0xB4
#define PWCTR1 0xC0
#define PWCTR2 0xC1
#define PWCTR3 0xC2
#define PWCTR4 0xC3
#define PWCTR5 0xC4
#define VMCTR1 0xC5
#define GMCTRP1 0xE0
#define GMCTRN1 0xE1

#if TELA_MODELO == TELA_180
/* 1,8" 128x160 (NÃO TESTADA). Paisagem: MY|MV (0xA0) + BGR (0x08), como o
 * setRotation(1) da Adafruit para o painel "red tab". Se R e B saírem trocados,
 * use 0xA0; de cabeça para baixo, 0x68. Painel TN: sem inversão de cores. Alguns
 * módulos ("green tab") precisam de deslocamento 1/2 ou 2/1. */
#define MADCTL_VALOR 0xA8
#define DESLOC_X 0
#define DESLOC_Y 0
#define INVERTE_CORES 0
#else
/* Paisagem girada 180° (MY|MV = 0xA0) + ordem BGR do painel (0x08). Se a imagem
 * aparecer espelhada ou de cabeça para baixo, é este valor que muda. */
#define MADCTL_VALOR 0xA8
/* O painel de 80x160 fica dentro da memória de 132x162 do ST7735: deslocamento. */
#define DESLOC_X 1
#define DESLOC_Y 26
#define INVERTE_CORES 1 /* painel IPS: cores invertidas por padrão */
#endif
#define INVOFF 0x20

#define TIMEOUT_SPI 100u

static void cs(int nivel) { HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, nivel ? GPIO_PIN_SET : GPIO_PIN_RESET); }
static void dc(int nivel) { HAL_GPIO_WritePin(LCD_DC_GPIO_Port, LCD_DC_Pin, nivel ? GPIO_PIN_SET : GPIO_PIN_RESET); }

static void envia(const uint8_t *dados, uint16_t n)
{
    HAL_SPI_Transmit(&hspi4, (uint8_t *)dados, n, TIMEOUT_SPI);
}

/* Comando (DC = 0) seguido de n bytes de parâmetro (DC = 1). */
static void comando(uint8_t cmd, const uint8_t *params, uint16_t n)
{
    cs(0);
    dc(0);
    envia(&cmd, 1);
    if (n > 0u) {
        dc(1);
        envia(params, n);
    }
    cs(1);
}

static void janela(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1)
{
    uint8_t c[4] = {0, (uint8_t)(x0 + DESLOC_X), 0, (uint8_t)(x1 + DESLOC_X)};
    uint8_t r[4] = {0, (uint8_t)(y0 + DESLOC_Y), 0, (uint8_t)(y1 + DESLOC_Y)};
    comando(CASET, c, 4);
    comando(RASET, r, 4);
}

void tela_luz(int ligada)
{
    /* luz de fundo ativa em nível baixo */
    HAL_GPIO_WritePin(LCD_BL_GPIO_Port, LCD_BL_Pin, ligada ? GPIO_PIN_RESET : GPIO_PIN_SET);
}

void tela_inicia(void)
{
    static const uint8_t frm[] = {0x01, 0x2C, 0x2D, 0x01, 0x2C, 0x2D};
    static const uint8_t pw1[] = {0xA2, 0x02, 0x84};
    static const uint8_t pw3[] = {0x0A, 0x00};
    static const uint8_t pw4[] = {0x8A, 0x2A};
    static const uint8_t pw5[] = {0x8A, 0xEE};
    static const uint8_t gama_p[] = {0x02, 0x1C, 0x07, 0x12, 0x37, 0x32, 0x29, 0x2D,
                                     0x29, 0x25, 0x2B, 0x39, 0x00, 0x01, 0x03, 0x10};
    static const uint8_t gama_n[] = {0x03, 0x1D, 0x07, 0x06, 0x2E, 0x2C, 0x29, 0x2D,
                                     0x2E, 0x2E, 0x37, 0x3F, 0x00, 0x00, 0x02, 0x10};
    uint8_t v;

    tela_luz(0);
    cs(1);
    comando(SWRESET, 0, 0);
    HAL_Delay(120);
    comando(SLPOUT, 0, 0); /* sai do modo sono: exige 120 ms */
    HAL_Delay(120);
    comando(FRMCTR1, frm, 3); /* taxa de quadros */
    comando(FRMCTR2, frm, 3);
    comando(FRMCTR3, frm, 6);
    v = 0x07;
    comando(INVCTR, &v, 1);
    comando(PWCTR1, pw1, 3); /* alimentação */
    v = 0xC5;
    comando(PWCTR2, &v, 1);
    comando(PWCTR3, pw3, 2);
    comando(PWCTR4, pw4, 2);
    comando(PWCTR5, pw5, 2);
    v = 0x0E;
    comando(VMCTR1, &v, 1);
    comando(INVERTE_CORES ? INVON : INVOFF, 0, 0);
    v = 0x05;
    comando(COLMOD, &v, 1); /* 16 bits por pixel (RGB565) */
    comando(GMCTRP1, gama_p, 16); /* curva de gama do painel */
    comando(GMCTRN1, gama_n, 16);
    comando(NORON, 0, 0);
    comando(DISPON, 0, 0);
    v = MADCTL_VALOR;
    comando(MADCTL, &v, 1);

    tela_preenche(TELA_PRETO);
    tela_luz(1);
}

void tela_desenha(uint16_t x, uint16_t y, uint16_t w, uint16_t h, const uint16_t *pixels,
                  uint32_t passo)
{
    /* O ST7735 quer o byte alto de cada pixel primeiro; a CPU guarda o baixo primeiro.
     * Converte uma linha por vez num buffer pequeno. */
    static uint8_t linha[TELA_LARGURA * 2];
    uint16_t lin, col;

    if (w == 0u || h == 0u || x + w > TELA_LARGURA || y + h > TELA_ALTURA) {
        return;
    }
    janela(x, y, (uint16_t)(x + w - 1u), (uint16_t)(y + h - 1u));
    cs(0);
    dc(0);
    {
        uint8_t cmd = RAMWR;
        envia(&cmd, 1);
    }
    dc(1);
    for (lin = 0; lin < h; lin++) {
        const uint16_t *src = pixels + (uint32_t)lin * passo;
        for (col = 0; col < w; col++) {
            linha[2u * col] = (uint8_t)(src[col] >> 8);
            linha[2u * col + 1u] = (uint8_t)src[col];
        }
        envia(linha, (uint16_t)(2u * w));
    }
    cs(1);
}

void tela_preenche(uint16_t cor)
{
    static uint16_t linha[TELA_LARGURA];
    uint16_t i;
    for (i = 0; i < TELA_LARGURA; i++) {
        linha[i] = cor;
    }
    /* passo 0: repete a mesma linha em todas as linhas da tela */
    tela_desenha(0, 0, TELA_LARGURA, TELA_ALTURA, linha, 0);
}
