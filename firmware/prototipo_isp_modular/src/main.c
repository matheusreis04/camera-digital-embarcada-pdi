#include "image.h"
#include "isp.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void usage(const char *exe) {
    printf("Uso: %s entrada.pgm|entrada.ppm saida.ppm [algoritmo] [black_level]\n",exe);
    printf("Algoritmos: original, gray, white, gamma, stretch, equalize, pipeline\n");
}
int main(int argc,char **argv) {
    if(argc<3 || argc>5) { usage(argv[0]); return 1; }
    const char *algorithm=(argc>=4)?argv[3]:"pipeline";
    img_t input={0}, rgb={0}, output={0};
    isp_params_t params; isp_default_params(&params);
    if(argc==5) {
        int level=atoi(argv[4]);
        if(level<0 || level>255) { fprintf(stderr,"black_level deve estar entre 0 e 255.\n"); return 1; }
        params.black_level=(uint8_t)level;
    }
    if(!img_load_pnm(argv[1],&input)) {
        fprintf(stderr,"Erro: nao foi possivel ler PGM/PPM 8-bit (P5/P6).\n"); return 1;
    }
    if(input.channels==1) {
        img_t corrected={0};
        isp_black_level(&input,&corrected,params.black_level);
        if(!corrected.data || !isp_demosaic_rggb(&corrected,&rgb)) {
            fprintf(stderr,"Erro no black level/demosaico.\n");
            img_free(&input); img_free(&corrected); return 1;
        }
        img_free(&corrected);
    } else {
        rgb.data=(uint8_t*)malloc((size_t)input.w*input.h*3);
        if(!rgb.data) { img_free(&input); return 1; }
        memcpy(rgb.data,input.data,(size_t)input.w*input.h*3);
        rgb.w=input.w; rgb.h=input.h; rgb.channels=3;
    }
    if(!isp_apply_algorithm(&rgb,&output,algorithm,&params)) {
        fprintf(stderr,"Algoritmo desconhecido: %s\n",algorithm); usage(argv[0]);
        img_free(&input); img_free(&rgb); return 1;
    }
    if(!img_save_ppm(argv[2],&output)) {
        fprintf(stderr,"Erro ao salvar imagem.\n");
        img_free(&input); img_free(&rgb); img_free(&output); return 1;
    }
    printf("OK: %ux%u | algoritmo=%s | entrada=%s | saida=%s\n",
           input.w,input.h,algorithm,input.channels==1?"RAW Bayer RGGB":"RGB",argv[2]);
    printf("Ganhos WB: R=%.3f G=%.3f B=%.3f | gamma=%.2f | contraste=%.1f-%.1f%%\n",
           params.red_gain,params.green_gain,params.blue_gain,params.gamma,
           params.contrast_low_percentile,params.contrast_high_percentile);
    img_free(&input); img_free(&rgb); img_free(&output);
    return 0;
}
