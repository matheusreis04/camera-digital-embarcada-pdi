/* camera.h — sensor OV7725: configuração pelo SCCB (I2C1) e captura pelo DCMI + DMA.
 *
 * Saída: RAW Bayer de 8 bits, 320x240 (QVGA), balanço de branco automático do sensor
 * DESLIGADO (quem faz o WB é o nosso ISP). Exposição e ganho continuam automáticos.
 * O clock da câmera (XCLK, 12 MHz no PA8) já sai do SystemClock_Config (MCO1).
 */
#ifndef CAMERA_H
#define CAMERA_H

#include <stdint.h>

#define CAMERA_LARGURA 320
#define CAMERA_ALTURA 240
#define CAMERA_BYTES (CAMERA_LARGURA * CAMERA_ALTURA) /* 1 byte por pixel */

/* Erros (valores negativos) */
#define CAMERA_OK 0
#define CAMERA_SEM_RESPOSTA (-1) /* ninguém respondeu no I2C: cabo/pinos/XCLK */
#define CAMERA_ID_ERRADO (-2)    /* respondeu, mas não é um OV7725 */
#define CAMERA_ERRO_ESCRITA (-3) /* falhou ao gravar algum registrador */
#define CAMERA_TIMEOUT (-4)      /* o quadro não chegou a tempo (DCMI/sincronismo) */
#define CAMERA_ERRO_DCMI (-5)    /* o DCMI acusou erro (overrun/sincronismo) */

typedef struct {
    uint16_t pid; /* produto: 0x7721 (ou 0x7722) no OV7725 */
    uint16_t mid; /* fabricante: 0x7FA2 (OmniVision) */
} camera_id_t;

/* Lê o ID, reseta e configura o sensor. Devolve CAMERA_OK ou um erro. */
int camera_inicia(camera_id_t *id);

/* Captura um quadro RAW em buf (CAMERA_BYTES bytes, alinhado a 32, numa RAM que o
 * DMA1 alcance: AXI SRAM ou SRAM D2, nunca a DTCM). Em recebidos, quantos bytes
 * chegaram (CAMERA_BYTES se o quadro veio inteiro). */
int camera_captura(uint8_t *buf, uint32_t *recebidos, uint32_t timeout_ms);

/* Acesso direto aos registradores (para testes pelo console). */
int camera_escreve_reg(uint8_t reg, uint8_t valor);
int camera_le_reg(uint8_t reg, uint8_t *valor);

/* Texto curto com o resultado de camera_inicia(), para mostrar no console. */
const char *camera_erro_texto(int erro);

#endif /* CAMERA_H */
