/* app.c — aplicação da equipe (Fase 3): câmera OV7725 + tela ST7735 + ISP.
 *
 *   - Preview ao vivo na tela: cada quadro RAW passa por um mini-ISP (superpixel 2x2
 *     + WB + contraste + gama do firmware/isp) em 160x120 e vai para a LCD.
 *   - K1 (PC13): tira a foto: ISP completo em 320x240, mostra na tela por 3 s e
 *     envia ao PC se ele estiver conectado.
 *   - Comandos pela porta COM: FOTO (RAW cru da câmera), FOTOISP (imagem final).
 *   - A cada 1 s "vivo N"; a cada 2 s "status: ..." (câmera e quadros por segundo).
 *   - Sem câmera, FOTO/FOTOISP usam um RAW sintético (barras de cor) e a tela fica
 *     vermelha.
 */
#include "app.h"

#include <stdio.h>

#include "camera.h"
#include "isp.h"
#include "main.h"
#include "tela.h"
#include "usb_link.h"

/* Padrão do mosaico de Bayer que chega da câmera (depende do espelhamento/inversão
 * configurados em camera.c). AINDA NÃO CONFIRMADO: tire uma FOTO, abra na aba
 * "ISP no PC" e use "Testar os 4 padrões Bayer"; depois ajuste aqui. */
#define PADRAO_BAYER ISP_BGGR

#define LARGURA CAMERA_LARGURA /* 320 */
#define ALTURA CAMERA_ALTURA   /* 240 */
#define PREV_L (LARGURA / 2)   /* preview: 160x120, recortado para 160x80 na tela */
#define PREV_A (ALTURA / 2)
#define TEMPO_FOTO_NA_TELA 3000u /* ms que a foto fica parada na tela */

/* Buffers de imagem (seções definidas no STM32H743VITX_FLASH.ld):
 *   SRAM D2: RAW (escrito pelo DMA da câmera), saída RGB565 e quadro da tela;
 *   AXI SRAM (.bss): trabalho RGB16 de 450 KB. */
static uint8_t buf_raw[CAMERA_BYTES] __attribute__((section(".ram_d2"), aligned(32)));
static uint16_t buf_saida[LARGURA * ALTURA] __attribute__((section(".ram_d2"), aligned(32)));
static uint16_t buf_tela[TELA_LARGURA * TELA_ALTURA] __attribute__((section(".ram_d2"), aligned(32)));
static uint16_t buf_trabalho[LARGURA * ALTURA * 3] __attribute__((aligned(32)));

static img_t raw = {LARGURA, ALTURA, ISP_FMT_BAYER8, buf_raw};
static img_t trabalho = {LARGURA, ALTURA, ISP_FMT_RGB16, (uint8_t *)buf_trabalho};
static img_t saida = {LARGURA, ALTURA, ISP_FMT_RGB565, (uint8_t *)buf_saida};

static int camera_erro = CAMERA_SEM_RESPOSTA; /* resultado de camera_inicia() */
static camera_id_t camera_id;
static uint8_t lut_gama[256];
static uint32_t foto_parada_ate = 0; /* enquanto HAL_GetTick() < isto, sem preview */
static uint32_t quadros_preview = 0;

/* ------------------------------------------------------------ medição de tempo */

/* Contador de ciclos do núcleo (DWT): resolução de 2,5 ns a 400 MHz. */
static void contador_inicia(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->LAR = 0xC5ACCE55u; /* destrava o DWT no Cortex-M7 */
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

static unsigned long us_desde(uint32_t c0)
{
    return (unsigned long)((DWT->CYCCNT - c0) / (SystemCoreClock / 1000000u));
}

/* ------------------------------------------------------------ RAW sintético */

/* Barras de cor (branco, amarelo, ciano, verde, magenta, vermelho, azul, preto) +
 * rampa de cinza, num mosaico BGGR com dominante esverdeada e preto em 12. Usado
 * quando a câmera não responde, para o resto do sistema continuar testável. */
static void gera_raw_sintetico(void)
{
    static const uint8_t BARRAS[8][3] = {
        {235, 235, 235}, {235, 235, 16}, {16, 235, 235}, {16, 235, 16},
        {235, 16, 235},  {235, 16, 16},  {16, 16, 235},  {16, 16, 16},
    };
    static const float GANHO_SENSOR[3] = {0.55f, 1.0f, 0.75f};
    uint32_t x, y;

    for (y = 0; y < ALTURA; y++) {
        for (x = 0; x < LARGURA; x++) {
            uint32_t cor[3];
            int canal;
            float lin;
            if (y < ALTURA * 2u / 3u) {
                const uint8_t *b = BARRAS[x * 8u / LARGURA];
                cor[0] = b[0];
                cor[1] = b[1];
                cor[2] = b[2];
            } else {
                cor[0] = cor[1] = cor[2] = x * 255u / (LARGURA - 1u);
            }
            canal = (y & 1u) == 0u ? ((x & 1u) == 0u ? 2 : 1) : ((x & 1u) == 0u ? 1 : 0);
            lin = (float)cor[canal] / 255.0f;
            lin = lin * lin * GANHO_SENSOR[canal];
            buf_raw[y * LARGURA + x] = (uint8_t)(12.0f + lin * 230.0f + 0.5f);
        }
    }
}

/* Enche buf_raw com um quadro: da câmera, ou sintético se não houver câmera. */
static int obtem_raw(const char *comando)
{
    uint32_t recebidos = 0;
    int r;

    if (camera_erro != CAMERA_OK) {
        gera_raw_sintetico();
        printf("%s: sem camera (%s), usando RAW sintetico\r\n", comando,
               camera_erro_texto(camera_erro));
        return 1;
    }
    r = camera_captura(buf_raw, &recebidos, 300);
    if (r != CAMERA_OK || recebidos != CAMERA_BYTES) {
        printf("%s: captura falhou: %s (chegaram %lu de %u bytes)\r\n", comando,
               camera_erro_texto(r), (unsigned long)recebidos, (unsigned)CAMERA_BYTES);
        return 0;
    }
    return 1;
}

/* ------------------------------------------------------------ preview na tela */

/* Demosaico "superpixel": cada bloco 2x2 do mosaico vira 1 pixel RGB (R e B direto,
 * G = média dos dois verdes). Metade da resolução, quase de graça: ideal para o preview. */
static void superpixel(const uint16_t lut_preto[256])
{
    static const uint8_t COR[4][4] = {
        {0, 1, 1, 2}, /* RGGB */
        {2, 1, 1, 0}, /* BGGR */
        {1, 0, 2, 1}, /* GRBG */
        {1, 2, 0, 1}, /* GBRG */
    };
    const uint8_t *cor = COR[PADRAO_BAYER];
    uint32_t x, y;
    int k;

    for (y = 0; y < PREV_A; y++) {
        for (x = 0; x < PREV_L; x++) {
            const uint8_t *p = buf_raw + 2u * y * LARGURA + 2u * x;
            const uint8_t amostra[4] = {p[0], p[1], p[LARGURA], p[LARGURA + 1u]};
            uint32_t rgb[3] = {0, 0, 0};
            uint16_t *dst = buf_trabalho + 3u * (y * PREV_L + x);
            for (k = 0; k < 4; k++) {
                rgb[cor[k]] += lut_preto[amostra[k]];
            }
            dst[0] = (uint16_t)rgb[0];
            dst[1] = (uint16_t)(rgb[1] / 2u);
            dst[2] = (uint16_t)rgb[2];
        }
    }
}

/* Um quadro de preview: captura, mini-ISP em 160x120 e desenha 160x80 na tela. */
static void preview_quadro(void)
{
    static uint32_t ultimo_aviso = 0;
    uint16_t lut_preto[256];
    float ganhos[3], limites[2];
    uint32_t recebidos = 0;
    img_t prev = {PREV_L, PREV_A, ISP_FMT_RGB16, (uint8_t *)buf_trabalho};
    img_t prev565 = {PREV_L, PREV_A, ISP_FMT_RGB565, (uint8_t *)buf_saida};
    int r = camera_captura(buf_raw, &recebidos, 200);

    if (r != CAMERA_OK || recebidos != CAMERA_BYTES) {
        if (HAL_GetTick() - ultimo_aviso > 2000u) { /* não inunda o console */
            ultimo_aviso = HAL_GetTick();
            printf("preview: captura falhou: %s (chegaram %lu de %u bytes)\r\n",
                   camera_erro_texto(r), (unsigned long)recebidos, (unsigned)CAMERA_BYTES);
        }
        return;
    }
    isp_black_level_lut(isp_estima_preto(&raw, 0.1f), lut_preto);
    superpixel(lut_preto);
    isp_wb_gray_world(&prev, &prev, ganhos);
    isp_contraste_esticamento(&prev, &prev, 1.0f, 99.0f, limites);
    isp_aplica_gama(&prev, &prev565, lut_gama);
    /* 160x120 -> tela 160x80: recorta 20 linhas em cima e 20 embaixo */
    tela_desenha(0, 0, TELA_LARGURA, TELA_ALTURA, buf_saida + 20u * PREV_L, PREV_L);
    quadros_preview++;
}

/* Mostra a foto final (320x240) reduzida pela metade e recortada (160x80). */
static void mostra_foto_na_tela(void)
{
    uint32_t x, y;
    for (y = 0; y < TELA_ALTURA; y++) {
        for (x = 0; x < TELA_LARGURA; x++) {
            buf_tela[y * TELA_LARGURA + x] = buf_saida[(2u * y + 40u) * LARGURA + 2u * x];
        }
    }
    tela_desenha(0, 0, TELA_LARGURA, TELA_ALTURA, buf_tela, TELA_LARGURA);
    foto_parada_ate = HAL_GetTick() + TEMPO_FOTO_NA_TELA;
}

/* ------------------------------------------------------------ fotos */

/* Envia a imagem e confirma pelo console (ajuda a saber de que lado foi um problema). */
static void envia_e_relata(const char *comando, const img_t *img)
{
    uint32_t c0 = DWT->CYCCNT;
    if (usb_link_envia_imagem(img)) {
        printf("%s: imagem enviada (%lu bytes em %lu ms)\r\n", comando,
               (unsigned long)isp_tamanho(img->w, img->h, (isp_fmt_t)img->fmt),
               us_desde(c0) / 1000ul);
    } else {
        printf("%s: imagem nao enviada (PC nao conectado ou parou de ler)\r\n", comando);
    }
}

static void foto_raw(void)
{
    if (!obtem_raw("FOTO")) {
        return;
    }
    printf("FOTO: RAW %ux%u (padrao configurado: %s)\r\n", LARGURA, ALTURA,
           PADRAO_BAYER == ISP_RGGB ? "RGGB" : PADRAO_BAYER == ISP_BGGR ? "BGGR"
           : PADRAO_BAYER == ISP_GRBG ? "GRBG" : "GBRG");
    envia_e_relata("FOTO", &raw);
}

/* ISP completo, etapa por etapa, imprimindo o tempo de cada uma. */
static void foto_isp(const char *comando)
{
    uint16_t lut_preto[256];
    float nivel, ganhos[3], limites[2];
    unsigned long t[5];
    uint32_t c0;

    if (!obtem_raw(comando)) {
        return;
    }
    c0 = DWT->CYCCNT;
    nivel = isp_estima_preto(&raw, 0.1f);
    isp_black_level_lut(nivel, lut_preto);
    t[0] = us_desde(c0);

    c0 = DWT->CYCCNT;
    isp_demosaico_bilinear(&raw, &trabalho, PADRAO_BAYER, lut_preto);
    t[1] = us_desde(c0);

    c0 = DWT->CYCCNT;
    isp_wb_gray_world(&trabalho, &trabalho, ganhos);
    t[2] = us_desde(c0);

    c0 = DWT->CYCCNT;
    isp_contraste_esticamento(&trabalho, &trabalho, 1.0f, 99.0f, limites);
    t[3] = us_desde(c0);

    c0 = DWT->CYCCNT;
    isp_aplica_gama(&trabalho, &saida, lut_gama);
    t[4] = us_desde(c0);

    printf("ISP na placa (us): preto %lu | demosaico %lu | WB %lu | contraste %lu | "
           "gama %lu | total %lu\r\n",
           t[0], t[1], t[2], t[3], t[4], t[0] + t[1] + t[2] + t[3] + t[4]);
    /* newlib-nano não imprime float: valores x1000 em inteiro */
    printf("  preto=%d  ganhos WB x1000 = %d %d %d  contraste x1000 = %d a %d\r\n",
           (int)nivel, (int)(ganhos[0] * 1000.0f), (int)(ganhos[1] * 1000.0f),
           (int)(ganhos[2] * 1000.0f), (int)(limites[0] * 1000.0f),
           (int)(limites[1] * 1000.0f));
    mostra_foto_na_tela();
    envia_e_relata(comando, &saida);
}

/* ------------------------------------------------------------ app */

void app_inicia(void)
{
    /* A SRAM do domínio D2 (0x30000000) pode estar sem clock depois do reset. */
    __HAL_RCC_D2SRAM1_CLK_ENABLE();
    __HAL_RCC_D2SRAM2_CLK_ENABLE();
    __HAL_RCC_D2SRAM3_CLK_ENABLE();
    contador_inicia();

    /* Cache de dados: o ISP fica ~3x mais rápido. O DMA da câmera escreve direto na
     * RAM, por isso camera_captura() limpa/invalida o cache do buffer a cada quadro. */
    SCB_EnableDCache();

    isp_gama_lut(2.2f, lut_gama);

    tela_inicia();
    tela_preenche(TELA_AZUL); /* azul = tela ok, iniciando a câmera */
    camera_erro = camera_inicia(&camera_id);
    if (camera_erro != CAMERA_OK) {
        tela_preenche(TELA_VERMELHO); /* vermelho = câmera não respondeu */
    }
}

static void imprime_status(void)
{
    static uint32_t quadros_antes = 0;
    uint32_t q = quadros_preview - quadros_antes;
    quadros_antes = quadros_preview;
    if (camera_erro == CAMERA_OK) {
        printf("status: camera OV7725 ok (PID 0x%04X) | preview %lu fps\r\n", camera_id.pid,
               (unsigned long)(q / 2u));
    } else {
        printf("status: camera ERRO: %s\r\n", camera_erro_texto(camera_erro));
    }
}

void app_laco(void)
{
    static uint32_t t_led = 0, t_vivo = 0, t_status = 0, t_k1 = 0, n = 0;
    static int k1_antes = 0;
    uint32_t agora = HAL_GetTick();

    if (agora - t_led >= 500u) {
        t_led = agora;
        HAL_GPIO_TogglePin(LED_GPIO_Port, LED_Pin);
    }
    if (agora - t_vivo >= 1000u) {
        t_vivo = agora;
        n++;
        if (n % 10u == 1u) {
            printf("Camera PDI - firmware de teste. Comandos: FOTO, FOTOISP, PING, BOOT. "
                   "K1 tira foto.\r\n");
        }
        printf("vivo %lu\r\n", (unsigned long)n);
    }
    if (agora - t_status >= 2000u) {
        t_status = agora;
        imprime_status();
    }
    if (agora - t_k1 >= 20u) { /* lê o botão a cada 20 ms: filtra o repique */
        int k1 = HAL_GPIO_ReadPin(K1_GPIO_Port, K1_Pin) == GPIO_PIN_SET;
        t_k1 = agora;
        if (k1 && !k1_antes) {
            printf("K1: foto!\r\n");
            foto_isp("K1");
        }
        k1_antes = k1;
    }

    switch (usb_link_comando()) {
    case USB_CMD_FOTO_RAW:
        foto_raw();
        break;
    case USB_CMD_FOTO_ISP:
        foto_isp("FOTOISP");
        break;
    default:
        break;
    }

    if (camera_erro == CAMERA_OK && (int32_t)(HAL_GetTick() - foto_parada_ate) >= 0) {
        preview_quadro();
    }
}
