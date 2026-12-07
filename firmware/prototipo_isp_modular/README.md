# ISP modularizado em C — documentação do projeto

> **Protótipo guardado para estudo — não é o ISP da placa.** Decisão da equipe: o ISP que vai
> para a STM32H7 é o de `firmware/isp/` (sem malloc, validado contra `pc/isp.py` por
> `firmware/isp/teste/compara.py`). Deste protótipo foram aproveitados a equalização de
> histograma (hoje em `pc/isp.py` e `firmware/isp/`, feita pela luminância para não
> desfazer o balanço de branco) e a prancha de histogramas (hoje `pc/prancha.py`).
> Diferenças em relação ao ISP oficial: ordem gama→contraste, contraste por canal,
> gray world pela média dos 3 canais, white patch pelo máximo, demosaico só RGGB.

Este projeto implementa um protótipo de **Image Signal Processor (ISP)** em C para testar etapas básicas de processamento de imagens antes da integração com a câmera e a placa **WeAct STM32H7**.

O processamento de imagem é feito em **C**. O script Python em `visualize/visualize.py` é uma ferramenta auxiliar: converte os arquivos PPM em PNG e monta uma prancha com as imagens e seus histogramas RGB. Ele **não executa os algoritmos ISP**.

> **Estado atual:** versão de prototipagem e validação no computador. Ainda não está pronta para ser gravada na STM32H7. A principal adaptação pendente é substituir as alocações dinâmicas (`malloc`/`free`) por buffers estáticos ou buffers fornecidos pela aplicação, além de integrar o sensor, o display e o armazenamento da placa.

---

## 1. O que o programa faz

O executável recebe uma imagem, prepara uma imagem RGB e aplica um algoritmo selecionado. O resultado é salvo em formato PPM (`.ppm`).

Algoritmos disponíveis:

| Nome passado no terminal | Função |
|---|---|
| `original` | Copia a imagem RGB sem aplicar correções |
| `gray` | Balanço de branco pelo método Gray World |
| `white` | Balanço de branco pelo método White Patch |
| `gamma` | Correção de gama usando uma LUT |
| `stretch` | Expansão de contraste usando percentis |
| `equalize` | Equalização independente dos histogramas R, G e B |
| `pipeline` | Gray World, depois Gamma e depois Contrast Stretching |

Quando o algoritmo não é informado, o programa usa `pipeline`.

### Observação sobre equalização RGB

A equalização implementada é aplicada separadamente aos três canais. Isso é útil para estudo e comparação, mas pode alterar as cores e os matizes da imagem. Para um ISP final, pode ser preferível equalizar apenas a luminância (por exemplo, em YCbCr ou outro espaço apropriado).

---

## 2. Estrutura de pastas

```text
prototipo_isp_modular/
│
├── src/
│   ├── main.c          # Programa principal: argumentos, leitura, seleção e gravação
│   ├── image.h         # Estrutura da imagem e declarações de entrada/saída
│   ├── image.c         # Leitura PGM/PPM, gravação PPM e liberação de memória
│   ├── isp.h           # Estruturas de parâmetros e protótipos das funções ISP
│   └── isp.c           # Implementação dos algoritmos de processamento
│
├── tests/
│   ├── sintetica_rgb.ppm       # Imagem sintética RGB para testes
│   ├── sintetica_bayer.pgm     # Imagem sintética RAW Bayer RGGB
│   ├── gerar_teste.py          # Geração das imagens sintéticas
│   └── ...                     # Resultados PPM/PNG gerados durante os testes
│
├── visualize/
│   └── visualize.py    # Cria PNGs e a prancha comparativa com histogramas
│
├── Makefile            # Compilação alternativa em ambientes com make
├── README.md           # Este documento
└── RESULTADO_TESTES.txt
```

Os arquivos dentro de `tests/` que começam com `resultado_`, `raw_` ou `comparacao_` são saídas geradas pelos testes. Podem ser recriados executando os comandos deste documento.

---

## 3. Requisitos para executar no Windows

- VS Code (ou outro editor).
- MSYS2 com o compilador GCC instalado.
- Python e Pillow **somente para gerar a visualização PNG**. O executável C funciona sem Python.

### 3.1 Instalar GCC pelo MSYS2

Se o GCC ainda não estiver instalado, abra o terminal **MSYS2 UCRT64** e execute:

```bash
pacman -S --needed mingw-w64-ucrt-x86_64-gcc
```

No PowerShell, o compilador instalado nesse ambiente pode ser chamado diretamente por:

```powershell
& "C:\msys64\ucrt64\bin\gcc.exe" --version
```

Este README usa esse caminho para os comandos de compilação. Se o MSYS2 estiver instalado em outro local, ajuste o caminho.

### 3.2 Python e Pillow (apenas para visualizar)

O projeto não precisa de Python para processar imagens em C. Para criar os PNGs e a prancha comparativa, é necessário Python com Pillow.

Se o Python do MSYS2 UCRT64 estiver instalado:

```powershell
& "C:\msys64\ucrt64\bin\python.exe" --version
& "C:\msys64\ucrt64\bin\python.exe" -m pip install pillow
```

Se o comando indicar que o Python não existe, abra **MSYS2 UCRT64** e instale Python e Pillow:

```bash
pacman -S --needed mingw-w64-ucrt-x86_64-python mingw-w64-ucrt-x86_64-python-pillow
```

Depois, no PowerShell, verifique novamente:

```powershell
& "C:\msys64\ucrt64\bin\python.exe" --version
```

---

## 4. Como compilar o programa C

Abra no VS Code a pasta principal `prototipo_isp_modular` — a pasta que contém `src`, `tests` e `visualize`.

Abra o terminal integrado (`Terminal > New Terminal`) e confirme que o caminho atual termina em `prototipo_isp_modular`.

Compile com:

```powershell
& "C:\msys64\ucrt64\bin\gcc.exe" -std=c11 -O2 -Wall -Wextra -pedantic -o isp.exe src/main.c src/image.c src/isp.c -lm
```

O comando gera `isp.exe` na pasta principal.

- `-std=c11`: usa o padrão C11.
- `-O2`: habilita otimizações.
- `-Wall -Wextra -pedantic`: habilita avisos do compilador.
- `-o isp.exe`: define o nome do executável.
- `-lm`: vincula a biblioteca matemática usada por funções como `powf`.

Se o terminal voltar ao prompt sem mensagens de erro, a compilação foi concluída. Para confirmar:

```powershell
dir isp.exe
```

---

## 5. Como executar cada algoritmo

A sintaxe do programa é:

```text
isp.exe entrada.pgm|entrada.ppm saida.ppm [algoritmo] [black_level]
```

- `entrada`: arquivo de entrada PPM RGB (`P6`) ou PGM RAW/monocromático (`P5`).
- `saida`: caminho do arquivo PPM RGB que será criado.
- `algoritmo`: nome de um algoritmo da tabela da seção 1. Se omitido, usa `pipeline`.
- `black_level`: valor opcional entre 0 e 255, usado na correção do nível de preto de uma entrada RAW Bayer. Se omitido, é zero.

### 5.1 Testes com a imagem RGB sintética

Execute os comandos na pasta principal do projeto:

**Imagem original, sem correção:**

```powershell
.\isp.exe tests\sintetica_rgb.ppm tests\resultado_original.ppm original
```

**Gray World:**

```powershell
.\isp.exe tests\sintetica_rgb.ppm tests\resultado_gray.ppm gray
```

**White Patch:**

```powershell
.\isp.exe tests\sintetica_rgb.ppm tests\resultado_white.ppm white
```

**Gamma Correction:**

```powershell
.\isp.exe tests\sintetica_rgb.ppm tests\resultado_gamma.ppm gamma
```

**Contrast Stretching:**

```powershell
.\isp.exe tests\sintetica_rgb.ppm tests\resultado_stretch.ppm stretch
```

**Equalização de histograma:**

```powershell
.\isp.exe tests\sintetica_rgb.ppm tests\resultado_equalize.ppm equalize
```

**Pipeline completo (Gray World + Gamma + Contrast Stretching):**

```powershell
.\isp.exe tests\sintetica_rgb.ppm tests\resultado_pipeline.ppm pipeline
```

O terminal deve imprimir uma mensagem `OK` com a resolução, o algoritmo selecionado e o caminho de saída.

### 5.2 Teste com entrada RAW Bayer RGGB

O arquivo `tests\sintetica_bayer.pgm` é uma imagem monocromática com amostras do padrão Bayer RGGB. Para uma entrada de um canal, o `main.c` executa antes do algoritmo selecionado:

1. Correção do nível de preto (`black level`).
2. Demosaico bilinear RGGB para formar uma imagem RGB.

Exemplo usando nível de preto 16 e Gray World:

```powershell
.\isp.exe tests\sintetica_bayer.pgm tests\raw_gray.ppm gray 16
```

O argumento `16` é apenas um valor de demonstração para a imagem de teste. Para um sensor real, o nível de preto deve ser determinado a partir da especificação e/ou calibração do sensor.

**Limitação importante:** o código assume que toda entrada PGM de um canal é RAW Bayer no padrão RGGB. Uma imagem em tons de cinza comum também seria interpretada como Bayer se for passada ao programa.

---

## 6. Como gerar a comparação visual com histogramas

O script `visualize/visualize.py` procura os arquivos de resultado com os nomes usados na seção 5. Ele:

1. Abre a imagem original e os resultados PPM que existirem.
2. Salva uma cópia PNG de cada imagem encontrada.
3. Calcula a contagem de pixels de cada intensidade (0 a 255) nos canais vermelho, verde e azul.
4. Desenha os histogramas RGB.
5. Monta uma prancha chamada `tests/comparacao_isp.png`.

Execute primeiro os algoritmos que deseja comparar (seção 5). Depois rode:

```powershell
& "C:\msys64\ucrt64\bin\python.exe" .\visualize\visualize.py
```

A saída será:

```text
tests\comparacao_isp.png
```

No Explorer do VS Code, abra a pasta `tests` e dê dois cliques em `comparacao_isp.png`. O script também gera PNGs individuais, por exemplo `resultado_gray.png`.

Se algum algoritmo ainda não tiver sido executado, o script informa que o respectivo arquivo está faltando. Isso não significa falha no algoritmo: significa que o comando de processamento correspondente ainda não foi executado ou não gerou o arquivo esperado.

---

## 7. O que cada arquivo e função faz

### `src/image.h` e `src/image.c` — entrada e saída de imagens

**Estrutura `img_t`** (`image.h`)

Representa uma imagem:
- `w`: largura em pixels (`uint16_t`).
- `h`: altura em pixels (`uint16_t`).
- `channels`: quantidade de canais; `1` para PGM/RAW e `3` para RGB.
- `data`: ponteiro para os bytes dos pixels.

**`img_load_pnm(path, img)`**

Abre um arquivo PNM binário de 8 bits:
- P5: imagem de um canal (PGM).
- P6: imagem RGB de três canais (PPM).

A função verifica dimensões e exige valor máximo de pixel igual a 255. Aloca memória para os pixels e lê os dados.

**`img_save_ppm(path, img)`**

Salva uma imagem de três canais no formato PPM P6 de 8 bits. É usada para gravar as saídas do processamento.

**`img_free(img)`**

Libera `img->data` com `free` e zera os campos da estrutura. No firmware, essa estratégia deverá ser substituída por gerenciamento de buffers apropriado.

### `src/isp.h` e `src/isp.c` — processamento ISP

**Estrutura `isp_params_t`**

Agrupa parâmetros do processamento:
- `red_gain`, `green_gain`, `blue_gain`: ganhos de balanço de branco.
- `gamma`: expoente/parâmetro da correção de gama.
- `contrast_low_percentile`, `contrast_high_percentile`: percentis inferior e superior usados no estiramento de contraste.
- `black_level`: nível de preto subtraído das amostras RAW.

**`isp_default_params(p)`**

Inicializa os parâmetros padrão:
- ganhos RGB em 1,0;
- gamma em 2,2;
- percentis de contraste em 1% e 99%;
- black level em zero.

**`clamp_u8(v)` — função interna**

Limita um valor ao intervalo de 0 a 255 e converte para `uint8_t`, arredondando o valor. Evita que operações de ganho ou transformação produzam valores fora da faixa de 8 bits.

**`isp_black_level(raw, out, black_level)`**

Subtrai o nível de preto de cada amostra RAW. Valores menores ou iguais ao nível de preto viram zero. A saída permanece com um canal.

**`color_at(x, y)` — função interna**

Identifica a cor correspondente à posição `(x,y)` no padrão Bayer RGGB:
- linhas/colunas pares: vermelho na posição superior esquerda;
- posições verdes nas outras duas posições verdes do mosaico;
- azul na posição inferior direita.

**`isp_demosaic_rggb(raw, rgb)`**

Converte uma imagem RAW Bayer de um canal em RGB de três canais. Usa interpolação bilinear simplificada: para cada pixel, procura amostras vizinhas da cor necessária em uma vizinhança de 3×3 e calcula a média. É uma implementação didática; não inclui tratamento avançado de bordas ou algoritmos de demosaico mais sofisticados.

**`isp_white_balance_gray_world(rgb, r_gain, g_gain, b_gain)`**

Calcula a média de cada canal RGB. Em seguida, calcula uma média-alvo entre os três canais e ajusta cada canal com um ganho para aproximar as médias. Modifica a imagem recebida e, quando os ponteiros de saída são fornecidos, devolve os ganhos calculados.

**`isp_white_balance_white_patch(rgb, r_gain, g_gain, b_gain)`**

Encontra o maior valor de cada canal e calcula um ganho para levar esse máximo a 255. Aplica os ganhos à imagem e pode devolver os ganhos calculados. O método supõe que exista na cena uma região clara que possa servir de referência.

**`isp_gamma(rgb, gamma)`**

Cria uma tabela de consulta (LUT) com 256 entradas usando a transformação de potência e aplica a tabela aos pixels RGB. Com o valor padrão `gamma = 2.2`, a transformação implementada é `saída = 255 × (entrada/255)^(1/gamma)`. A LUT evita calcular a potência para cada pixel durante a aplicação.

**`cmp_u8(a, b)` — função interna**

Compara dois valores de 8 bits. É usada por `qsort` para ordenar as intensidades na etapa de percentis.

**`isp_contrast_percentile(rgb, low_pct, high_pct)`**

Processa cada canal separadamente. Ordena as intensidades do canal, encontra os valores correspondentes aos percentis inferior e superior e mapeia esse intervalo para 0–255. Valores abaixo/acima do intervalo são limitados pelo `clamp_u8`. A implementação atual aloca um vetor temporário e usa `qsort`, o que é prático para testes no PC, mas deve ser revisto para a placa.

**`isp_histogram_equalize(rgb)`**

Calcula um histograma de 256 níveis para cada canal, acumula a distribuição (CDF), cria uma LUT de equalização e aplica-a ao canal. Como R, G e B são equalizados independentemente, as cores podem mudar.

**`copy_rgb(in, out)` — função interna**

Valida que a entrada tenha três canais, aloca memória para a saída e copia os pixels. É usada para que cada algoritmo seja aplicado sobre uma cópia, preservando a imagem original carregada.

**`isp_apply_algorithm(input, output, algorithm, params)`**

Seleciona e executa o algoritmo indicado pelo texto:
- `original`: apenas copia;
- `gray`: Gray World;
- `white`: White Patch;
- `gamma`: correção de gama;
- `stretch`: estiramento de contraste;
- `equalize`: equalização;
- `pipeline`: Gray World, Gamma e Contrast Stretching, nessa ordem.

Retorna `1` em caso de sucesso e `0` se a entrada for inválida, a cópia falhar ou o nome do algoritmo não for reconhecido.

**`isp_process_raw_rggb(raw, rgb, params)`**

Função de conveniência para o caminho RAW: aplica black level, demosaico RGGB e, depois, Gray World, Gamma e Contrast Stretching. Aloca buffers internamente na versão atual.

**`isp_process_rgb(input, output, params)`**

Função de conveniência para RGB: executa o pipeline padrão por meio de `isp_apply_algorithm`.

### `src/main.c` — programa executável

O `main`:
1. Lê os argumentos da linha de comando.
2. Inicializa os parâmetros com `isp_default_params`.
3. Carrega PGM ou PPM com `img_load_pnm`.
4. Se a entrada for de um canal, aplica black level e demosaico RGGB.
5. Se a entrada já for RGB, cria uma cópia RGB.
6. Chama `isp_apply_algorithm` com o algoritmo escolhido.
7. Salva a saída PPM com `img_save_ppm`.
8. Imprime informações e libera a memória.

O `main.c` contém a interface de teste para PC. Na placa, essa função deverá ser substituída ou adaptada para receber os quadros entregues pelo driver/DMA do sensor e encaminhar o resultado para o destino apropriado.

### `visualize/visualize.py` — visualização auxiliar

- `draw_histogram(...)`: calcula e desenha os histogramas R, G e B de uma imagem.
- Laço principal: abre as imagens PPM disponíveis, salva PNGs e posiciona cada resultado na prancha.
- `comparacao_isp.png`: imagem-resumo gerada para inspeção visual.

Este arquivo não faz parte do firmware e não deve ser portado para a STM32H7.

---

## 8. O que ainda falta para integrar na WeAct STM32H7

O código atual é um protótipo para computador. Para transformá-lo em firmware, ainda será necessário:

### 8.1 Substituir alocação dinâmica por buffers

Atualmente existem chamadas a `malloc`, `free` e `qsort`, principalmente em:
- `img_load_pnm` e `img_free` (`image.c`);
- `isp_black_level` e `isp_demosaic_rggb` (`isp.c`);
- `isp_contrast_percentile` (vetor temporário);
- `copy_rgb` e limpeza de erro em `isp_apply_algorithm`.

Em microcontroladores, é preferível reservar memória de forma explícita e previsível. A próxima versão deve receber buffers fornecidos pela aplicação, por exemplo:

```c
typedef struct {
    uint16_t w;
    uint16_t h;
    uint8_t channels;
    uint8_t *data;
} img_t;

/* Exemplo conceitual: os buffers são reservados pela aplicação. */
static uint8_t raw_buffer[RAW_WIDTH * RAW_HEIGHT];
static uint8_t rgb_buffer[RGB_WIDTH * RGB_HEIGHT * 3];
static uint8_t output_buffer[RGB_WIDTH * RGB_HEIGHT * 3];
```

Os tamanhos acima são ilustrativos: devem ser definidos depois de conhecer a resolução real do sensor, a profundidade de bits e a memória disponível. Não se deve copiar esses tamanhos para o firmware sem fazer o cálculo de RAM.

### 8.2 Adaptar as interfaces das funções

Uma evolução recomendada é fazer as funções receberem explicitamente os buffers de entrada e saída já reservados, em vez de alocarem memória internamente. Por exemplo, a função de demosaico deve escrever em um buffer RGB fornecido pelo chamador.

### 8.3 Rever algoritmos e custo de processamento

- `qsort` no Contrast Stretching não é ideal para execução embarcada. Pode ser substituído por um método baseado em histograma de 256 posições para dados de 8 bits.
- Calcular Gray World ou White Patch sobre um quadro inteiro exige percorrer todos os pixels; medir o tempo de execução.
- A LUT de gamma pode ser pré-calculada e mantida em memória.
- Verificar se o sensor fornece RAW de 8, 10, 12 ou mais bits. O código atual trabalha com amostras de 8 bits e PGM/PPM de máximo 255; um sensor com maior profundidade exigirá adaptação.
- Verificar o padrão Bayer real do sensor. O código atual assume RGGB.
- Definir como os quadros chegam (por exemplo, driver, DCMI e DMA, conforme a configuração da placa) e para onde vão (display, cartão SD ou outro destino).

### 8.4 Integrar hardware

Ainda precisam ser desenvolvidos/configurados:
- inicialização e comunicação com o sensor de imagem;
- captura dos quadros;
- buffers e sincronização com DMA, se utilizado;
- saída para display e/ou armazenamento;
- tratamento de erros e medição de desempenho.

### 8.5 Validar na placa

Depois do porte:
1. comparar a saída da placa com a saída do PC para a mesma imagem;
2. medir tempo por quadro;
3. medir consumo de RAM e Flash;
4. testar resoluções e condições de iluminação reais;
5. verificar se o processamento atende à taxa de quadros desejada.

**Portanto, o projeto já serve para validar a lógica dos algoritmos em C no PC, mas ainda não deve ser descrito como firmware pronto para a STM32H7.**

---

## 9. Limitações conhecidas da versão atual

- Entrada de arquivo limitada a PGM P5 e PPM P6 binários de 8 bits, com valor máximo 255.
- PGM de um canal é interpretado pelo `main.c` como RAW Bayer RGGB, não como imagem monocromática genérica.
- Demosaico bilinear simples.
- White Patch depende de um máximo confiável por canal; pixels saturados ou ruído podem afetar o ganho.
- Equalização independente por canal pode alterar cores.
- Contrast Stretching usa ordenação (`qsort`) e memória temporária.
- Processamento e buffers são de quadro inteiro; não há processamento por linhas/blocos (streaming) nesta versão.
- Não há drivers de sensor, display, SD ou DMA neste projeto de PC.

---

## 10. Roteiro rápido para outro integrante da equipe

1. Extrair o ZIP.
2. Abrir a pasta `prototipo_isp_modular` no VS Code.
3. Compilar usando o comando da seção 4.
4. Executar os comandos da seção 5 para gerar os resultados PPM.
5. Instalar Python/Pillow conforme a seção 3.2, se ainda não estiver disponível.
6. Executar `visualize/visualize.py` conforme a seção 6.
7. Abrir `tests/comparacao_isp.png` para comparar imagens e histogramas.
8. Consultar a seção 8 antes de iniciar o porte para a STM32H7.

Para reproduzir os testes, execute os comandos a partir da pasta principal do projeto. Os caminhos relativos usados nos exemplos pressupõem esse diretório como diretório atual.
