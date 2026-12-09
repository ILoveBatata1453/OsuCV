# OsuCV

Jogo de ritmo inspirado em *osu!* feito em C++ (OpenCV + miniaudio) com rastreamento de objeto vermelho via webcam.

Feito pelos alunos da UFPB, Caio César, Gabriel Neri e Luiz Alberto sob a supervisão do professor Derzu Omaia

Há uso de IA generativa em algum nível

## Requisitos

* Compilador **C++17** (`g++` ou `MSVC`)
* **OpenCV 4** ou **OpenCV 5**
* **miniaudio** (arquivo `miniaudio.h` incluso no repositório)

* **background.mp3** — música de fundo opcional (tutorial e menus)
* Webcam e um objeto vermelho
* Pasta `songs/` com as fases (opcional — necessária para jogar fases)

## Compilar e Executar

### Windows (método recomendado: `compile.bat`)

O repositório inclui um script `compile.bat` que detecta automaticamente o OpenCV via `pkg-config`, compila `miniaudio.cpp` (apenas na primeira vez) e gera o executável:

```bash
# No terminal MSYS2 MINGW64 ou cmd.exe, dentro da pasta do projeto:
compile.bat
```

Isso gera `osucv.exe` na mesma pasta. Execute com:

```bash
./osucv.exe
```

### Windows (método alternativo: linha de comando direta)

No terminal **MSYS2 MINGW64**, instale as dependências:

```bash
pacman -S mingw-w64-x86_64-gcc mingw-w64-x86_64-pkgconf mingw-w64-x86_64-opencv
```

Compile manualmente:

```bash
# Compila miniaudio apenas se nao houver miniaudio.o
if not exist miniaudio.o g++ -std=c++17 -O2 -I. -c miniaudio.cpp -o miniaudio.o

g++ -std=c++17 -O2 -I. main.cpp Sound.cpp miniaudio.o -o osucv.exe $(pkg-config --cflags --libs opencv4) -lmmdevapi -luuid -lole32
./osucv.exe
```

---

### 🐧 Linux (Ubuntu/Debian)

Instale as dependências:

```bash
sudo apt update
sudo apt install build-essential pkg-config libopencv-dev
```

Dê permissão de execução ao script e compile:

```bash
chmod +x compile.sh
./compile.sh
```

Ou compile manualmente:

```bash
g++ -std=c++17 -O2 -I. main.cpp Sound.cpp miniaudio.o -o osucv $(pkg-config --cflags --libs opencv4) -ldl -lpthread -lm
./osucv
```

> Se `opencv4` não for encontrado, tente `opencv5` ou rode `pkg-config --list-all | grep opencv` para descobrir o nome correto no seu sistema.
>
> *(Se usar Wayland e ocorrer erro de janela, rode com `QT_QPA_PLATFORM=xcb ./osucv`)*

---

## Máquina de Estados e Navegação

O jogo agora possui uma máquina de estados completa com os seguintes estados:

| Estado | Descrição |
|--------|-----------|
| **MAIN_MENU** | Menu principal com opções: Jogar, Tutorial, Gravador de Beatmap, Sair |
| **STAGE_SELECT** | Seletor de fases com lista, painel de detalhes e prévia de áudio |
| **PLAYING** | Jogo em execução (Tutorial ou Fase) |
| **PAUSED** | Jogo pausado com menu: Continuar, Reiniciar, Sair |
| **COUNTDOWN** | Contagem regressiva 3-2-1 antes de iniciar/retomar |
| **RESULTS** | Tela de resultados ao fim de uma fase |
| **RECORDER_SELECT** | Seleção de fase para gravação de beatmap |
| **RECORDER** | Gravador de beatmap com mouse |

### Controles do Menu Principal

| Tecla | Ação |
|-------|------|
| `↑` / `W` | Navegar para cima |
| `↓` / `S` | Navegar para baixo |
| `Enter` / `Espaço` | Confirmar seleção |
| `M` | Pausar/retomar música de fundo |
| `ESC` | Sair do programa |

### Controles durante o Jogo (PLAYING)

| Tecla | Ação |
|-------|------|
| `M` | Pausar/retomar música de fundo |
| `ESC` ou `P` | Pausar o jogo |

### Controles da Pausa (PAUSED)

| Tecla | Ação |
|-------|------|
| `↑` / `W` | Navegar para cima |
| `↓` / `S` | Navegar para baixo |
| `Enter` / `Espaço` | Confirmar (Continuar / Reiniciar / Sair) |

### Controles da Tela de Resultados (RESULTS)

| Tecla | Ação |
|-------|------|
| `↑` / `↓` / `W` / `S` | Navegar entre opções |
| `Enter` / `Espaço` | Jogar Novamente ou Voltar ao Seletor |

### Controles do Gravador de Beatmap (RECORDER)

| Tecla | Ação |
|-------|------|
| `Clique esquerdo do mouse` | Gravar nota na posição clicada |
| `1` | Duração lenta (1400 ms) |
| `2` | Duração normal (1000 ms) |
| `3` | Duração rápida (700 ms) |
| `+` / `-` | Ajustar duração em passos de 100 ms |
| `Espaço` | Pausar/retomar gravação |
| `Z` / `Backspace` | Desfazer última nota |
| `S` | Salvar beatmap.csv |
| `ESC` | Cancelar e voltar ao seletor |

### Áudio


* **Música de fundo (`background.mp3`):** toca em loop nos menus e no tutorial. Opcional.
* **Música da fase (`songs/<id>/audio.mp3`):** tocada durante as fases, não faz loop.
* Pressione `M` a qualquer momento para pausar ou retomar a música.

---

### Adicionar Novas Fases (songs/)

Para adicionar uma nova fase, crie uma subpasta dentro de `songs/` com os seguintes arquivos:

```
songs/
└── <id_da_fase>/
    ├── audio.mp3         # Música da fase (obrigatório)
    ├── background.mp4    # Vídeo de fundo em repeat (opcional, exige mp4=true no info.txt)
    ├── info.txt          # Metadados da fase
    └── beatmap.csv       # Batidas da fase (opcional — pode ser criado pelo gravador)
```

### info.txt (formato chave=valor)

```ini
title=Nome da Musica
artist=Artista
dificuldade=Medio
mp4=true
```

* `mp4=true` — ativa o vídeo de fundo na fase. Quando definido, o jogo procura por `songs/<id>/background.mp4` e o exibe em repeat (loop infinito) no fundo da fase, ocultando a imagem da webcam. A webcam continua sendo usada apenas para o rastreamento do objeto vermelho. Se o arquivo não existir ou o OpenCV não conseguir abri-lo, o fundo volta a ser a webcam normalmente.

### beatmap.csv

```csv
tempo_ms,x,y,duracao_ms
1500,320,360,1200
2200,960,360,1200
2900,640,200,900
```

* `tempo_ms`: instante da batida em milissegundos (sincronizado ao relógio da música)
* `x, y`: coordenadas em pixels na resolução 1280x720
* `duracao_ms`: duração de aparição/aproximação da bolinha (ms)
* O parser tolera cabeçalho opcional, linhas vazias, comentários começando com `#`, quebras `\r\n` e `\n`, e ordena automaticamente por `tempo_ms`.

---

## Criar Beatmaps

### Opção 1: Gravador integrado com mouse

1. No menu principal, selecione **Gravador de Beatmap**.
2. Escolha uma fase que tenha `audio.mp3`.
3. A música tocará do início. Clique com o botão esquerdo do mouse no ritmo da música para marcar as batidas.
4. Ajuste a duração com `1`/`2`/`3` ou `+`/`-`.
5. Pressione `S` para salvar ou `ESC` para cancelar.
6. O arquivo `beatmap.csv` será salvo em `songs/<id>/beatmap.csv`.

### Opção 2: Manual (Audacity + Bloco de Notas/Excel)

1. Abra o `audio.mp3` no Audacity.
2. Anote os tempos (em ms) de cada batida na linha do tempo.
3. Crie um arquivo `beatmap.csv` com as colunas `tempo_ms,x,y,duracao_ms`.
4. Defina coordenadas `x` e `y` na resolução 1280x720.
5. Defina `duracao_ms` (ex: 1200 ms para aproximação lenta, 700 ms para rápida).
6. Salve em `songs/<id>/beatmap.csv`.

---

## Pontuação, Combo e Rank

* **Acerto:** `combo++`, pontos = `std::lround(100.0 * (1.0 + (combo / 50.0)))`
* **Erro:** `-25 pontos`, combo zerado
* **Piso:** pontuação nunca fica negativa
* **Rank:** baseado na proporção `score / maxPossibleScore`:
  * `>= 0.95` → **S**
  * `>= 0.85` → **A**
  * `>= 0.70` → **B**
  * `>= 0.50` → **C**
  * `< 0.50` → **D**

Os recordes são salvos em `scores.csv` no formato `stage_id,best_score,best_rank`.

---

## Modo Tutorial

O tutorial usa alvos em posições aleatórias com `background.mp3` em loop infinito. A velocidade progride com base nos acertos:

* **Hits < 5:** Lento (1.60s por batida)
* **5 <= Hits < 15:** Normal (1.35s por batida)
* **Hits >= 15:** Rápido (1.00s por batida)

A velocidade atual é exibida no HUD.

---

### Estrutura do Projeto

```
OsuCV/
├── main.cpp              # Ponto de entrada
├── RhythmGame.hpp        # Maquina de estados, fases, beatmap, pontuacao, gravador
├── RedTracker.hpp        # Rastreamento de objeto vermelho via webcam (inalterado)
├── Target.hpp            # Alvos do jogo (com suporte a beatmap)
├── Sound.hpp             # Interface da classe SoundManager (PIMPL)
├── Sound.cpp             # Implementacao de audio com miniaudio
├── ScoreManager.hpp      # Gerenciador de recordes (scores.csv)
├── miniaudio.cpp         # Implementacao embarcada do miniaudio
├── miniaudio.h           # Biblioteca miniaudio oficial

├── background.mp3        # Musica de fundo (opcional)
├── scores.csv            # Recordes salvos (gerado automaticamente)
├── compile.bat           # Script de compilacao para Windows
├── compile.sh            # Script de compilacao para Linux
├── LICENSE
├── README.md
└── songs/                # Pasta com as fases (criar manualmente)
    └── <id_da_fase>/
        ├── audio.mp3
        ├── info.txt
        └── beatmap.csv
```

> **Nota:** O `miniaudio.h` é multiplataforma nativamente (Windows WASAPI, Linux ALSA/PulseAudio). Não eh necessario nenhum `#ifdef` no codigo-fonte para lidar com diferencas de SO.
