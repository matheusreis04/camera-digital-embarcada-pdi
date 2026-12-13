/* fs.c — ver fs.h. */
#include "fs.h"

#include <string.h>

#define ASSINATURA "PDICAMFS"
#define MAGICO_SLOT "SLOT"
#define POR_BLOCO_TABELA (FS_BLOCO / 4u) /* entradas da tabela por bloco */
#define TAM_SUPER 44u                    /* bytes usados do superbloco */
#define TAM_CAB 56u                      /* bytes usados do cabeçalho do slot */

static fs_disco_t disco;
static fs_super_t sb;
static uint32_t tabela[FS_MAX_SLOTS];
static int montado = 0;
/* Bloco de rascunho. Alinhado a 4 por causa do DMA/FIFO dos drivers de cartão. */
static uint8_t tmp[FS_BLOCO] __attribute__((aligned(32)));

/* ------------------------------------------------------------ utilidades */

uint32_t fs_crc32(const uint8_t *dados, uint32_t n)
{
    /* Tabela de 1 KB gerada na 1ª chamada: ~8x mais rápido que bit a bit
     * (CRC de 150 KB: ~1 ms na placa em vez de ~8 ms). */
    static uint32_t t[256];
    static int pronta = 0;
    uint32_t crc = 0xFFFFFFFFu;
    uint32_t i;
    if (!pronta) {
        for (i = 0; i < 256u; i++) {
            uint32_t c = i;
            int b;
            for (b = 0; b < 8; b++) {
                c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
            }
            t[i] = c;
        }
        pronta = 1;
    }
    for (i = 0; i < n; i++) {
        crc = t[(crc ^ dados[i]) & 0xFFu] ^ (crc >> 8);
    }
    return ~crc;
}

static void poe16(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void poe32(uint8_t *p, uint32_t v)
{
    poe16(p, v);
    poe16(p + 2, v >> 16);
}

static uint16_t le16(const uint8_t *p)
{
    return (uint16_t)(p[0] | (p[1] << 8));
}

static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)le16(p) | ((uint32_t)le16(p + 2) << 16);
}

static int le_blocos(uint32_t bloco, uint8_t *buf, uint32_t n)
{
    return disco.le(disco.ctx, bloco, buf, n) == 0 ? FS_OK : FS_ERRO_DISCO;
}

static int escreve_blocos(uint32_t bloco, const uint8_t *buf, uint32_t n)
{
    return disco.escreve(disco.ctx, bloco, buf, n) == 0 ? FS_OK : FS_ERRO_DISCO;
}

static uint32_t bloco_do_slot(int slot)
{
    return sb.bloco_slots + (uint32_t)slot * sb.blocos_por_slot;
}

/* Regrava o bloco da tabela que contém o slot. */
static int grava_tabela(int slot)
{
    uint32_t b = (uint32_t)slot / POR_BLOCO_TABELA;
    uint32_t i;
    memset(tmp, 0, sizeof tmp);
    for (i = 0; i < POR_BLOCO_TABELA; i++) {
        uint32_t s = b * POR_BLOCO_TABELA + i;
        if (s < sb.n_slots) {
            poe32(tmp + 4u * i, tabela[s]);
        }
    }
    return escreve_blocos(sb.bloco_tabela + b, tmp, 1);
}

/* ------------------------------------------------------------ montagem */

int fs_monta(const fs_disco_t *d)
{
    uint32_t b, i;
    disco = *d;
    montado = 0;
    if (le_blocos(0, tmp, 1) != FS_OK) {
        return FS_ERRO_DISCO;
    }
    if (memcmp(tmp, ASSINATURA, 8) != 0 || le32(tmp + 8) != FS_VERSAO ||
        le32(tmp + 40) != fs_crc32(tmp, 40)) {
        return FS_SEM_FORMATO;
    }
    sb.w = le16(tmp + 12);
    sb.h = le16(tmp + 14);
    sb.fmt = tmp[16];
    sb.blocos_por_slot = le32(tmp + 20);
    sb.n_slots = le32(tmp + 24);
    sb.bloco_tabela = le32(tmp + 28);
    sb.blocos_tabela = le32(tmp + 32);
    sb.bloco_slots = le32(tmp + 36);
    if (sb.n_slots == 0u || sb.n_slots > FS_MAX_SLOTS || sb.blocos_por_slot < 2u) {
        return FS_SEM_FORMATO;
    }
    for (b = 0; b < sb.blocos_tabela; b++) {
        if (le_blocos(sb.bloco_tabela + b, tmp, 1) != FS_OK) {
            return FS_ERRO_DISCO;
        }
        for (i = 0; i < POR_BLOCO_TABELA; i++) {
            uint32_t s = b * POR_BLOCO_TABELA + i;
            if (s < sb.n_slots) {
                tabela[s] = le32(tmp + 4u * i);
            }
        }
    }
    montado = 1;
    return FS_OK;
}

int fs_formata(const fs_disco_t *d, uint16_t w, uint16_t h, uint8_t fmt,
               uint32_t bytes_por_pixel, uint32_t n_slots)
{
    uint32_t bytes = (uint32_t)w * h * bytes_por_pixel;
    uint32_t b, cabem;
    int r;

    disco = *d;
    montado = 0;
    sb.w = w;
    sb.h = h;
    sb.fmt = fmt;
    sb.blocos_por_slot = 1u + (bytes + FS_BLOCO - 1u) / FS_BLOCO;
    sb.bloco_tabela = 1;
    /* tabela do tamanho máximo, para caber qualquer n_slots */
    sb.blocos_tabela = (FS_MAX_SLOTS + POR_BLOCO_TABELA - 1u) / POR_BLOCO_TABELA;
    sb.bloco_slots = sb.bloco_tabela + sb.blocos_tabela;
    if (disco.total_blocos <= sb.bloco_slots) {
        return FS_DISCO_PEQUENO;
    }
    cabem = (disco.total_blocos - sb.bloco_slots) / sb.blocos_por_slot;
    if (cabem > FS_MAX_SLOTS) {
        cabem = FS_MAX_SLOTS;
    }
    if (n_slots == 0u || n_slots > cabem) {
        n_slots = cabem;
    }
    if (n_slots == 0u) {
        return FS_DISCO_PEQUENO;
    }
    sb.n_slots = n_slots;

    /* 1º apaga o superbloco antigo: se cair a energia no meio, o cartão fica
     * "sem formato" em vez de um superbloco novo com a tabela velha. */
    memset(tmp, 0, sizeof tmp);
    if ((r = escreve_blocos(0, tmp, 1)) != FS_OK) {
        return r;
    }
    for (b = 0; b < sb.blocos_tabela; b++) {
        if ((r = escreve_blocos(sb.bloco_tabela + b, tmp, 1)) != FS_OK) {
            return r;
        }
    }
    memset(tabela, 0, sizeof tabela);

    memcpy(tmp, ASSINATURA, 8);
    poe32(tmp + 8, FS_VERSAO);
    poe16(tmp + 12, sb.w);
    poe16(tmp + 14, sb.h);
    tmp[16] = sb.fmt;
    poe32(tmp + 20, sb.blocos_por_slot);
    poe32(tmp + 24, sb.n_slots);
    poe32(tmp + 28, sb.bloco_tabela);
    poe32(tmp + 32, sb.blocos_tabela);
    poe32(tmp + 36, sb.bloco_slots);
    poe32(tmp + 40, fs_crc32(tmp, 40));
    if ((r = escreve_blocos(0, tmp, 1)) != FS_OK) {
        return r;
    }
    montado = 1;
    return FS_OK;
}

int fs_montado(void)
{
    return montado;
}

const fs_super_t *fs_super(void)
{
    return montado ? &sb : 0;
}

/* ------------------------------------------------------------ listagem */

uint32_t fs_n_slots(void)
{
    return montado ? sb.n_slots : 0u;
}

uint32_t fs_seq(int slot)
{
    if (!montado || slot < 0 || (uint32_t)slot >= sb.n_slots) {
        return 0;
    }
    return tabela[slot];
}

uint32_t fs_ocupados(void)
{
    uint32_t i, n = 0;
    for (i = 0; i < fs_n_slots(); i++) {
        n += tabela[i] != 0u;
    }
    return n;
}

int fs_vizinho(int slot, int dir)
{
    uint32_t ref, i;
    int melhor = -1;
    if (!montado) {
        return -1;
    }
    if (slot < 0) {
        ref = dir < 0 ? 0xFFFFFFFFu : 0u; /* procura o mais novo / o mais velho */
    } else {
        ref = fs_seq(slot);
    }
    for (i = 0; i < sb.n_slots; i++) {
        uint32_t s = tabela[i];
        if (s == 0u) {
            continue;
        }
        if (dir > 0 && s > ref && (melhor < 0 || s < tabela[melhor])) {
            melhor = (int)i;
        }
        if (dir < 0 && s < ref && (melhor < 0 || s > tabela[melhor])) {
            melhor = (int)i;
        }
    }
    return melhor;
}

/* ------------------------------------------------------------ fotos */

static void serializa_cab(const fs_cabecalho_t *c)
{
    int k;
    memset(tmp, 0, sizeof tmp);
    memcpy(tmp, MAGICO_SLOT, 4);
    poe32(tmp + 4, c->seq);
    poe16(tmp + 8, c->w);
    poe16(tmp + 10, c->h);
    tmp[12] = c->fmt;
    tmp[13] = c->modo;
    poe32(tmp + 16, c->n_bytes);
    poe32(tmp + 20, c->crc);
    poe32(tmp + 24, c->tempo_ms);
    for (k = 0; k < 3; k++) {
        poe32(tmp + 28 + 4 * k, (uint32_t)c->ganhos_wb_x1000[k]);
    }
    poe32(tmp + 40, (uint32_t)c->preto_x1000);
    poe32(tmp + 44, (uint32_t)c->contraste_x1000[0]);
    poe32(tmp + 48, (uint32_t)c->contraste_x1000[1]);
    poe32(tmp + 52, fs_crc32(tmp, 52));
}

int fs_le_cabecalho(int slot, fs_cabecalho_t *c)
{
    int k, r;
    if (!montado) {
        return FS_NAO_MONTADO;
    }
    if (slot < 0 || (uint32_t)slot >= sb.n_slots) {
        return FS_SLOT_INVALIDO;
    }
    if (tabela[slot] == 0u) {
        return FS_SLOT_LIVRE;
    }
    if ((r = le_blocos(bloco_do_slot(slot), tmp, 1)) != FS_OK) {
        return r;
    }
    if (memcmp(tmp, MAGICO_SLOT, 4) != 0 || le32(tmp + 52) != fs_crc32(tmp, 52) ||
        le32(tmp + 4) != tabela[slot]) {
        return FS_CORROMPIDO;
    }
    c->seq = le32(tmp + 4);
    c->w = le16(tmp + 8);
    c->h = le16(tmp + 10);
    c->fmt = tmp[12];
    c->modo = tmp[13];
    c->n_bytes = le32(tmp + 16);
    c->crc = le32(tmp + 20);
    c->tempo_ms = le32(tmp + 24);
    for (k = 0; k < 3; k++) {
        c->ganhos_wb_x1000[k] = (int32_t)le32(tmp + 28 + 4 * k);
    }
    c->preto_x1000 = (int32_t)le32(tmp + 40);
    c->contraste_x1000[0] = (int32_t)le32(tmp + 44);
    c->contraste_x1000[1] = (int32_t)le32(tmp + 48);
    return FS_OK;
}

int fs_salva(const uint8_t *pixels, fs_cabecalho_t *c)
{
    uint32_t i, maior = 0, cheios, resto;
    int slot = -1, r;

    if (!montado) {
        return FS_NAO_MONTADO;
    }
    if (c->n_bytes > (sb.blocos_por_slot - 1u) * FS_BLOCO) {
        return FS_GRANDE_DEMAIS;
    }
    /* Escolhe o slot: o primeiro livre; sem livre, o de menor sequência. */
    for (i = 0; i < sb.n_slots; i++) {
        if (tabela[i] > maior) {
            maior = tabela[i];
        }
        if (slot < 0 && tabela[i] == 0u) {
            slot = (int)i;
        }
    }
    if (slot < 0) {
        slot = 0;
        for (i = 1; i < sb.n_slots; i++) {
            if (tabela[i] < tabela[slot]) {
                slot = (int)i;
            }
        }
        /* vai sobrescrever: marca livre antes de mexer nos pixels */
        tabela[slot] = 0;
        if ((r = grava_tabela(slot)) != FS_OK) {
            return r;
        }
    }

    /* pixels: blocos inteiros direto do buffer, a sobra pelo rascunho */
    cheios = c->n_bytes / FS_BLOCO;
    resto = c->n_bytes % FS_BLOCO;
    if (cheios > 0u && (r = escreve_blocos(bloco_do_slot(slot) + 1u, pixels, cheios)) != FS_OK) {
        return r;
    }
    if (resto > 0u) {
        memset(tmp, 0, sizeof tmp);
        memcpy(tmp, pixels + cheios * FS_BLOCO, resto);
        if ((r = escreve_blocos(bloco_do_slot(slot) + 1u + cheios, tmp, 1)) != FS_OK) {
            return r;
        }
    }

    /* cabeçalho com CRC */
    c->seq = maior + 1u;
    c->crc = fs_crc32(pixels, c->n_bytes);
    serializa_cab(c);
    if ((r = escreve_blocos(bloco_do_slot(slot), tmp, 1)) != FS_OK) {
        return r;
    }

    /* só agora o slot passa a existir */
    tabela[slot] = c->seq;
    if ((r = grava_tabela(slot)) != FS_OK) {
        tabela[slot] = 0;
        return r;
    }
    return slot;
}

int fs_carrega(int slot, uint8_t *buf, uint32_t tam_buf, fs_cabecalho_t *c)
{
    uint32_t cheios, resto;
    int r = fs_le_cabecalho(slot, c);
    if (r != FS_OK) {
        return r;
    }
    if (c->n_bytes > tam_buf || c->n_bytes > (sb.blocos_por_slot - 1u) * FS_BLOCO) {
        return FS_GRANDE_DEMAIS;
    }
    cheios = c->n_bytes / FS_BLOCO;
    resto = c->n_bytes % FS_BLOCO;
    if (cheios > 0u && (r = le_blocos(bloco_do_slot(slot) + 1u, buf, cheios)) != FS_OK) {
        return r;
    }
    if (resto > 0u) {
        if ((r = le_blocos(bloco_do_slot(slot) + 1u + cheios, tmp, 1)) != FS_OK) {
            return r;
        }
        memcpy(buf + cheios * FS_BLOCO, tmp, resto);
    }
    return fs_crc32(buf, c->n_bytes) == c->crc ? FS_OK : FS_CORROMPIDO;
}

int fs_apaga(int slot)
{
    if (!montado) {
        return FS_NAO_MONTADO;
    }
    if (slot < 0 || (uint32_t)slot >= sb.n_slots) {
        return FS_SLOT_INVALIDO;
    }
    if (tabela[slot] == 0u) {
        return FS_SLOT_LIVRE;
    }
    tabela[slot] = 0;
    return grava_tabela(slot);
}

const char *fs_erro_texto(int erro)
{
    switch (erro) {
    case FS_OK: return "ok";
    case FS_ERRO_DISCO: return "erro de leitura/escrita no cartao";
    case FS_SEM_FORMATO: return "cartao sem formato (formate pelo menu)";
    case FS_NAO_MONTADO: return "sistema de arquivos nao montado";
    case FS_SLOT_INVALIDO: return "slot invalido";
    case FS_SLOT_LIVRE: return "slot vazio";
    case FS_CORROMPIDO: return "foto corrompida (CRC)";
    case FS_GRANDE_DEMAIS: return "imagem grande demais";
    case FS_DISCO_PEQUENO: return "cartao pequeno demais";
    default: return erro >= 0 ? "ok" : "erro desconhecido";
    }
}
