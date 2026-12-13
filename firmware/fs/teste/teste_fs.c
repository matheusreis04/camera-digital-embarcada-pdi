/* teste_fs.c — testa firmware/fs no PC, com um arquivo .img fazendo papel do cartão.
 *
 *   gcc -std=c99 -O2 -Wall -I.. teste_fs.c ../fs.c -o teste_fs && ./teste_fs cartao.img
 *
 * (ou rode testa_fs.py, que compila, roda e confere o .img com pc/extrai_slots.py)
 *
 * No fim deixa no .img um cartão com 3 slots ocupados, para o extrai_slots.py ler.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fs.h"

#define W 320
#define H 240
#define N_BYTES (W * H * 2)
#define SLOTS 3

static FILE *arq;
static int falhas = 0;
static uint32_t escritas = 0;

static int le(void *ctx, uint32_t bloco, uint8_t *buf, uint32_t n)
{
    (void)ctx;
    if (fseek(arq, (long)bloco * FS_BLOCO, SEEK_SET) != 0) {
        return -1;
    }
    memset(buf, 0, (size_t)n * FS_BLOCO); /* além do fim do arquivo = zeros */
    (void)fread(buf, FS_BLOCO, n, arq);
    return 0;
}

static int escreve(void *ctx, uint32_t bloco, const uint8_t *buf, uint32_t n)
{
    (void)ctx;
    escritas += n;
    if (fseek(arq, (long)bloco * FS_BLOCO, SEEK_SET) != 0) {
        return -1;
    }
    return fwrite(buf, FS_BLOCO, n, arq) == n ? 0 : -1;
}

#define CONFERE(cond)                                                    \
    do {                                                                 \
        if (!(cond)) {                                                   \
            printf("  FALHOU (linha %d): %s\n", __LINE__, #cond);        \
            falhas++;                                                    \
        }                                                                \
    } while (0)

/* Imagem RGB565 de teste: gradiente que depende de k (cada foto é diferente). */
static void gera(uint16_t *px, int k)
{
    int x, y;
    for (y = 0; y < H; y++) {
        for (x = 0; x < W; x++) {
            unsigned r = (unsigned)(x * 31 / (W - 1));
            unsigned g = (unsigned)((y * 63 / (H - 1) + k * 9) % 64);
            unsigned b = (unsigned)((k * 7 + x / 40) % 32);
            px[y * W + x] = (uint16_t)((r << 11) | (g << 5) | b);
        }
    }
}

static fs_cabecalho_t cab_para(int k, uint32_t n_bytes)
{
    fs_cabecalho_t c;
    memset(&c, 0, sizeof c);
    c.w = W;
    c.h = H;
    c.fmt = 3; /* ISP_FMT_RGB565 */
    c.modo = (uint8_t)k;
    c.n_bytes = n_bytes;
    c.tempo_ms = 1000u * (uint32_t)k;
    c.ganhos_wb_x1000[0] = 1500 + k;
    c.ganhos_wb_x1000[1] = 1000;
    c.ganhos_wb_x1000[2] = 1200 - k;
    c.preto_x1000 = 12000;
    c.contraste_x1000[0] = 20;
    c.contraste_x1000[1] = 950;
    return c;
}

int main(int argc, char **argv)
{
    static uint16_t img[W * H], lida[W * H];
    const char *nome = argc > 1 ? argv[1] : "cartao.img";
    fs_disco_t d;
    fs_cabecalho_t c, c2;
    int k, s, r, slots[6];
    uint32_t blocos_slot = 1u + N_BYTES / FS_BLOCO;

    arq = fopen(nome, "w+b");
    if (!arq) {
        printf("nao consegui criar %s\n", nome);
        return 2;
    }
    d.le = le;
    d.escreve = escreve;
    d.ctx = 0;
    /* espaço para exatamente 3 slots (+ superbloco e tabela) */
    d.total_blocos = 1u + 2u + SLOTS * blocos_slot;

    printf("1. cartao vazio -> sem formato\n");
    CONFERE(fs_monta(&d) == FS_SEM_FORMATO);
    CONFERE(fs_salva((const uint8_t *)img, &c) == FS_NAO_MONTADO);

    printf("2. formata\n");
    CONFERE(fs_formata(&d, W, H, 3, 2, 0) == FS_OK);
    CONFERE(fs_n_slots() == SLOTS);
    CONFERE(fs_super()->blocos_por_slot == 301u);
    CONFERE(fs_ocupados() == 0);
    CONFERE(fs_vizinho(-1, -1) == -1);

    printf("3. salva 5 fotos em 3 slots (buffer circular)\n");
    for (k = 1; k <= 5; k++) {
        gera(img, k);
        c = cab_para(k, N_BYTES);
        escritas = 0;
        slots[k] = fs_salva((const uint8_t *)img, &c);
        CONFERE(slots[k] >= 0);
        CONFERE(c.seq == (uint32_t)k);
        printf("   foto %d -> slot %d (seq %u, %u blocos escritos)\n", k, slots[k],
               (unsigned)c.seq, (unsigned)escritas);
    }
    CONFERE(slots[1] == 0 && slots[2] == 1 && slots[3] == 2);
    CONFERE(slots[4] == 0 && slots[5] == 1); /* sobrescreveu os mais velhos */
    CONFERE(fs_ocupados() == 3);

    printf("4. remonta e confere tabela, cabecalhos e pixels\n");
    CONFERE(fs_monta(&d) == FS_OK);
    CONFERE(fs_seq(0) == 4 && fs_seq(1) == 5 && fs_seq(2) == 3);
    for (k = 3; k <= 5; k++) {
        r = fs_carrega(slots[k], (uint8_t *)lida, sizeof lida, &c);
        gera(img, k);
        CONFERE(r == FS_OK);
        CONFERE(memcmp(img, lida, N_BYTES) == 0);
        c2 = cab_para(k, N_BYTES);
        CONFERE(c.modo == c2.modo && c.tempo_ms == c2.tempo_ms);
        CONFERE(c.ganhos_wb_x1000[0] == c2.ganhos_wb_x1000[0] && c.w == W && c.h == H);
    }
    CONFERE(fs_carrega(0, (uint8_t *)lida, 100, &c) == FS_GRANDE_DEMAIS);

    printf("5. navegacao cronologica\n");
    CONFERE(fs_vizinho(-1, -1) == slots[5]); /* mais nova */
    CONFERE(fs_vizinho(-1, +1) == slots[3]); /* mais velha */
    CONFERE(fs_vizinho(slots[5], -1) == slots[4]);
    CONFERE(fs_vizinho(slots[4], -1) == slots[3]);
    CONFERE(fs_vizinho(slots[3], -1) == -1);
    CONFERE(fs_vizinho(slots[3], +1) == slots[4]);

    printf("6. apaga\n");
    CONFERE(fs_apaga(slots[4]) == FS_OK);
    CONFERE(fs_apaga(slots[4]) == FS_SLOT_LIVRE);
    CONFERE(fs_apaga(99) == FS_SLOT_INVALIDO);
    CONFERE(fs_carrega(slots[4], (uint8_t *)lida, sizeof lida, &c) == FS_SLOT_LIVRE);
    CONFERE(fs_vizinho(slots[5], -1) == slots[3]);
    CONFERE(fs_monta(&d) == FS_OK && fs_ocupados() == 2);
    /* próxima foto vai para o slot livre, com sequência nova */
    gera(img, 6);
    c = cab_para(6, N_BYTES);
    s = fs_salva((const uint8_t *)img, &c);
    CONFERE(s == slots[4] && c.seq == 6);

    printf("7. pixel corrompido no cartao -> CRC acusa\n");
    {
        long pos = (long)((fs_super()->bloco_slots + (uint32_t)s * fs_super()->blocos_por_slot + 1u) *
                          FS_BLOCO + 1000u);
        int byte;
        fseek(arq, pos, SEEK_SET);
        byte = fgetc(arq);
        fseek(arq, pos, SEEK_SET);
        fputc(byte ^ 0x01, arq);
        CONFERE(fs_carrega(s, (uint8_t *)lida, sizeof lida, &c) == FS_CORROMPIDO);
        fseek(arq, pos, SEEK_SET);
        fputc(byte, arq); /* desfaz */
        CONFERE(fs_carrega(s, (uint8_t *)lida, sizeof lida, &c) == FS_OK);
    }

    printf("8. imagem que nao fecha em blocos inteiros (100x75 RGB565 = 15000 B)\n");
    {
        uint32_t n = 100u * 75u * 2u;
        gera(img, 7);
        c = cab_para(7, n);
        c.w = 100;
        c.h = 75;
        s = fs_salva((const uint8_t *)img, &c);
        CONFERE(s >= 0);
        memset(lida, 0xAA, sizeof lida);
        CONFERE(fs_carrega(s, (uint8_t *)lida, n, &c) == FS_OK);
        CONFERE(memcmp(img, lida, n) == 0);
        CONFERE(((uint8_t *)lida)[n] == 0xAA); /* não escreveu além de n */
        /* mais uma 320x240: o cartão final tem duas 320x240 e uma 100x75 */
        gera(img, 8);
        c = cab_para(8, N_BYTES);
        CONFERE(fs_salva((const uint8_t *)img, &c) >= 0);
    }

    printf("9. formatar de novo zera tudo\n");
    {
        fs_disco_t d2 = d;
        d2.total_blocos = 100; /* pequeno demais para 1 slot */
        CONFERE(fs_formata(&d2, W, H, 3, 2, 0) == FS_DISCO_PEQUENO);
    }
    CONFERE(fs_monta(&d) == FS_OK); /* o pequeno falhou antes de escrever */
    CONFERE(fs_ocupados() == 3);

    fclose(arq);
    if (falhas) {
        printf("\n%d verificacao(oes) falharam\n", falhas);
        return 1;
    }
    printf("\nOK: todas as verificacoes passaram. Cartao de teste em %s\n", nome);
    return 0;
}
