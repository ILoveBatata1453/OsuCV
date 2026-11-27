# OsuCV

Jogo de ritmo inspirado em osu! com OpenCV

Requisitos

Compilador **C++17** (`g++` ou `MSVC`)
OpenCV 4
Webcam e um objeto com ponta vermelha

ompilar e Executar

- Linux (Ubuntu/Debian)

Instale as dependências:

sudo apt install build-essential pkg-config libopencv-dev


Compile e execute:

g++ -std=c++17 -O2 -I. main.cpp -o osucv `pkg-config --cflags --libs opencv4`
./osucv


---

Windows (MSYS2 / MinGW64)

No terminal MSYS2 MINGW64, instale as dependências:

pacman -S mingw-w64-x86_64-gcc mingw-w64-x86_64-pkgconf mingw-w64-x86_64-opencv

Compile e execute:

g++ -std=c++17 -O2 -I. main.cpp -o osucv.exe $(pkg-config --cflags --libs opencv4)
./osucv.exe
