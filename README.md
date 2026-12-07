# Câmera Digital Embarcada — PDI

Câmera num microcontrolador (WeAct STM32H743 + sensor OV7725) com um **ISP escrito pela
equipe**: demosaico, balanço de branco, contraste e gama. Um botão dispara a captura, a imagem
aparece na tela e é salva no cartão SD.

Contexto completo, decisões e pinagem da placa: [`CLAUDE.md`](CLAUDE.md).

## Começo rápido

**Interface gráfica:** dê dois cliques em `interface.bat` (ou rode `py ferramentas/interface.py`).

- **Aba "ISP no PC"**: abre um `.raw` da placa ou gera um RAW sintético. Escolhe o padrão Bayer,
  o balanço de branco, o contraste e o gama, e mostra cada etapa com histograma. Também compara
  com o ISP em C e testa os 4 padrões Bayer.
- **Aba "Placa"**: compila e grava o firmware pelo USB-C, abre o monitor serial e tira fotos
  (RAW ou já com o ISP da placa).

**Pela linha de comando:**

```
py pc/processa_raw.py cena_00                  # ISP de referência num RAW da placa
py pc/processa_raw.py cena_00 --testar-padroes  # descobrir o padrão Bayer
py firmware/isp/teste/compara.py               # teste: ISP em C == ISP em Python
py ferramentas/placa.py tudo                   # compila + grava + monitor serial
py pc/prancha.py a.png b.ppm -o prancha.png    # imagens lado a lado + histogramas
```

Use `py`, não `python`: neste PC o `python` pode abrir o Python do MSYS2, que não tem os pacotes.

## Pastas

| Pasta | O que tem |
|---|---|
| `pc/` | ISP de **referência** em Python (`isp.py`), processamento dos RAW, prancha de histogramas |
| `firmware/isp/` | ISP **oficial da placa** em C, sem malloc, testado contra o Python (`teste/compara.py`) |
| `firmware/usb/` | Link USB da placa: `printf` pela porta COM, comandos, envio de fotos |
| `firmware/prototipo_isp_modular/` | Protótipo antigo de ISP em C (com malloc). Só para estudo |
| `ferramentas/` | `interface.py` (interface gráfica) e `placa.py` (compilar, gravar, monitor, foto) |
| `openmv/` | Scripts para a placa com firmware OpenMV (fase de validação) |
| `stm32cubeide/` | Workspace do STM32CubeIDE com o projeto do firmware |
| `terceiros/MiniSTM32H7xx/` | Repositório da WeAct (exemplos, firmware OpenMV, esquemáticos). Não editar |

## Instalação no PC

- Python 3 com `numpy`, `matplotlib`, `opencv-python`, `pyserial` e `PyQt6`:
  `py -m pip install numpy matplotlib opencv-python pyserial PyQt6`
- `gcc` (MSYS2 UCRT64) para os testes em C.
- STM32CubeIDE e STM32CubeProgrammer para o firmware. A gravação é pelo USB-C (DFU), sem ST-Link.
- O repositório da WeAct não vai para o git: baixe de
  https://github.com/WeActStudio/MiniSTM32H7xx e coloque em `terceiros/MiniSTM32H7xx/`.
