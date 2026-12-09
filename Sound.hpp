#pragma once

#include <string>
#include <memory>

class SoundManager {
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;

public:
    SoundManager();
    ~SoundManager();

    SoundManager(const SoundManager&) = delete;
    SoundManager& operator=(const SoundManager&) = delete;
    SoundManager(SoundManager&&) = default;
    SoundManager& operator=(SoundManager&&) = default;

    // Inicializa o engine de audio e carrega musica de fundo.
    bool init(const std::string& popFile = "", const std::string& bgmFile = "background.mp3");
    void shutdown();

    // Efeitos sonoros
    void playPop();

    // Controle dinamico de musica
    // Carrega uma nova musica, descarregando a anterior com ma_sound_uninit (sem vazar recursos).
    // loop = true toca em loop infinito; loop = false toca uma vez.
    bool loadMusic(const std::string& path, bool loop);

    void playMusic();      // inicia/retoma a reproducao (respeita cursor atual se pausado)
    void pauseMusic();     // pausa preservando a posicao do cursor
    void resumeMusic();    // retoma a partir do cursor atual
    void stopMusic();      // para e retorna o cursor ao inicio (seek 0)

    double getMusicTimeMs() const;      // posicao atual da musica em milissegundos
    double getMusicDurationMs() const;  // duracao total da musica em milissegundos (0 se indisponivel)
    bool isMusicFinished() const;       // true se a musica chegou ao fim (nao-looping)

    // Move o cursor da musica para o tempo (em segundos) informado.
    void seekMusic(double seconds);

    // Toggle de mudo/musica (tecla M) - nao quebra sincronia.
    void toggleBackground();
    bool isBackgroundPlaying() const;

    // Ajusta volume da musica (0.0 a 1.0).
    void setMusicVolume(float volume);
};