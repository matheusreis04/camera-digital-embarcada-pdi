#include "isp.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>

static uint8_t clamp_u8(float v) {
    if (v < 0.0f) return 0;
    if (v > 255.0f) return 255;
    return (uint8_t)(v + 0.5f);
}
void isp_default_params(isp_params_t *p) {
    p->red_gain=p->green_gain=p->blue_gain=1.0f;
    p->gamma=2.2f;
    p->contrast_low_percentile=1.0f;
    p->contrast_high_percentile=99.0f;
    p->black_level=0;
}
void isp_black_level(const img_t *raw, img_t *out, uint8_t black_level) {
    size_t n=(size_t)raw->w*raw->h;
    out->w=raw->w; out->h=raw->h; out->channels=1;
    out->data=(uint8_t*)malloc(n);
    if(!out->data) return;
    for(size_t i=0;i<n;i++) out->data[i]=(raw->data[i] > black_level) ? (uint8_t)(raw->data[i]-black_level) : 0;
}
static int color_at(int x,int y) {
    if ((y&1)==0) return ((x&1)==0) ? 0 : 1;
    return ((x&1)==0) ? 1 : 2;
}
int isp_demosaic_rggb(const img_t *raw, img_t *rgb) {
    if(!raw || !raw->data || raw->channels!=1 || raw->w<2 || raw->h<2) return 0;
    size_t n=(size_t)raw->w*raw->h*3;
    rgb->data=(uint8_t*)malloc(n); if(!rgb->data) return 0;
    rgb->w=raw->w; rgb->h=raw->h; rgb->channels=3;
    for(int y=0;y<raw->h;y++) for(int x=0;x<raw->w;x++) {
        size_t p=((size_t)y*raw->w+x)*3;
        for(int c=0;c<3;c++) {
            unsigned sum=0,count=0;
            for(int dy=-1;dy<=1;dy++) for(int dx=-1;dx<=1;dx++) {
                int xx=x+dx, yy=y+dy;
                if(xx<0||yy<0||xx>=raw->w||yy>=raw->h) continue;
                if(color_at(xx,yy)==c) { sum+=raw->data[(size_t)yy*raw->w+xx]; count++; }
            }
            rgb->data[p+c]=count?(uint8_t)(sum/count):raw->data[(size_t)y*raw->w+x];
        }
    }
    return 1;
}
void isp_white_balance_gray_world(img_t *rgb,float *rg,float *gg,float *bg) {
    double sums[3]={0,0,0}; size_t n=(size_t)rgb->w*rgb->h;
    if (!n) return;
    for(size_t i=0;i<n;i++) for(int c=0;c<3;c++) sums[c]+=rgb->data[i*3+c];
    double means[3]={sums[0]/n,sums[1]/n,sums[2]/n};
    double target=(means[0]+means[1]+means[2])/3.0;
    float gains[3];
    for(int c=0;c<3;c++) gains[c]=(means[c]>0.0)?(float)(target/means[c]):1.0f;
    for(size_t i=0;i<n;i++) for(int c=0;c<3;c++) rgb->data[i*3+c]=clamp_u8(rgb->data[i*3+c]*gains[c]);
    if (rg) *rg=gains[0];
    if (gg) *gg=gains[1];
    if (bg) *bg=gains[2];
}
/* White Patch: normaliza cada canal pelo seu maior valor observado. */
void isp_white_balance_white_patch(img_t *rgb,float *rg,float *gg,float *bg) {
    size_t n=(size_t)rgb->w*rgb->h; uint8_t maxima[3]={0,0,0};
    if (!n) return;
    for(size_t i=0;i<n;i++) for(int c=0;c<3;c++)
        if(rgb->data[i*3+c]>maxima[c]) maxima[c]=rgb->data[i*3+c];
    float gains[3];
    for(int c=0;c<3;c++) gains[c]=maxima[c]?(255.0f/maxima[c]):1.0f;
    for(size_t i=0;i<n;i++) for(int c=0;c<3;c++) rgb->data[i*3+c]=clamp_u8(rgb->data[i*3+c]*gains[c]);
    if(rg) *rg=gains[0];
    if(gg) *gg=gains[1];
    if(bg) *bg=gains[2];
}
void isp_gamma(img_t *rgb,float gamma) {
    if(gamma<=0.0f) return;
    uint8_t lut[256];
    for(int i=0;i<256;i++) lut[i]=clamp_u8(255.0f*powf(i/255.0f,1.0f/gamma));
    size_t n=(size_t)rgb->w*rgb->h*3;
    for(size_t i=0;i<n;i++) rgb->data[i]=lut[rgb->data[i]];
}
static int cmp_u8(const void *a,const void *b) { return (int)*(const uint8_t*)a-(int)*(const uint8_t*)b; }
void isp_contrast_percentile(img_t *rgb,float low_pct,float high_pct) {
    size_t n=(size_t)rgb->w*rgb->h;
    if (!n || low_pct<0 || high_pct>100 || low_pct>=high_pct) return;
    uint8_t *tmp=(uint8_t*)malloc(n); if(!tmp) return;
    for(int c=0;c<3;c++) {
        for(size_t i=0;i<n;i++) tmp[i]=rgb->data[i*3+c];
        qsort(tmp,n,1,cmp_u8);
        size_t lo=(size_t)((low_pct/100.0f)*(n-1));
        size_t hi=(size_t)((high_pct/100.0f)*(n-1));
        int a=tmp[lo], b=tmp[hi]; if(b<=a) continue;
        for(size_t i=0;i<n;i++) rgb->data[i*3+c]=clamp_u8((float)(rgb->data[i*3+c]-a)*255.0f/(float)(b-a));
    }
    free(tmp);
}
/* Equalizacao independente por canal RGB: util para demonstracao; pode alterar matizes. */
void isp_histogram_equalize(img_t *rgb) {
    size_t n=(size_t)rgb->w*rgb->h;
    if(!n) return;
    for(int c=0;c<3;c++) {
        unsigned hist[256]={0}, cdf[256]={0};
        for(size_t i=0;i<n;i++) hist[rgb->data[i*3+c]]++;
        unsigned acc=0, cdf_min=0;
        for(int k=0;k<256;k++){ acc+=hist[k]; cdf[k]=acc; if(!cdf_min && acc) cdf_min=acc; }
        unsigned denom=(unsigned)n-cdf_min;
        if(!denom) continue;
        uint8_t lut[256];
        for(int k=0;k<256;k++) {
            float v=(cdf[k]<=cdf_min)?0.0f:255.0f*(float)(cdf[k]-cdf_min)/(float)denom;
            lut[k]=clamp_u8(v);
        }
        for(size_t i=0;i<n;i++) rgb->data[i*3+c]=lut[rgb->data[i*3+c]];
    }
}
static int copy_rgb(const img_t *in,img_t *out) {
    if(!in||!in->data||in->channels!=3) return 0;
    size_t n=(size_t)in->w*in->h*3;
    out->data=(uint8_t*)malloc(n); if(!out->data) return 0;
    memcpy(out->data,in->data,n); out->w=in->w; out->h=in->h; out->channels=3; return 1;
}
int isp_apply_algorithm(const img_t *input,img_t *output,const char *alg,isp_params_t *p) {
    if(!copy_rgb(input,output)) return 0;
    if(strcmp(alg,"original")==0) return 1;
    if(strcmp(alg,"gray")==0) isp_white_balance_gray_world(output,&p->red_gain,&p->green_gain,&p->blue_gain);
    else if(strcmp(alg,"white")==0) isp_white_balance_white_patch(output,&p->red_gain,&p->green_gain,&p->blue_gain);
    else if(strcmp(alg,"gamma")==0) isp_gamma(output,p->gamma);
    else if(strcmp(alg,"stretch")==0) isp_contrast_percentile(output,p->contrast_low_percentile,p->contrast_high_percentile);
    else if(strcmp(alg,"equalize")==0) isp_histogram_equalize(output);
    else if(strcmp(alg,"pipeline")==0) {
        isp_white_balance_gray_world(output,&p->red_gain,&p->green_gain,&p->blue_gain);
        isp_gamma(output,p->gamma);
        isp_contrast_percentile(output,p->contrast_low_percentile,p->contrast_high_percentile);
    } else { free(output->data); memset(output,0,sizeof(*output)); return 0; }
    return 1;
}
int isp_process_raw_rggb(const img_t *raw,img_t *rgb,isp_params_t *p) {
    img_t corrected={0};
    if(!raw||raw->channels!=1) return 0;
    isp_black_level(raw,&corrected,p->black_level);
    if(!corrected.data) return 0;
    int ok=isp_demosaic_rggb(&corrected,rgb);
    img_free(&corrected); if(!ok) return 0;
    isp_white_balance_gray_world(rgb,&p->red_gain,&p->green_gain,&p->blue_gain);
    isp_gamma(rgb,p->gamma);
    isp_contrast_percentile(rgb,p->contrast_low_percentile,p->contrast_high_percentile);
    return 1;
}
int isp_process_rgb(const img_t *input,img_t *output,isp_params_t *p) {
    return isp_apply_algorithm(input,output,"pipeline",p);
}
