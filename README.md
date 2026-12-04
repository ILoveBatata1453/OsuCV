# OsuCV

Jogo de ritmo inspirado em *osu!* feito em OpenCV

## Requisitos

* Compilador **C++17** (`g++` ou `MSVC`)
* **OpenCV 4**
* **miniaudio** (arquivo `miniaudio.h` incluso no repositório)
* **bolha.mp3** — efeito sonoro de acerto (deve estar ao lado do executável)
* **background.mp3** — música de fundo opcional (se não existir, o jogo roda normalmente sem som de fundo)
* Webcam e um objeto vermelho

## Compilar e Executar

### 🪟 Windows (método recomendado: `compile.bat`)

O repositório inclui um script `compile.bat` que detecta automaticamente o OpenCV via `pkg-config`, compila `miniaudio.cpp` (apenas na primeira vez) e gera o executável:

```bash
# No terminal MSYS2 MINGW64 ou cmd.exe, dentro da pasta do projeto:
compile.bat
```

Isso gera `osucv.exe` na mesma pasta. Execute com:

```bash
./osucv.exe
```

### 🪟 Windows (método alternativo: linha de comando direta)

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

### 🎮 Controles durante o jogo

| Tecla | Ação |
|-------|------|
| `M` | Pausa/retoma a música de fundo |
| `ESC` | Sai do jogo |

### 🔊 Áudio

* **Som de acerto (`bolha.mp3`):** toca sempre que você acerta um alvo no ritmo. Obrigatório para a experiência completa.
* **Música de fundo (`background.mp3`):** toca em loop durante o jogo. Opcional — se o arquivo não estiver presente, o jogo exibe um aviso e continua rodando normalmente.
* Pressione `M` a qualquer momento para pausar ou retomar a música de fundo.

---

### 📁 Estrutura do projeto

```
OsuCV/
├── main.cpp              # Ponto de entrada
├── RhythmGame.hpp        # Lógica principal do jogo
├── RedTracker.hpp        # Rastreamento de objeto vermelho via webcam (OpenCV)
├── Target.hpp            # Alvos do jogo de ritmo
├── Sound.hpp             # Interface da classe SoundManager (PIMPL)
├── Sound.cpp             # Implementacao de audio com miniaudio (multiplataforma)
├── miniaudio.cpp         # Implementacao embarcada do miniaudio (compilada uma vez)
├── miniaudio.h           # Biblioteca miniaudio oficial (multiplataforma)
├── bolha.mp3             # Efeito sonoro de acerto
├── background.mp3        # Musica de fundo (opcional)
├── compile.bat           # Script de compilacao para Windows
├── compile.sh            # Script de compilacao para Linux
├── LICENSE
└── README.md
```

> **Nota:** O `miniaudio.h` é multiplataforma nativamente (Windows WASAPI, Linux ALSA/PulseAudio). Não eh necessario nenhum `#ifdef` no codigo-fonte para lidar com diferencas de SO.
