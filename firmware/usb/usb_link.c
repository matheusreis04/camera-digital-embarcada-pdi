/* usb_link.c — ver usb_link.h. */
#include "usb_link.h"

#include "main.h" /* HAL e CMSIS do projeto gerado pelo CubeIDE */
#include "usbd_cdc_if.h"

extern USBD_HandleTypeDef hUsbDeviceFS; /* criado pelo CubeIDE em usb_device.c */

#define MAGICO_BOOT 0xB007B007u
#define END_BOOTLOADER 0x1FF09800u /* bootloader de ROM do STM32H743 (AN2606) */
#define PEDACO 1000u               /* bytes por chamada de CDC_Transmit_FS */
#define TIMEOUT_MS 200u          /* texto (printf): se o PC não lê, desiste rápido */
#define TIMEOUT_IMAGEM_MS 2000u  /* imagem: cortar no meio estraga o quadro inteiro */

/* Sobrevive ao NVIC_SystemReset() porque o startup não zera a seção .noinit.
 * Fica na DTCM, cujo ECC é de 32 bits: escrever a palavra inteira basta para
 * inicializá-lo (na AXI SRAM o ECC é de 64 bits). */
static uint32_t pedido_boot __attribute__((section(".noinit")));

static volatile usb_cmd_t cmd_pendente = USB_CMD_NENHUM;
static char linha[16];
static uint32_t n_linha = 0;

/* ================================================================ bootloader */

void usb_link_checa_bootloader(void)
{
    uint32_t pilha, entrada;
    int reset_por_software = (RCC->RSR & RCC_RSR_SFTRSTF) != 0u;

    RCC->RSR |= RCC_RSR_RMVF; /* limpa as causas de reset para o próximo boot */
    if (!reset_por_software) {
        /* Ao ligar a placa a RAM tem lixo e ECC ainda não inicializado: ler pode
         * dar erro de barramento. Só escreve (o que inicializa o ECC da palavra). */
        pedido_boot = 0;
        return;
    }
    if (pedido_boot != MAGICO_BOOT) {
        return;
    }
    pedido_boot = 0;
    /* Logo após o reset o chip está "limpo" (sem PLL, caches, USB nem
     * interrupções), que é o estado que o bootloader espera. */
    pilha = *(volatile uint32_t *)END_BOOTLOADER;
    entrada = *(volatile uint32_t *)(END_BOOTLOADER + 4u);
    __set_MSP(pilha);
    ((void (*)(void))entrada)();
}

static void reinicia_no_bootloader(void)
{
    pedido_boot = MAGICO_BOOT;
    __DSB();
    NVIC_SystemReset();
}

/* ================================================================ recepção */

static int igual(const char *a, const char *b)
{
    while (*a != '\0' && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}

static void executa_linha(void)
{
    if (igual(linha, "BOOT")) {
        /* Tratado aqui mesmo, na interrupção: funciona até com o laço
         * principal ocupado num ISP demorado. */
        reinicia_no_bootloader();
    } else if (igual(linha, "PING")) {
        static const uint8_t PONG[] = "PONG\r\n";
        CDC_Transmit_FS((uint8_t *)PONG, sizeof PONG - 1u);
    } else if (igual(linha, "FOTO")) {
        cmd_pendente = USB_CMD_FOTO_RAW;
    } else if (igual(linha, "FOTOISP")) {
        cmd_pendente = USB_CMD_FOTO_ISP;
    }
}

void usb_link_recebe(const uint8_t *buf, uint32_t len)
{
    uint32_t i;
    for (i = 0; i < len; i++) {
        char c = (char)buf[i];
        if (c == '\r' || c == '\n') {
            if (n_linha > 0u) {
                linha[n_linha] = '\0';
                executa_linha();
            }
            n_linha = 0;
        } else if (n_linha < sizeof linha - 1u) {
            linha[n_linha++] = c;
        }
    }
}

usb_cmd_t usb_link_comando(void)
{
    usb_cmd_t c = cmd_pendente;
    cmd_pendente = USB_CMD_NENHUM;
    return c;
}

/* ================================================================ envio */

static int conectado(void)
{
    return hUsbDeviceFS.dev_state == USBD_STATE_CONFIGURED && hUsbDeviceFS.pClassData != NULL;
}

static int envia(const uint8_t *dados, uint32_t n, uint32_t timeout_ms)
{
    /* Cabo ligado mas nenhum programa com a porta COM aberta: o PC não lê e cada
     * envio esperaria TIMEOUT_MS. Depois do primeiro timeout, descarta na hora
     * até o PC voltar a ler (TxState livre). */
    static int travado = 0;
    USBD_CDC_HandleTypeDef *cdc;
    uint32_t t0;

    if (!conectado()) {
        return 0; /* sem PC: descarta em vez de travar o firmware */
    }
    cdc = (USBD_CDC_HandleTypeDef *)hUsbDeviceFS.pClassData;
    if (travado) {
        if (cdc->TxState != 0u) {
            return 0;
        }
        travado = 0;
    }
    while (n > 0u) {
        uint16_t pedaco = (uint16_t)(n > PEDACO ? PEDACO : n);
        t0 = HAL_GetTick();
        /* BUSY = o pedaço anterior ainda está saindo. */
        while (CDC_Transmit_FS((uint8_t *)dados, pedaco) == USBD_BUSY) {
            if (HAL_GetTick() - t0 > timeout_ms) {
                travado = 1;
                return 0;
            }
        }
        dados += pedaco;
        n -= pedaco;
    }
    /* Espera o último pedaço sair: o buffer é do chamador e pode sumir. */
    t0 = HAL_GetTick();
    while (cdc->TxState != 0u) {
        if (HAL_GetTick() - t0 > timeout_ms) {
            travado = 1;
            return 0;
        }
    }
    return 1;
}

int usb_link_envia(const uint8_t *dados, uint32_t n)
{
    return envia(dados, n, TIMEOUT_MS);
}

/* printf() -> porta COM. Substitui o _write "weak" do syscalls.c do CubeIDE. */
int _write(int arquivo, char *ptr, int len)
{
    (void)arquivo;
    usb_link_envia((const uint8_t *)ptr, (uint32_t)len);
    return len;
}

uint32_t usb_link_crc32(const uint8_t *dados, uint32_t n)
{
    uint32_t crc = 0xFFFFFFFFu;
    uint32_t i;
    int b;
    for (i = 0; i < n; i++) {
        crc ^= dados[i];
        for (b = 0; b < 8; b++) {
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
        }
    }
    return ~crc;
}

static void poe_u16(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void poe_u32(uint8_t *p, uint32_t v)
{
    poe_u16(p, v);
    poe_u16(p + 2, v >> 16);
}

int usb_link_envia_imagem(const img_t *img)
{
    uint8_t cab[18] = {'@', '@', 'I', 'M', 'G'};
    uint32_t n = isp_tamanho(img->w, img->h, (isp_fmt_t)img->fmt);

    poe_u16(cab + 5, img->w);
    poe_u16(cab + 7, img->h);
    cab[9] = img->fmt;
    poe_u32(cab + 10, n);
    poe_u32(cab + 14, usb_link_crc32(img->data, n));
    return envia(cab, sizeof cab, TIMEOUT_IMAGEM_MS) && envia(img->data, n, TIMEOUT_IMAGEM_MS);
}
