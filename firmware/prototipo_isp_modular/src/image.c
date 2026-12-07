#include "image.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

static int read_token(FILE *f, char *buf, size_t cap) {
    int c; size_t n = 0;
    do {
        c = fgetc(f);
        if (c == '#') { while (c != '\n' && c != EOF) c = fgetc(f); }
    } while (isspace(c) || c == '#');
    if (c == EOF) return 0;
    do {
        if (n + 1 < cap) buf[n++] = (char)c;
        c = fgetc(f);
    } while (c != EOF && !isspace(c) && c != '#');
    if (c == '#') while (c != '\n' && c != EOF) c = fgetc(f);
    buf[n] = '\0';
    return 1;
}

int img_load_pnm(const char *path, img_t *img) {
    FILE *f = fopen(path, "rb");
    char tok[64];
    unsigned long w, h, maxv;
    if (!f) return 0;
    memset(img, 0, sizeof(*img));
    if (!read_token(f, tok, sizeof tok) || (strcmp(tok,"P5") && strcmp(tok,"P6"))) { fclose(f); return 0; }
    img->channels = (tok[1] == '5') ? 1 : 3;
    if (!read_token(f,tok,sizeof tok)) { fclose(f); return 0; } w = strtoul(tok,NULL,10);
    if (!read_token(f,tok,sizeof tok)) { fclose(f); return 0; } h = strtoul(tok,NULL,10);
    if (!read_token(f,tok,sizeof tok)) { fclose(f); return 0; } maxv = strtoul(tok,NULL,10);
    if (!w || !h || w > 65535 || h > 65535 || maxv != 255) { fclose(f); return 0; }
    img->w=(uint16_t)w; img->h=(uint16_t)h;
    size_t bytes=(size_t)w*h*img->channels;
    img->data=(uint8_t*)malloc(bytes);
    if (!img->data) { fclose(f); return 0; }
    if (fread(img->data,1,bytes,f)!=bytes) { img_free(img); fclose(f); return 0; }
    fclose(f);
    return 1;
}

int img_save_ppm(const char *path, const img_t *img) {
    if (!img || !img->data || img->channels != 3) return 0;
    FILE *f=fopen(path,"wb"); if(!f) return 0;
    fprintf(f,"P6\n%u %u\n255\n",img->w,img->h);
    size_t bytes=(size_t)img->w*img->h*3;
    int ok=(fwrite(img->data,1,bytes,f)==bytes);
    fclose(f); return ok;
}
void img_free(img_t *img) {
    if (img) { free(img->data); img->data=NULL; img->w=img->h=0; img->channels=0; }
}
