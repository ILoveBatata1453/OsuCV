@echo off
cd /d %~dp0

rem Detectar OpenCV via pkg-config (tenta opencv5, depois opencv4)
set FLAGS=
for /f "tokens=*" %%a in ('pkg-config --cflags --libs opencv5 2^>nul') do set FLAGS=%%a
if "%FLAGS%"=="" (
    for /f "tokens=*" %%a in ('pkg-config --cflags --libs opencv4 2^>nul') do set FLAGS=%%a
)
if "%FLAGS%"=="" (
    echo ERRO: OpenCV nao encontrado via pkg-config.
    goto fail
)

echo Flags: %FLAGS%
echo Compilando miniaudio.cpp (se necessario)...
if not exist miniaudio.o (
    g++ -std=c++17 -O2 -I. -c miniaudio.cpp -o miniaudio.o
    if errorlevel 1 goto fail
)

echo Compilando e linkando osucv.exe...
g++ -std=c++17 -O2 -I. main.cpp Sound.cpp miniaudio.o -o osucv.exe %FLAGS% -lmmdevapi -luuid -lole32
if errorlevel 1 goto fail

echo SUCESSO: osucv.exe gerado
goto end

:fail
echo FALHA na compilacao
:end