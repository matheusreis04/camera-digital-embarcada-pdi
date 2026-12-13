/* cartao.h — cartão microSD no SDMMC1 (4 bits), como disco de blocos para firmware/fs.
 *
 * Pinos: D0-D3 PC8-PC11, CK PC12, CMD PD2 (configurados no HAL_SD_MspInit, sdmmc.c).
 * Clock do SDMMC: PLL1Q = 160 MHz / (2 x ClockDiv 4) = 20 MHz no cartão.
 *
 * Transferências por polling (a CPU lê/escreve a FIFO), com controle de fluxo por
 * hardware ligado: funciona com buffers em qualquer RAM, inclusive a SRAM D2
 * (o DMA interno do SDMMC1 só alcança a AXI SRAM) e sem cuidados de cache.
 */
#ifndef CARTAO_H
#define CARTAO_H

#include <stdint.h>

#include "fs.h"

/* Inicia o cartão. 0 = ok; -1 = sem cartão / não respondeu. Pode ser chamada de
 * novo a qualquer momento (cartão inserido depois). */
int cartao_inicia(void);

int cartao_ok(void);
uint32_t cartao_blocos(void); /* capacidade em blocos de 512 B */

/* Disco para fs_monta / fs_formata. */
const fs_disco_t *cartao_disco(void);

#endif /* CARTAO_H */
