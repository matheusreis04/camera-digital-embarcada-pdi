/* usb_link.h — conversa com o PC pela porta COM virtual (USB CDC) do USB-C.
 *
 * É o lado da placa de ferramentas/placa.py. Dá três coisas:
 *   1. printf() sai pela porta COM;
 *   2. comandos de texto vindos do PC (um por linha):
 *        BOOT     reinicia direto no bootloader DFU (gravar sem apertar BOOT+RESET)
 *        PING     responde "PONG"
 *        FOTO     pede uma captura RAW      -> o laço principal decide o que fazer
 *        FOTOISP  pede uma captura com ISP  -> idem
 *   3. envio de imagens para o PC, num quadro binário misturado ao texto:
 *        "@@IMG" | w u16 | h u16 | fmt u8 | n u32 | crc32 u32 | n bytes de pixels
 *      (little-endian; fmt = isp_fmt_t; crc32 igual ao zlib.crc32 do Python)
 *
 * Como ligar no projeto do CubeIDE (projeto com USB_DEVICE em modo CDC):
 *   - em usbd_cdc_if.c, dentro de CDC_Receive_FS(), antes do return:
 *         usb_link_recebe(Buf, *Len);
 *   - em main.c, em USER CODE BEGIN 1 (antes de MPU, caches e HAL_Init):
 *         usb_link_checa_bootloader();
 *   - no linker script (.ld), uma seção que o startup não zera:
 *         .noinit (NOLOAD) : { . = ALIGN(4); *(.noinit) *(.noinit*) . = ALIGN(4); } >DTCMRAM
 *   - não é preciso mexer no syscalls.c: o _write() de lá é "weak" e este
 *     arquivo define o nosso.
 */
#ifndef USB_LINK_H
#define USB_LINK_H

#include <stdint.h>

#include "isp.h" /* img_t */

typedef enum {
    USB_CMD_NENHUM = 0,
    USB_CMD_FOTO_RAW,
    USB_CMD_FOTO_ISP
} usb_cmd_t;

/* Chamar no começo do main(): se o reset anterior foi um pedido de BOOT, pula
 * para o bootloader de ROM (DFU) e não volta. */
void usb_link_checa_bootloader(void);

/* Chamar em CDC_Receive_FS() (contexto de interrupção). */
void usb_link_recebe(const uint8_t *buf, uint32_t len);

/* Chamar no superloop: devolve o último pedido de foto e o apaga. */
usb_cmd_t usb_link_comando(void);

/* Envia uma imagem (qualquer formato do img_t). Bloqueia até terminar.
 * Devolve 1 se enviou, 0 se o PC não está conectado ou deu timeout. */
int usb_link_envia_imagem(const img_t *img);

/* Envia bytes crus pela porta COM. Mesmo retorno da função acima. */
int usb_link_envia(const uint8_t *dados, uint32_t n);

/* CRC-32 compatível com zlib.crc32 (também serve para o sistema de arquivos). */
uint32_t usb_link_crc32(const uint8_t *dados, uint32_t n);

#endif /* USB_LINK_H */
