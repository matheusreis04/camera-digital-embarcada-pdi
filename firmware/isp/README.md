# firmware/isp — ISP em C (port de `pc/isp.py`)

Código portável PC/MCU: **sem malloc**, sem `double`, buffers de imagem fornecidos pelo
chamador (arrays estáticos). O único estado da biblioteca é um histograma estático de 2 KB.

| Python (`pc/isp.py`)       | C (`isp.h`)                                         |
|----------------------------|-----------------------------------------------------|
| `black_level`              | `isp_estima_preto` + `isp_black_level_lut`          |
| `demosaico_bilinear`       | `isp_demosaico_bilinear` (BAYER8 → RGB16)           |
| `wb_gray_world`            | `isp_wb_gray_world` (RGB16 → RGB16, pode in == out) |
| `wb_white_patch`           | `isp_wb_white_patch`                                |
| `contraste_esticamento`    | `isp_contraste_esticamento`                         |
| `equalizacao_histograma`   | `isp_equalizacao_histograma` (alternativa ao esticamento) |
| `gama_lut` / `aplica_gama` | `isp_gama_lut` / `isp_aplica_gama` (→ RGB888 ou RGB565) |
| `pipeline`                 | `isp_pipeline` (+ `isp_config_padrao()`)            |

## Decisões que diferem do Python (e por quê)

- **Floats em [0, 1] viram `uint16` em ponto fixo** (`ISP_FMT_RGB16`, 65535 = 1,0).
  QVGA em RGB float32 ocuparia 900 KB; em uint16 são 450 KB. O erro de quantização é
  ~0,004 nível de 8 bits.
- **Black level vira uma LUT de 256 entradas** que o demosaico consulta ao ler o RAW,
  em vez de gerar uma imagem normalizada (economiza 150 KB).
- **Percentis sem ordenar**: o k-ésimo menor valor sai de duas passadas de histograma
  (bits altos, depois bits baixos). É exato e reproduz a interpolação linear do
  `np.percentile`.
- Os percentis da luminância usam R+G+B (inteiro) em vez de (R+G+B)/3 — mesmo resultado.

## Memória na placa (QVGA 320x240)

| Buffer                      | Tamanho   | Sugestão de região            |
|-----------------------------|-----------|-------------------------------|
| RAW Bayer 8 bits (DCMI)     |  76.800 B | SRAM1–3 (0x30000000, 288 KB)  |
| Trabalho RGB16              | 460.800 B | AXI SRAM (0x24000000, 512 KB) |
| Saída RGB565 (tela/SD)      | 153.600 B | SRAM1–3                       |

Total ≈ 691 KB. Se faltar espaço, o próximo passo é processar por faixas de linhas.
Na saída RGB565 os pixels ficam na ordem de bytes da CPU (little-endian); a tela SPI
normalmente quer o byte alto primeiro, então troque os bytes na hora de enviar.

## Teste de equivalência com o Python

```
python firmware/isp/teste/compara.py                 # RAW sintético, 4 padrões x 2 WB
python firmware/isp/teste/compara.py --raw cena_00.raw   # RAW real da placa
```

Compila `teste/isp_cli.c` + `isp.c` para o PC, roda os dois ISPs no mesmo RAW e compara
etapa por etapa. Precisa de um compilador C: `gcc` (MSYS2/MinGW) ou `pip install ziglang`
(o script usa `python -m ziglang cc` automaticamente); ou passe `--cc`.

Critérios de aprovação:

- nível de preto, ganhos de WB e limites de contraste: diferença relativa < 0,1 %;
- LUT de gama idêntica;
- demosaico, WB e contraste: diferença máxima ≤ 1 nível (na prática ≈ 0,01);
- valor de 8 bits que entra na LUT de gama: diferença máxima ≤ 1;
- imagem final: PSNR ≥ 60 dB.

Com **equalização** (`--contraste equalizacao` / `ISP_CONTRASTE_EQUALIZACAO`), a curva também
é uma tabela com degraus, então o teste confere as peças: curva C x Python ≤ 1 nível, nível de
entrada da curva ±1, o C aplicou a própria curva ao próprio nível, e PSNR final ≥ 50 dB (duas
tabelas com degraus em sequência ampliam os raros arredondamentos diferentes). A equalização é
feita pela luminância, com a mesma curva nos 3 canais, para não desfazer o balanço de branco.

Hoje: 11 casos (4 padrões x 2 WB, preto fixo + gama 1,8, equalização x 2 WB), todos OK.

**Por que a imagem final pode diferir mais que 1 nível em poucos pixels:** quando o valor
antes do gama cai quase exatamente em x,5, o C e o NumPy (float32) podem arredondar para
lados diferentes. No escuro a LUT é muito inclinada (`lut[0] = 0`, `lut[1] = 21`), então
±1 no índice vira vários níveis na saída. Nenhuma das duas versões está "mais certa".
Resultado atual no RAW sintético: índice máx. ±1 em < 0,3 % das amostras, final com
PSNR entre 69 e 95 dB.

Cross-compilação conferida com o GCC do STM32CubeIDE (Cortex-M7, FPU `fpv5-d16`, sem
avisos com `-Wconversion -Wdouble-promotion`): ~2,8 KB de código, 2 KB de BSS.
Os tempos que o teste imprime são do PC; os da placa ainda precisam ser medidos (DWT/CYCCNT).
