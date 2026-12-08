# Câmera Digital Embarcada — contexto do projeto

Projeto da disciplina de **PDI (Processamento Digital de Imagens)**, feito por uma equipe de 5 pessoas
com pouco tempo. Objetivo: uma câmera num microcontrolador com um **ISP (Image Signal Processor)
implementado pela própria equipe** — a disciplina valoriza escrever o processamento, não usar pronto.

Responda e comente o código em **português**.

## Escopo mínimo (o que precisa funcionar)

- Um **botão** dispara a captura.
- O firmware aplica **balanço de branco + contraste + gama** (e demosaico, se trabalharmos em RAW).
- A imagem aparece na **tela** e é salva no **cartão SD** em slots de tamanho fixo (apagar e sobrescrever).

**Fora do escopo (decidido):** disparo por gesto, kernel/RTOS, modelos de ML/ROMFS.
**Extras só se sobrar tempo:** CCM, redução de ruído, nitidez, flash de LED.

## Hardware (já em mãos)

- Placa **WeAct MiniSTM32H7xx com STM32H743VIT6**: ~1 MB de RAM, 2 MB de flash interna, **sem SDRAM**.
  Equivale à OpenMV Cam H7 (não à H7 Plus).
- Câmera **OV7725** (0,3 MP, VGA máx., pixel de 6 µm, tem saída RAW Bayer, RGB565 e YUV).
- Tela LCD 0,96" do kit WeAct, slot microSD, botões BOOT/RESET/K1.
- **Ainda não chegaram** (simulados no PC, aba "Câmera" da interface): LCD TFT SPI 1,8"
  ST7735 128x160 e um encoder/potenciômetro com botão.
- Repositório do fabricante: https://github.com/WeActStudio/MiniSTM32H7xx (cópia em `terceiros/`)

## Firmware OpenMV na placa (Fase 2)

- Gravado: `terceiros/MiniSTM32H7xx/SDK/openmv/Firmwares/V4.8.1/openmv_0x08000000.bin` via STM32CubeProgrammer em modo
  **USB/DFU** no endereço `0x08000000` (BOOT segurado + RESET).
- O terminal mostra `OpenMV v4.8.1 ... WeActStudio-H7x`. O IDE identifica como "OpenMV Cam H7".
- **Nunca aceitar a atualização de firmware que o OpenMV IDE oferece** (v5.x): ela grava o firmware
  oficial, de outra pinagem, e a câmera para de funcionar. Para recuperar, regravar o .bin da WeAct.
- `romfs0.img` **não** foi gravado e não é necessário (só tem modelos de ML).
- Firmware 4.8.1 da WeAct: **não suporta flash SPI/QSPI externas**; scripts e arquivos ficam no
  **cartão microSD**; o código da LCD mudou (usar `terceiros/MiniSTM32H7xx/SDK/openmv/Example/lcd_0.96.py`).
- API do firmware 4.8.1 usa o módulo `csi` (`csi.CSI()`, `pixformat`, `framesize`, `snapshot`).
  Os exemplos do IDE 5.x às vezes usam assinaturas mais novas: na 4.8.1, funções de desenho pedem
  valores separados, ex. `img.draw_circle(c.x(), c.y(), c.r(), color=(255, 0, 0))` em vez de `draw_circle(c, ...)`.

## Fases do cronograma

1. **Antes da placa** (feito em parte): ISP simulado em Python; funções em C testadas no PC;
   sistema de arquivos testado com um arquivo `.img` no PC.
2. **Validação no OpenMV IDE** (em andamento): firmware gravado e câmera funcionando. Próximo passo:
   rodar `openmv/captura_raw.py`, confirmar o modo RAW Bayer, descobrir o padrão Bayer e calibrar.
3. **Firmware em C** (STM32CubeIDE): DCMI + DMA, SCCB, SDMMC, SPI da tela, ISP portado, sistema
   de arquivos, superloop. Substitui o firmware OpenMV inteiro.
4. **Entrega**: figuras antes/depois, tempos por etapa, uso de RAM, relatório, demo com botão
   que alterna imagem crua/processada.

## Estrutura do repositório

```
README.md               Visão geral para a equipe: o que é cada pasta e como rodar.
openmv/                 Scripts para a placa com firmware OpenMV (Fase 2, OpenMV IDE).
  captura_raw.py        Por cena salva no SD: cena_XX_ref.bmp (RGB565, ISP do sensor),
                        cena_XX.raw (Bayer 8 bits, AWB desligado, sem cabeçalho), cena_XX.txt.
  preview_lcd.py        Preview da câmera na LCD 0,96" (init do exemplo lcd_0.96.py da WeAct).
pc/                     Ferramentas e referência no PC (Python).
  isp.py                ISP de REFERÊNCIA em NumPy: black_level -> demosaico_bilinear ->
                        wb_gray_world / wb_white_patch -> contraste_esticamento ou
                        equalizacao_histograma -> aplica_gama (LUT).
  processa_raw.py       CLI: processa .raw -> resultados/cena_XX_isp.png e _painel.png;
                        --testar-padroes (4 padrões Bayer), --contraste equalizacao.
  prancha.py            Prancha de imagens + histogramas RGB (PPM/PGM/PNG/BMP).
  extrai_slots.py       Lê o cartão (ou um .img) no formato de firmware/fs e salva as fotos em PNG.
firmware/               Código C.
  isp/                  ISP OFICIAL da placa (isp.h/isp.c), port de pc/isp.py. Sem malloc,
                        intermediário uint16 ponto fixo (65535 = 1,0).
  isp/teste/            compara.py compila isp_cli.c e compara C x Python etapa por etapa
                        (RAW sintético ou --raw cena_XX.raw). Ver firmware/isp/README.md.
  usb/usb_link.*        Link USB CDC: printf pela porta COM, comandos BOOT/PING/FOTO/FOTOISP/
                        LISTA/SLOT n, botões simulados K1/ESQ/DIR/OK (fila), "TELA" (pedido do
                        PC para espelhar a tela, vale 3 s), envio de imagem ("@@IMG" + cabeçalho
                        + CRC32) e do framebuffer ("@@TLA", mesmo cabeçalho).
  gui/                  Framebuffer 160x128 RGB565 (a LCD 1,8" deitada): retângulos, fonte 5x7,
                        imagem reduzida 2x2. Portável, sem malloc.
  fs/                   Sistema de arquivos de slots do SD (ver seção abaixo). Disco injetado
                        (fs_disco_t). fs/teste/testa_fs.py: teste em C com um .img + leitura
                        pelo pc/extrai_slots.py.
  prototipo_isp_modular/  Protótipo antigo de um colega (com malloc, algoritmos diferentes).
                        Só para estudo; NÃO é o ISP da placa.
ferramentas/
  placa.py              CLI: compila (CubeIDE headless), grava (DFU), monitor serial, foto.
                        "monitor --tela" manda "TELA" a cada 1 s e imprime cada quadro numa
                        linha "@@TELA w h <base64(zlib(RGB565))>" para a interface.
  interface.py          Interface gráfica (PyQt6, tema escuro): abas "ISP no PC", "Placa" e
                        "Câmera (tela simulada)": visor 160x128, botão K1, knob (encoder
                        simulado: girar = ESQ/DIR, apertar = OK), teclado (Espaço, setas, Enter).
stm32cubeide/           Workspace do STM32CubeIDE (projetos da Fase 3).
  testes_h743_certo/    Projeto do firmware (STM32H743VITx, 400 MHz, USB CDC, LED PE3, K1 PC13).
                        Código da equipe em Core/Src/app.c (app_inicia/app_laco); main.c só
                        chama isso nos blocos USER CODE. firmware/isp, usb, gui e fs entram
                        como pastas vinculadas (isp/teste e fs/teste excluídas do build).
                        app.c: interface (preview com modos do ISP, foto -> SD, menu, galeria,
                        info) desenhada no framebuffer, que vai para a LCD física (0,96": recorte
                        central 160x80) e, se o PC pediu "TELA", pelo USB (até ~10 quadros/s).
                        Core/Src/camera.c (OV7725 via SCCB/I2C1, RAW Bayer QVGA, AWB do sensor
                        desligado, captura DCMI+DMA snapshot com cuidado de cache) e
                        Core/Src/tela.c (ST7735 no SPI4, paisagem 160x80, MADCTL 0xA8,
                        deslocamento 1/26, luz de fundo PE10 ativa em 0; TELA_MODELO=TELA_180
                        prepara a 1,8" 160x128, ainda não testada).
                        SD: SDMMC1 está no .ioc com "Do not generate function call"
                        (MX_SDMMC1_SD_Init cai no Error_Handler sem cartão); Core/Src/cartao.c
                        inicia o cartão (20 MHz, 4 bits, polling com controle de fluxo por
                        hardware: o IDMA do SDMMC1 não alcança a SRAM D2) e é o disco do fs.
                        Drivers HAL do SD copiados do pacote Cube FW_H7 V1.11.2.
                        Linker (.ld, editado à mão): .noinit na DTCM, .ram_d2 (NOLOAD) na
                        SRAM D2 para buffers da câmera. Pilha 8 KB / heap 2 KB: o CubeIDE
                        reescreve esses dois valores no .ld a partir do .ioc
                        (ProjectManager.StackSize/HeapSize), por isso estão nos dois. RAM hoje: raw 75 KB +
                        saída 150 KB + framebuffer 40 KB na SRAM D2 (~23 KB livres); trabalho
                        RGB16 450 KB na AXI SRAM (~38 KB livres).
terceiros/MiniSTM32H7xx/  Repositório da WeAct (não editar): exemplos HAL, firmware OpenMV,
                        esquemáticos.
```

Dependências do PC: `numpy`, `opencv-python`, `matplotlib`, `pyserial`, `PyQt6` (interface); `gcc` (MSYS2) para os
testes em C. No terminal, use `py` (o `python` pode abrir o Python do MSYS2, sem esses pacotes).
O padrão Bayer do nosso OV7725 **ainda não foi confirmado** (o script usa BGGR por padrão).

## Decisões de arquitetura do firmware em C (Fase 3)

- **Sem kernel**: superloop com máquina de estados
  `PREVIEW -> CAPTURA -> ISP -> MOSTRA -> SALVA -> PREVIEW`. Interrupções (fim de frame do DCMI/DMA)
  só levantam flags; processamento pesado sempre no laço principal.
- **Resolução QVGA (320x240)**: RAW 8 bits = 76.800 B; RGB565 = 153.600 B. VGA RGB565 (600 KB)
  não cabe com entrada e saída juntas. Se faltar RAM, processar por faixas de linhas.
- Código do ISP em C portável PC/MCU: **sem malloc**, buffers estáticos, sem `double`
  (ponto fixo ou `float` — o H7 tem FPU), interface comum:
  `typedef struct { uint16_t w, h; uint8_t fmt; uint8_t *data; } img_t;`
  `void isp_etapa(const img_t *in, img_t *out);`
- Cada função em C deve dar o mesmo resultado que a de `pc/isp.py` (diferença máx. 0–1 nível;
  medir também PSNR).
- **Tempos medidos na placa** (ISP completo, QVGA, RAW sintético, 400 MHz, 2026-12-06):
  -O0 sem cache 1164 ms; -O2 sem cache 378 ms; **-O2 + DCache 119 ms** (demosaico 57,
  contraste 38, WB 19, gama 5, preto 1). Por isso o Debug do projeto compila com -O2 e o
  app_inicia liga o DCache (com DMA da câmera: invalidar o buffer a cada quadro).
- Gama via LUT de 256 entradas, **gama 1,6** (`GAMA_PADRAO` em pc/isp.py = `ISP_GAMA_PADRAO`
  em isp.h; mude nos dois juntos). Era 2,2, mas com o esticamento p1/p99 as fotos saíam claras
  e "leitosas" (tons médios lineares 0,3–0,45 viravam 0,65–0,75). Baixar a exposição do sensor
  não resolve: o esticamento desfaz a exposição. Decidido em 2026-12-07 com os RAW cena_13–17.
- Contraste por esticamento com percentis 1%/99%, mesmos limites
  nos 3 canais (para não desfazer o WB). Alternativa: equalização de histograma pela
  luminância, com a mesma curva nos 3 canais (veio do protótipo modular, decisão da equipe).

## Pinagem da placa (conferida no repositório WeAct)

Fontes (em `terceiros/MiniSTM32H7xx/`): `SDK/HAL/STM32H743/08-DCMI2LCD/08-DCMI2LCD.ioc`, `04-SD_Test/04-SD_Test.ioc` e
`SDK/openmv/Ports/omv/boards/WeActStudioSTM32H7xx/omv_boardconfig.h`. As duas fontes concordam.

- HSE 25 MHz, LSE presente. LED azul **PE3** (ativo em 1). Botão K1 **PC13** (pull-down, 1 = apertado).
- Câmera DCMI: D0 PC6, D1 PC7, D2 PE0, D3 PE1, D4 PE4, D5 PD3, D6 PE5, D7 PE6,
  HSYNC PA4, VSYNC PB7, PIXCLK PA6 (borda de subida). DMA1_Stream0.
- XCLK da câmera 12 MHz em **PA8**: MCO1 (HSI48/4) no exemplo HAL ou TIM1_CH1 no OpenMV.
- SCCB = **I2C1**: SCL PB8, SDA PB9. Reset/PWDN da câmera não ligados ao MCU.
- LCD ST7735 80x160: **SPI4** só TX, SCK PE12, MOSI PE14, CS PE11, DC PE13, backlight PE10
  (TIM1_CH2N). Sem pino de reset: usar SWRESET. Offset da janela 26/1.
- SD: **SDMMC1** 4 bits, D0–D3 PC8–PC11, CK PC12, CMD PD2. Card detect PD4 (pull-up).
- USB FS: PA11/PA12. SWD: PA13/PA14. Flash SPI1: PB3/PB4/PD7, NSS PD6.

## Sistema de arquivos próprio (slots fixos, sem FAT)

**Implementado** em `firmware/fs` (formato exato em `fs.h`):

- Blocos de 512 B direto no SD. Bloco 0 = superbloco ("PDICAMFS", versão, resolução, formato,
  blocos por slot, nº de slots, onde começam tabela e slots, CRC). Blocos 1–2 = tabela: um
  uint32 por slot = nº de sequência (0 = livre), até 256 slots. Depois os slots: 1 bloco de
  cabeçalho ("SLOT", sequência, w/h/formato, modo do ISP, CRC dos pixels, tempo, ganhos de WB,
  preto, limites do contraste, CRC do cabeçalho) + pixels.
- QVGA RGB565 = 300 blocos de pixels + 1 de cabeçalho = 301 por slot. O "próximo slot" não fica
  no superbloco: sai da tabela (maior sequência + 1), assim cada foto não regrava o bloco 0.
- API: `fs_formata`, `fs_monta`, `fs_salva`, `fs_carrega(n)`, `fs_apaga(n)`, `fs_seq/fs_ocupados`,
  `fs_vizinho` (navegação cronológica).
- Buffer circular: sem slot livre, sobrescreve o de menor sequência. `fs_apaga` só marca como livre.
- **Ordem de escrita segura**: (se vai sobrescrever: marca livre) -> pixels -> cabeçalho com CRC
  -> só então marca ocupado na tabela.
- **Formatar apaga o cartão inteiro** (inclusive a FAT): use um cartão só para a câmera. A câmera
  nunca formata sozinha; só pelo menu (com confirmação).

## Tela simulada no PC (enquanto a LCD 1,8" e o encoder não chegam)

- A placa desenha tudo num framebuffer 160x128 (`firmware/gui`). Com a interface aberta na aba
  "Câmera", o PC manda "TELA" a cada segundo e a placa devolve o framebuffer ("@@TLA") quando ele
  muda (no máx. a cada 100 ms) e 1 vez/s parado. Preview cai de ~12 para ~8–9 quadros/s com o
  espelho ligado (cada quadro são 40 KB pelo USB).
- Botões do PC chegam como linhas K1/ESQ/DIR/OK numa fila; em `app.c`, `le_evento()` junta isso
  com o K1 físico. O encoder/potenciômetro de verdade entra ali, gerando os mesmos eventos.
- Se o PC parar de ler por > 2 s, a placa corta o quadro; o `Leitor` do placa.py detecta pelo
  CRC e se ressincroniza.

## Gravação e depuração

- DFU pelo USB (STM32CubeProgrammer, conexão "USB", não "ST-LINK") para gravar .bin.
- **Decidido: sem ST-Link.** Na Fase 3 a gravação é só pelo USB-C (DFU do bootloader de ROM):
  CubeIDE gera o .bin e o `STM32_Programmer_CLI -c port=USB1 -w <arquivo>.bin 0x08000000 -v -s`
  grava. Sem breakpoints: depuração por printf via USB CDC (porta COM virtual), LED e tela.
- Gravar o firmware em C apaga o OpenMV; para voltar, regravar o .bin da WeAct.

## Como trabalhar neste repositório

- Mantenha `pc/isp.py` como a referência: ao mudar uma etapa, atualize a versão em C e o teste
  de comparação juntos.
- Não proponha gesto, RTOS, ML ou bibliotecas prontas de ISP: estão fora do escopo.
- Para testar o código do PC sem a placa, gere um RAW sintético (imagem conhecida -> linearizar ->
  aplicar dominante de cor -> mosaico BGGR -> somar nível de preto e ruído).
