#!/usr/bin/env bash
set -e

cd "$(dirname "$0")"

# Detectar OpenCV via pkg-config (tenta opencv4, depois opencv5)
FLAGS=""
if pkg-config --exists opencv4 2>/dev/null; then
    FLAGS=$(pkg-config --cflags --libs opencv4)
elif pkg-config --exists opencv5 2>/dev/null; then
    FLAGS=$(pkg-config --cflags --libs opencv5)
else
    echo "ERRO: OpenCV nao encontrado via pkg-config."
    exit 1
fi

echo "Flags: $FLAGS"

# Compilar miniaudio.cpp se necessario
if [ ! -f miniaudio.o ] || [ miniaudio.h -nt miniaudio.o ]; then
    echo "Compilando miniaudio.cpp..."
    g++ -std=c++17 -O2 -I. -c miniaudio.cpp -o miniaudio.o
fi

echo "Compilando e linkando osucv..."
g++ -std=c++17 -O2 -I. main.cpp Sound.cpp miniaudio.o -o osucv $FLAGS -ldl -lpthread -lm

echo "SUCESSO: osucv gerado"