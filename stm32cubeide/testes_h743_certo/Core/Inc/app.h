/* app.h — aplicação da equipe, chamada pelo main.c gerado pelo CubeIDE.
 * Fica fora do main.c para não depender dos blocos USER CODE. */
#ifndef APP_H
#define APP_H

void app_inicia(void); /* uma vez, depois dos MX_..._Init() */
void app_laco(void);   /* a cada volta do while(1) */

#endif /* APP_H */
