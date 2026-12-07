#ifndef ISP_H
#define ISP_H
#include "image.h"

typedef struct {
    float red_gain, green_gain, blue_gain;
    float gamma;
    float contrast_low_percentile, contrast_high_percentile;
    uint8_t black_level;
} isp_params_t;

void isp_default_params(isp_params_t *p);
void isp_black_level(const img_t *raw, img_t *out, uint8_t black_level);
int isp_demosaic_rggb(const img_t *raw, img_t *rgb);
void isp_white_balance_gray_world(img_t *rgb, float *r_gain, float *g_gain, float *b_gain);
void isp_white_balance_white_patch(img_t *rgb, float *r_gain, float *g_gain, float *b_gain);
void isp_gamma(img_t *rgb, float gamma);
void isp_contrast_percentile(img_t *rgb, float low_pct, float high_pct);
void isp_histogram_equalize(img_t *rgb);
int isp_apply_algorithm(const img_t *input, img_t *output, const char *algorithm, isp_params_t *params);
int isp_process_raw_rggb(const img_t *raw, img_t *rgb, isp_params_t *params);
int isp_process_rgb(const img_t *input, img_t *output, isp_params_t *params);

#endif
