#ifndef IMAGE_H
#define IMAGE_H
#include <stdint.h>

typedef struct {
    uint16_t w, h;
    uint8_t channels; /* 1 = RAW/gray, 3 = RGB */
    uint8_t *data;
} img_t;

int img_load_pnm(const char *path, img_t *img);
int img_save_ppm(const char *path, const img_t *img);
void img_free(img_t *img);

#endif
