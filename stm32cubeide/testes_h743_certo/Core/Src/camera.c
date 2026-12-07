/* camera.c — sensor OV7725: SCCB (I2C1) + captura DCMI/DMA. Ver camera.h.
 *
 * Os valores dos registradores vêm da nota de aplicação da OmniVision, na versão
 * usada pelo OpenMV e pelo exemplo 08-DCMI2LCD da WeAct (terceiros/MiniSTM32H7xx),
 * que funcionam com esta placa. O que muda aqui: saída RAW Bayer 8 bits em QVGA e
 * o balanço de branco automático do sensor desligado.
 */
#include "camera.h"

#include "dcmi.h"
#include "i2c.h"
#include "main.h"

#define ENDERECO 0x42u   /* endereço SCCB de escrita (leitura = 0x43) */
#define TIMEOUT_I2C 50u  /* ms */

/* Registradores usados aqui (nomes da folha de dados do OV7725) */
#define REG_PID 0x0A
#define REG_VER 0x0B
#define REG_COM3 0x0C   /* espelhamento / inversão vertical */
#define REG_COM7 0x12   /* reset, resolução e formato de saída */
#define REG_COM8 0x13   /* liga/desliga AEC, AGC e AWB automáticos */
#define REG_HSTART 0x17
#define REG_HSIZE 0x18
#define REG_VSTART 0x19
#define REG_VSIZE 0x1A
#define REG_MIDH 0x1C
#define REG_MIDL 0x1D
#define REG_HOUTSIZE 0x29
#define REG_EXHCH 0x2A
#define REG_VOUTSIZE 0x2C
#define REG_HREF 0x32
#define REG_DSP_CTRL4 0x67
#define REG_DSPAUTO 0xAC

#define COM7_RESET 0x80
#define COM7_QVGA 0x40
#define COM7_BAYER_PROCESSADO 0x01 /* Bayer com correções do sensor, sem demosaico */
#define DSP_CTRL4_RAW8 0x02
#define COM8_AWB 0x02
#define COM3_VFLIP 0x80
#define COM3_ESPELHO 0x40

/* Configuração padrão (nota de aplicação, igual ao OpenMV). Termina em {0, 0}. */
static const uint8_t REGS_PADRAO[][2] = {
    {0x3D, 0x03}, /* COM12: compensação de offset DC */
    {0x17, 0x22}, /* HSTART */
    {0x18, 0xA4}, /* HSIZE */
    {0x19, 0x07}, /* VSTART */
    {0x1A, 0xF0}, /* VSIZE */
    {0x32, 0x00}, /* HREF */
    {0x29, 0xA0}, /* HOUTSIZE */
    {0x2C, 0xF0}, /* VOUTSIZE */
    {0x2A, 0x00}, /* EXHCH */
    {0x11, 0x81}, /* CLKRC: 12 MHz / 2 */
    {0x42, 0x7F}, /* TGT_B: alvo do nível de preto (azul) */
    {0x4D, 0x09}, /* FIXGAIN */
    {0x63, 0xE0}, /* AWB_CTRL0 */
    {0x64, 0xFF}, /* DSP_CTRL1 */
    {0x65, 0x2F}, /* DSP_CTRL2: DCW e zoom habilitados */
    {0x66, 0x00}, /* DSP_CTRL3 */
    {0x67, 0x48}, /* DSP_CTRL4 */
    {0x15, 0x02}, /* COM10: VSYNC negativo (casa com a polaridade do DCMI) */
    {0x13, 0xF0}, /* COM8 */
    {0x0D, 0x40}, /* COM4: PLL 4x */
    {0x0F, 0xC5}, /* COM6 */
    {0x14, 0x11}, /* COM9: teto de ganho automático */
    {0x22, 0x7F}, /* BDBASE */
    {0x23, 0x03}, /* BDSTEP */
    {0x24, 0x40}, /* AEW: faixa estável da exposição automática */
    {0x25, 0x30}, /* AEB */
    {0x26, 0xA1}, /* VPT */
    {0x2B, 0x00}, /* EXHCL */
    {0x6B, 0xAA}, /* AWB_CTRL3 */
    {0x13, 0xFF}, /* COM8: tudo automático (o AWB é desligado depois) */
    {0x90, 0x05}, /* EDGE1 */
    {0x91, 0x01}, /* DNSOFF */
    {0x92, 0x03}, /* EDGE2 */
    {0x93, 0x00}, /* EDGE3 */
    {0x94, 0xB0}, /* MTX1..6: matriz de cor (só vale para saída RGB/YUV) */
    {0x95, 0x9D},
    {0x96, 0x13},
    {0x97, 0x16},
    {0x98, 0x7B},
    {0x99, 0x91},
    {0x9A, 0x1E}, /* MTX_CTRL */
    {0x9B, 0x08}, /* BRIGHTNESS */
    {0x9C, 0x20}, /* CONTRAST */
    {0x9E, 0x81}, /* UVADJ0 */
    {0xA6, 0x06}, /* SDE */
    {0x7E, 0x0C}, /* GAM1..15 e SLOP: curva de gama do sensor (só saída RGB/YUV) */
    {0x7F, 0x16},
    {0x80, 0x2A},
    {0x81, 0x4E},
    {0x82, 0x61},
    {0x83, 0x6F},
    {0x84, 0x7B},
    {0x85, 0x86},
    {0x86, 0x8E},
    {0x87, 0x97},
    {0x88, 0xA4},
    {0x89, 0xAF},
    {0x8A, 0xC5},
    {0x8B, 0xD7},
    {0x8C, 0xE8},
    {0x8D, 0x20},
    {0x33, 0x00}, /* DM_LNL */
    {0x22, 0x7F}, /* BDBASE */
    {0x23, 0x03}, /* BDSTEP */
    {0x4A, 0x10}, /* LC_RADI: correção de lente */
    {0x49, 0x10}, /* LC_COEF */
    {0x4B, 0x14}, /* LC_COEFB */
    {0x4C, 0x17}, /* LC_COEFR */
    {0x46, 0x01}, /* LC_CTR */
    {0x0E, 0xF5}, /* COM5 */
    {0x00, 0x00},
};

/* ------------------------------------------------------------ SCCB */

int camera_escreve_reg(uint8_t reg, uint8_t valor)
{
    uint8_t dados[2] = {reg, valor};
    return HAL_I2C_Master_Transmit(&hi2c1, ENDERECO, dados, 2, TIMEOUT_I2C) == HAL_OK ? 0 : -1;
}

/* O SCCB não aceita "repeated start": escreve o endereço do registrador, encerra a
 * transação e só então lê (por isso não usa HAL_I2C_Mem_Read). */
int camera_le_reg(uint8_t reg, uint8_t *valor)
{
    if (HAL_I2C_Master_Transmit(&hi2c1, ENDERECO, &reg, 1, TIMEOUT_I2C) != HAL_OK) {
        return -1;
    }
    return HAL_I2C_Master_Receive(&hi2c1, ENDERECO | 1u, valor, 1, TIMEOUT_I2C) == HAL_OK
               ? 0
               : -1;
}

/* ------------------------------------------------------------ configuração */

static int le_id(camera_id_t *id)
{
    uint8_t a, b, c, d;
    if (camera_le_reg(REG_PID, &a) || camera_le_reg(REG_VER, &b) ||
        camera_le_reg(REG_MIDH, &c) || camera_le_reg(REG_MIDL, &d)) {
        return CAMERA_SEM_RESPOSTA;
    }
    id->pid = (uint16_t)((a << 8) | b);
    id->mid = (uint16_t)((c << 8) | d);
    if (id->mid != 0x7FA2u || (id->pid != 0x7721u && id->pid != 0x7722u)) {
        return CAMERA_ID_ERRADO;
    }
    return CAMERA_OK;
}

/* Janela e tamanho de saída para QVGA (320x240), como no OpenMV. Em QVGA o sensor
 * faz subamostragem, que mantém o mosaico de Bayer (não é o redimensionamento da DSP). */
static int configura_qvga(void)
{
    uint8_t com3, com7, href;
    int vflip, erro = 0;

    erro |= camera_le_reg(REG_COM3, &com3);
    vflip = (com3 & COM3_VFLIP) != 0;
    erro |= camera_escreve_reg(REG_HOUTSIZE, CAMERA_LARGURA >> 2);
    erro |= camera_escreve_reg(REG_VOUTSIZE, CAMERA_ALTURA >> 1);
    erro |= camera_escreve_reg(REG_EXHCH, (CAMERA_LARGURA & 3) | ((CAMERA_ALTURA & 1) << 2));
    erro |= camera_le_reg(REG_HREF, &href);
    erro |= camera_escreve_reg(REG_HREF, (uint8_t)((href & 0xBF) | (vflip ? 0x40 : 0x00)));
    erro |= camera_le_reg(REG_COM7, &com7);
    erro |= camera_escreve_reg(REG_COM7, (uint8_t)(com7 | COM7_QVGA));
    erro |= camera_escreve_reg(REG_HSTART, 0x3F);
    erro |= camera_escreve_reg(REG_HSIZE, 0x50);
    erro |= camera_escreve_reg(REG_VSTART, (uint8_t)(0x03 - vflip));
    erro |= camera_escreve_reg(REG_VSIZE, 0x78);
    erro |= camera_escreve_reg(REG_DSPAUTO, 0xFF);
    return erro;
}

int camera_inicia(camera_id_t *id)
{
    uint8_t com3, com7, com8;
    int i, erro;

    HAL_Delay(10); /* o XCLK já está ligado desde o SystemClock_Config */
    erro = le_id(id);
    if (erro != CAMERA_OK) {
        return erro;
    }

    /* reset por software e configuração padrão */
    if (camera_escreve_reg(REG_COM7, COM7_RESET)) {
        return CAMERA_ERRO_ESCRITA;
    }
    HAL_Delay(5);
    erro = 0;
    for (i = 0; REGS_PADRAO[i][0] != 0u; i++) {
        erro |= camera_escreve_reg(REGS_PADRAO[i][0], REGS_PADRAO[i][1]);
    }

    /* formato: RAW Bayer de 8 bits */
    erro |= camera_le_reg(REG_COM7, &com7);
    erro |= camera_escreve_reg(REG_COM7, (uint8_t)((com7 & 0xFC) | COM7_BAYER_PROCESSADO));
    erro |= camera_escreve_reg(REG_DSP_CTRL4, DSP_CTRL4_RAW8);

    /* imagem na posição certa para a montagem desta placa (igual ao exemplo da WeAct).
     * Atenção: espelhar/inverter muda o padrão Bayer que chega ao ISP. */
    erro |= camera_le_reg(REG_COM3, &com3);
    erro |= camera_escreve_reg(REG_COM3, (uint8_t)(com3 | COM3_VFLIP | COM3_ESPELHO));

    erro |= configura_qvga();

    /* WB automático do sensor desligado: o RAW sai "desbalanceado" e o nosso ISP corrige */
    erro |= camera_le_reg(REG_COM8, &com8);
    erro |= camera_escreve_reg(REG_COM8, (uint8_t)(com8 & ~COM8_AWB));

    HAL_Delay(300); /* exposição automática estabiliza */
    return erro ? CAMERA_ERRO_ESCRITA : CAMERA_OK;
}

const char *camera_erro_texto(int erro)
{
    switch (erro) {
    case CAMERA_OK: return "ok";
    case CAMERA_SEM_RESPOSTA: return "sem resposta no I2C (cabo, pinos ou XCLK)";
    case CAMERA_ID_ERRADO: return "ID diferente do OV7725";
    case CAMERA_ERRO_ESCRITA: return "falha ao gravar registradores";
    case CAMERA_TIMEOUT: return "quadro nao chegou (DCMI/sincronismo)";
    case CAMERA_ERRO_DCMI: return "erro no DCMI (overrun ou sincronismo)";
    default: return "erro desconhecido";
    }
}

/* ------------------------------------------------------------ captura */

static volatile uint8_t fim_quadro = 0;
static volatile uint8_t erro_dcmi = 0;

/* Chamados pela HAL dentro da interrupção do DCMI: só levantam flags. */
void HAL_DCMI_FrameEventCallback(DCMI_HandleTypeDef *h)
{
    (void)h;
    fim_quadro = 1;
}

void HAL_DCMI_ErrorCallback(DCMI_HandleTypeDef *h)
{
    (void)h;
    erro_dcmi = 1;
}

int camera_captura(uint8_t *buf, uint32_t *recebidos, uint32_t timeout_ms)
{
    uint32_t t0, faltam;

    /* Cache x DMA: o DMA escreve direto na RAM. Antes, grava no RAM o que estiver
     * pendente no cache e descarta as linhas (para nada velho sobrescrever o quadro);
     * depois, descarta de novo para a CPU ler o que o DMA escreveu. */
    SCB_CleanInvalidateDCache_by_Addr((uint32_t *)buf, CAMERA_BYTES);
    fim_quadro = 0;
    erro_dcmi = 0;
    if (HAL_DCMI_Start_DMA(&hdcmi, DCMI_MODE_SNAPSHOT, (uint32_t)buf, CAMERA_BYTES / 4u) !=
        HAL_OK) {
        return CAMERA_ERRO_DCMI;
    }
    t0 = HAL_GetTick();
    while (!fim_quadro && !erro_dcmi) {
        if (HAL_GetTick() - t0 > timeout_ms) {
            HAL_DCMI_Stop(&hdcmi);
            *recebidos = 0;
            return CAMERA_TIMEOUT;
        }
    }
    faltam = __HAL_DMA_GET_COUNTER(hdcmi.DMA_Handle); /* palavras de 32 bits que faltaram */
    HAL_DCMI_Stop(&hdcmi);
    SCB_InvalidateDCache_by_Addr((uint32_t *)buf, CAMERA_BYTES);
    *recebidos = CAMERA_BYTES - 4u * faltam;
    return erro_dcmi ? CAMERA_ERRO_DCMI : CAMERA_OK;
}
