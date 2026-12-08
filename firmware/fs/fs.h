/* fs.h — sistema de arquivos próprio da câmera: slots de tamanho fixo, sem FAT.
 *
 * O cartão vira uma sequência de blocos de 512 B (ATENÇÃO: o cartão deixa de ser
 * legível pelo Windows; use um cartão só para a câmera e pc/extrai_slots.py para
 * tirar as fotos dele).
 *
 *   bloco 0             superbloco: assinatura, versão, resolução, formato,
 *                       blocos por slot, nº de slots, onde começam tabela e slots
 *   blocos 1..T         tabela de slots: 1 uint32 por slot = nº de sequência
 *                       (0 = livre). 128 slots por bloco.
 *   blocos T+1..        slots. Cada slot = 1 bloco de cabeçalho + os pixels.
 *                       QVGA RGB565: 1 + 300 = 301 blocos (154 KB).
 *
 * Buffer circular: sem slot livre, fs_salva sobrescreve o de menor sequência.
 * fs_apaga só marca o slot como livre na tabela.
 *
 * Ordem de escrita segura (se a energia cair no meio, nada fica "meio salvo"):
 *   (se o slot estava ocupado: marca livre) -> pixels -> cabeçalho com CRC ->
 *   só então marca ocupado na tabela.
 *
 * Código portável PC/MCU: a leitura/escrita de blocos vem de fora (fs_disco_t):
 * na placa é o driver do SDMMC (Core/Src/cartao.c); no PC, um arquivo .img
 * (firmware/fs/teste). Sem malloc: a tabela fica em RAM estática (1 KB).
 * Todos os números no disco são little-endian.
 */
#ifndef FS_H
#define FS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FS_BLOCO 512u
#define FS_MAX_SLOTS 256u
#define FS_VERSAO 1u

/* Erros (negativos) */
#define FS_OK 0
#define FS_ERRO_DISCO (-1)      /* a leitura/escrita de blocos falhou */
#define FS_SEM_FORMATO (-2)     /* não há superbloco nosso: precisa de fs_formata */
#define FS_NAO_MONTADO (-3)     /* chame fs_monta antes */
#define FS_SLOT_INVALIDO (-4)   /* número de slot fora da faixa */
#define FS_SLOT_LIVRE (-5)      /* slot sem foto */
#define FS_CORROMPIDO (-6)      /* cabeçalho ou CRC dos pixels não confere */
#define FS_GRANDE_DEMAIS (-7)   /* a imagem não cabe no slot / no buffer */
#define FS_DISCO_PEQUENO (-8)   /* não cabe nem um slot */

/* Camada de blocos. Cada função devolve 0 se deu certo. */
typedef struct {
    int (*le)(void *ctx, uint32_t bloco, uint8_t *buf, uint32_t n_blocos);
    int (*escreve)(void *ctx, uint32_t bloco, const uint8_t *buf, uint32_t n_blocos);
    void *ctx;
    uint32_t total_blocos; /* capacidade do disco (para fs_formata) */
} fs_disco_t;

/* Cabeçalho de uma foto (o que vai no 1º bloco do slot, além do CRC). */
typedef struct {
    uint32_t seq;        /* nº de sequência (preenchido por fs_salva) */
    uint16_t w, h;
    uint8_t fmt;         /* isp_fmt_t */
    uint8_t modo;        /* modo do ISP usado (do app) */
    uint32_t n_bytes;    /* tamanho dos pixels */
    uint32_t crc;        /* CRC-32 dos pixels (preenchido por fs_salva) */
    uint32_t tempo_ms;   /* relógio da placa quando a foto foi tirada */
    int32_t ganhos_wb_x1000[3];
    int32_t preto_x1000;
    int32_t contraste_x1000[2];
} fs_cabecalho_t;

typedef struct {
    uint16_t w, h;
    uint8_t fmt;
    uint32_t blocos_por_slot;
    uint32_t n_slots;
    uint32_t bloco_tabela;
    uint32_t blocos_tabela;
    uint32_t bloco_slots;
} fs_super_t;

/* Lê o superbloco e a tabela. FS_OK, FS_SEM_FORMATO ou FS_ERRO_DISCO. */
int fs_monta(const fs_disco_t *disco);

/* Apaga tudo e cria um sistema novo para imagens w x h no formato fmt
 * (bytes_por_pixel = 1, 2 ou 3...). n_slots = 0: o máximo que couber (até
 * FS_MAX_SLOTS). Deixa montado. */
int fs_formata(const fs_disco_t *disco, uint16_t w, uint16_t h, uint8_t fmt,
               uint32_t bytes_por_pixel, uint32_t n_slots);

int fs_montado(void);
const fs_super_t *fs_super(void);

/* Grava uma foto. Preenche cab->seq e cab->crc. Devolve o nº do slot (>= 0) ou erro. */
int fs_salva(const uint8_t *pixels, fs_cabecalho_t *cab);

/* Lê a foto do slot para buf (tam_buf >= n_bytes da foto) e o cabeçalho para cab.
 * Confere os CRCs do cabeçalho e dos pixels. FS_OK ou erro. */
int fs_carrega(int slot, uint8_t *buf, uint32_t tam_buf, fs_cabecalho_t *cab);

/* Só o cabeçalho (rápido: 1 bloco). */
int fs_le_cabecalho(int slot, fs_cabecalho_t *cab);

/* Marca o slot como livre. */
int fs_apaga(int slot);

/* Listagem */
uint32_t fs_n_slots(void);
uint32_t fs_seq(int slot);      /* 0 = livre */
uint32_t fs_ocupados(void);

/* Navegação em ordem cronológica: o slot ocupado com a sequência imediatamente
 * maior (dir > 0) ou menor (dir < 0) que a do slot dado. slot < 0: o mais novo
 * (dir < 0) ou o mais velho (dir > 0). Devolve -1 se não houver. */
int fs_vizinho(int slot, int dir);

/* CRC-32 igual ao zlib.crc32 do Python. */
uint32_t fs_crc32(const uint8_t *dados, uint32_t n);

const char *fs_erro_texto(int erro);

#ifdef __cplusplus
}
#endif

#endif /* FS_H */
