# Câmera Digital Embarcada — PDI

Câmera num microcontrolador (WeAct STM32H743 + sensor OV7725) com um **ISP escrito pela
equipe**: demosaico, balanço de branco, contraste e gama. Um botão dispara a captura, a imagem
aparece na tela e é salva no cartão SD.

Contexto completo, decisões e pinagem da placa: [`CLAUDE.md`](CLAUDE.md).

## Começo rápido

**Interface gráfica:** dê dois cliques em `interface.bat`. Na primeira vez ele cria o ambiente
virtual `.venv` e instala as dependências de `requirements.txt` (demora alguns minutos); depois
só abre a interface com o Python do `.venv`.

- **Aba "ISP no PC"**: abre um `.raw` da placa ou gera um RAW sintético. Escolhe o padrão Bayer,
  o balanço de branco, o contraste e o gama, e mostra cada etapa com histograma. Também compara
  com o ISP em C e testa os 4 padrões Bayer.
- **Aba "Placa"**: compila e grava o firmware pelo USB-C, abre o monitor serial e tira fotos
  (RAW ou já com o ISP da placa).
- **Aba "Câmera (tela simulada)"**: a tela da câmera no PC, recebida da placa pelo USB, com o
  botão K1 e um knob que simula o encoder com botão (girar = ESQ/DIR, apertar = OK). Também
  lista e baixa as fotos do cartão SD.

**Usando a câmera** (na tela simulada ou, depois, na LCD de 1,8" com o encoder):

- **Preview**: K1 tira a foto (ISP completo 320x240, salva no SD); girar troca o modo do ISP
  (ISP completo / Crua / Sem WB / Sem contraste / Sem gama, para comparar as etapas);
  apertar abre o menu.
- **Menu**: Voltar, Galeria (fotos do SD; apertar = apagar), Modo, Info, Formatar cartão.
  K1 sai de qualquer tela.
- O cartão usa o nosso sistema de arquivos de slots (sem FAT): **formatar pela câmera apaga o
  cartão inteiro**. Para tirar as fotos: `SLOT n` pelo USB, ou `py pc/extrai_slots.py`.

**Pela linha de comando:**

```
py pc/processa_raw.py cena_00                  # ISP de referência num RAW da placa
py pc/processa_raw.py cena_00 --testar-padroes  # descobrir o padrão Bayer
py firmware/isp/teste/compara.py               # teste: ISP em C == ISP em Python
py firmware/fs/teste/testa_fs.py               # teste: sistema de arquivos do SD (cartão = .img)
py pc/extrai_slots.py cartao.img               # fotos de uma imagem do cartão -> PNG
py ferramentas/placa.py tudo                   # compila + grava + monitor serial
py pc/prancha.py a.png b.ppm -o prancha.png    # imagens lado a lado + histogramas
```

Use `py`, não `python`: neste PC o `python` pode abrir o Python do MSYS2, que não tem os pacotes.

## Pastas

| Pasta | O que tem |
|---|---|
| `pc/` | ISP de **referência** em Python (`isp.py`), processamento dos RAW, prancha de histogramas |
| `firmware/isp/` | ISP **oficial da placa** em C, sem malloc, testado contra o Python (`teste/compara.py`) |
| `firmware/usb/` | Link USB da placa: `printf` pela porta COM, comandos, botões simulados, envio de fotos e da tela |
| `firmware/gui/` | Desenho no framebuffer 160x128 (retângulos, fonte 5x7, imagem reduzida) |
| `firmware/fs/` | Sistema de arquivos de slots fixos do cartão SD (testado no PC com um `.img`) |
| `firmware/prototipo_isp_modular/` | Protótipo antigo de ISP em C (com malloc). Só para estudo |
| `ferramentas/` | `interface.py` (interface gráfica) e `placa.py` (compilar, gravar, monitor, foto) |
| `openmv/` | Scripts para a placa com firmware OpenMV (fase de validação) |
| `stm32cubeide/` | Workspace do STM32CubeIDE com o projeto do firmware |
| `terceiros/MiniSTM32H7xx/` | Repositório da WeAct (exemplos, firmware OpenMV, esquemáticos). Não editar |

## Instalação no PC

- Python 3 com `numpy`, `matplotlib`, `opencv-python`, `pyserial` e `PyQt6` (`requirements.txt`).
  O `interface.bat` cria o `.venv` sozinho; à mão: `py -m venv .venv` e
  `.venv\Scripts\python -m pip install -r requirements.txt`. Para os scripts de linha de comando,
  use `.venv\Scripts\python` no lugar de `py`.
- `gcc` (MSYS2 UCRT64) para os testes em C.
- STM32CubeIDE e STM32CubeProgrammer para o firmware. A gravação é pelo USB-C (DFU), sem ST-Link.
- O repositório da WeAct não vai para o git: baixe de
  https://github.com/WeActStudio/MiniSTM32H7xx e coloque em `terceiros/MiniSTM32H7xx/`.

## Status

Fase 3 em andamento (branch `fase3-sd-gui-tela`): cartão SD, sistema de arquivos de slots, GUI e tela simulada.
