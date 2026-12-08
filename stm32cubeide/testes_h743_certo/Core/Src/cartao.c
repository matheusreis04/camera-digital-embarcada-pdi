/* cartao.c — ver cartao.h. */
#include "cartao.h"

#include "main.h"
#include "sdmmc.h"

#define TIMEOUT_DADOS_MS 2000u   /* leitura/escrita de um lote de blocos */
#define TIMEOUT_PRONTO_MS 1000u  /* cartão gravando internamente depois da escrita */

static int ok = 0;
static uint32_t n_blocos = 0;
static fs_disco_t disco;

/* Depois de cada operação o cartão fica um tempo ocupado (programando a flash).
 * Espera ele voltar ao estado TRANSFER antes da próxima. */
static int espera_pronto(void)
{
    uint32_t t0 = HAL_GetTick();
    while (HAL_SD_GetCardState(&hsd1) != HAL_SD_CARD_TRANSFER) {
        if (HAL_GetTick() - t0 > TIMEOUT_PRONTO_MS) {
            return -1;
        }
    }
    return 0;
}

static int le(void *ctx, uint32_t bloco, uint8_t *buf, uint32_t n)
{
    (void)ctx;
    if (!ok || bloco + n > n_blocos) {
        return -1;
    }
    if (HAL_SD_ReadBlocks(&hsd1, buf, bloco, n, TIMEOUT_DADOS_MS) != HAL_OK) {
        return -1;
    }
    return espera_pronto();
}

static int escreve(void *ctx, uint32_t bloco, const uint8_t *buf, uint32_t n)
{
    (void)ctx;
    if (!ok || bloco + n > n_blocos) {
        return -1;
    }
    if (HAL_SD_WriteBlocks(&hsd1, (uint8_t *)buf, bloco, n, TIMEOUT_DADOS_MS) != HAL_OK) {
        return -1;
    }
    return espera_pronto();
}

int cartao_inicia(void)
{
    HAL_SD_CardInfoTypeDef info;

    if (ok) {
        HAL_SD_DeInit(&hsd1);
    }
    ok = 0;
    n_blocos = 0;
    /* Mesmos parâmetros do MX_SDMMC1_SD_Init (sdmmc.c), mas sem o Error_Handler:
     * sem cartão a câmera continua funcionando, só não salva. */
    hsd1.Instance = SDMMC1;
    hsd1.Init.ClockEdge = SDMMC_CLOCK_EDGE_RISING;
    hsd1.Init.ClockPowerSave = SDMMC_CLOCK_POWER_SAVE_DISABLE;
    hsd1.Init.BusWide = SDMMC_BUS_WIDE_4B;
    hsd1.Init.HardwareFlowControl = SDMMC_HARDWARE_FLOW_CONTROL_ENABLE;
    hsd1.Init.ClockDiv = 4;
    if (HAL_SD_Init(&hsd1) != HAL_OK) {
        HAL_SD_DeInit(&hsd1);
        return -1;
    }
    if (HAL_SD_GetCardInfo(&hsd1, &info) != HAL_OK || info.LogBlockSize != FS_BLOCO) {
        HAL_SD_DeInit(&hsd1);
        return -1;
    }
    n_blocos = info.LogBlockNbr;
    ok = 1;
    disco.le = le;
    disco.escreve = escreve;
    disco.ctx = 0;
    disco.total_blocos = n_blocos;
    return 0;
}

int cartao_ok(void)
{
    return ok;
}

uint32_t cartao_blocos(void)
{
    return n_blocos;
}

const fs_disco_t *cartao_disco(void)
{
    return &disco;
}
