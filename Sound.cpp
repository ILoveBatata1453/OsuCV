#include "Sound.hpp"
#include "miniaudio.h"

#include <iostream>
#include <filesystem>
#include <algorithm>
#include <system_error>
#include <cmath>

namespace fs = std::filesystem;

struct SoundManager::Impl {
    static constexpr int kPopPoolSize = 4;

    ma_engine engine{};
    bool engineInitialized = false;

    ma_sound popSounds[kPopPoolSize]{};
    bool popSoundInitialized[kPopPoolSize]{};
    int popIndex = 0;
    int popLoadedCount = 0;

    ma_sound music{};
    bool musicLoaded = false;
    bool musicPlaying = false;
    bool musicLoop = false;
    bool musicMuted = false;
    float musicVolume = 0.35f;

    ~Impl() {
        shutdown();
    }

    void applyMusicVolume() {
        if (musicLoaded) {
            ma_sound_set_volume(&music, musicMuted ? 0.0f : musicVolume);
        }
    }

    void syncPlayingState() {
        if (!musicLoaded) {
            musicPlaying = false;
            return;
        }
        musicPlaying = (ma_sound_is_playing(&music) == MA_TRUE);
    }

    void unloadMusic() {
        if (musicLoaded) {
            ma_sound_stop(&music);
            ma_sound_uninit(&music);
            musicLoaded = false;
        }
        musicPlaying = false;
        musicLoop = false;
    }

    void shutdown() {
        unloadMusic();

        for (int i = 0; i < kPopPoolSize; ++i) {
            if (popSoundInitialized[i]) {
                ma_sound_uninit(&popSounds[i]);
                popSoundInitialized[i] = false;
            }
        }
        popLoadedCount = 0;
        popIndex = 0;
        musicMuted = false;

        if (engineInitialized) {
            ma_engine_uninit(&engine);
            engineInitialized = false;
        }
    }
};

static bool tryResolvePath(const fs::path& name, fs::path& out) {
    std::error_code ec;
    if (name.empty()) return false;

    if (fs::exists(name, ec) && !ec) {
        fs::path abs = fs::absolute(name, ec);
        out = ec ? name : abs;
        return true;
    }

    fs::path current = fs::current_path(ec);
    if (!ec) {
        fs::path candidate = current / name;
        if (fs::exists(candidate, ec) && !ec) {
            out = candidate;
            return true;
        }

        fs::path parentCandidate = current.parent_path() / name;
        if (fs::exists(parentCandidate, ec) && !ec) {
            out = parentCandidate;
            return true;
        }
    }

    return false;
}

static fs::path findAudioFile(const std::string& filename) {
    fs::path resolved;
    // Tenta primeiro como UTF-8 e depois na codificacao nativa (compatibilidade com acentos no Windows).
    fs::path utf8Name = fs::u8path(filename);
    if (tryResolvePath(utf8Name, resolved)) return resolved;

    fs::path nativeName(filename);
    if (nativeName != utf8Name && tryResolvePath(nativeName, resolved)) return resolved;

    return utf8Name;
}

static ma_result initSoundFromPath(ma_engine* engine, const fs::path& path,
                                   ma_uint32 flags, ma_sound* sound) {
#ifdef _WIN32
    return ma_sound_init_from_file_w(engine, path.c_str(), flags, nullptr, nullptr, sound);
#else
    return ma_sound_init_from_file(engine, path.string().c_str(), flags, nullptr, nullptr, sound);
#endif
}

SoundManager::SoundManager() : impl_(std::make_unique<Impl>()) {}
SoundManager::~SoundManager() = default;

bool SoundManager::init(const std::string& popFile, const std::string& bgmFile) {
    if (!impl_) impl_ = std::make_unique<Impl>();
    auto& impl = *impl_;
    impl.shutdown();

    if (ma_engine_init(nullptr, &impl.engine) != MA_SUCCESS) {
        std::cerr << "Falha ao inicializar o engine de audio." << std::endl;
        return false;
    }
    impl.engineInitialized = true;

    // Som de acerto (opcional quando popFile esta vazio)
    if (!popFile.empty()) {
        fs::path popPath = findAudioFile(popFile);
        ma_result popResult = initSoundFromPath(
            &impl.engine,
            popPath,
            MA_SOUND_FLAG_DECODE,
            &impl.popSounds[0]
        );

        if (popResult != MA_SUCCESS) {
            std::cerr << "Nao foi possivel carregar o som de acerto: " << popPath.string() << std::endl;
        } else {
            impl.popSoundInitialized[0] = true;
            impl.popLoadedCount = 1;

            for (int i = 1; i < Impl::kPopPoolSize; ++i) {
                if (ma_sound_init_copy(&impl.engine, &impl.popSounds[0], 0, nullptr, &impl.popSounds[i]) == MA_SUCCESS) {
                    impl.popSoundInitialized[i] = true;
                    impl.popLoadedCount++;
                } else {
                    break;
                }
            }
        }
    }

    // Carrega musica de fundo inicial (opcional)
    if (!bgmFile.empty()) {
        fs::path bgmPath = findAudioFile(bgmFile);
        if (initSoundFromPath(&impl.engine, bgmPath, MA_SOUND_FLAG_STREAM, &impl.music) == MA_SUCCESS) {
            ma_sound_set_looping(&impl.music, MA_TRUE);
            impl.musicLoaded = true;
            impl.musicLoop = true;
            impl.musicPlaying = false;
            impl.applyMusicVolume();
        } else {
            std::cerr << "Musica de fundo nao encontrada (opcional): " << bgmPath.string() << std::endl;
            impl.musicLoaded = false;
            impl.musicLoop = false;
        }
    }

    return true;
}

void SoundManager::shutdown() {
    if (!impl_) return;
    impl_->shutdown();
}

void SoundManager::playPop() {
    if (!impl_) return;
    auto& impl = *impl_;
    if (impl.popLoadedCount == 0) return;

    ma_sound* current = &impl.popSounds[impl.popIndex];
    impl.popIndex = (impl.popIndex + 1) % impl.popLoadedCount;
    ma_sound_seek_to_pcm_frame(current, 0);
    ma_sound_start(current);
}

// ----- Controle dinamico de musica -----

bool SoundManager::loadMusic(const std::string& path, bool loop) {
    if (!impl_) return false;
    auto& impl = *impl_;
    if (!impl.engineInitialized) {
        std::cerr << "Engine de audio nao inicializado ao carregar: " << path << std::endl;
        return false;
    }

    // Descarrega a musica anterior antes de carregar a nova (sem vazamento).
    impl.unloadMusic();

    fs::path musicPath = findAudioFile(path);
    if (initSoundFromPath(&impl.engine, musicPath, MA_SOUND_FLAG_STREAM, &impl.music) == MA_SUCCESS) {
        ma_sound_set_looping(&impl.music, loop ? MA_TRUE : MA_FALSE);
        impl.musicLoaded = true;
        impl.musicLoop = loop;
        impl.musicPlaying = false;
        impl.applyMusicVolume();
        return true;
    }

    std::cerr << "Nao foi possivel carregar a musica: " << musicPath.string() << std::endl;
    impl.musicLoaded = false;
    impl.musicLoop = false;
    impl.musicPlaying = false;
    return false;
}

void SoundManager::playMusic() {
    if (!impl_) return;
    auto& impl = *impl_;
    if (!impl.musicLoaded) return;

    impl.syncPlayingState();

    // Se a faixa nao-looping ja chegou ao fim, reinicia do inicio.
    if (!impl.musicLoop && ma_sound_at_end(&impl.music) == MA_TRUE) {
        ma_sound_seek_to_pcm_frame(&impl.music, 0);
        impl.musicPlaying = false;
    }

    if (impl.musicPlaying) return;
    impl.applyMusicVolume();
    ma_sound_start(&impl.music);
    impl.musicPlaying = true;
}

void SoundManager::pauseMusic() {
    if (!impl_) return;
    auto& impl = *impl_;
    if (!impl.musicLoaded) return;
    impl.syncPlayingState();
    if (!impl.musicPlaying) return;
    ma_sound_stop(&impl.music);  // pausa preservando o cursor
    impl.musicPlaying = false;
}

void SoundManager::resumeMusic() {
    if (!impl_) return;
    auto& impl = *impl_;
    if (!impl.musicLoaded) return;
    impl.syncPlayingState();
    if (impl.musicPlaying) return;
    if (!impl.musicLoop && ma_sound_at_end(&impl.music) == MA_TRUE) return;
    impl.applyMusicVolume();
    ma_sound_start(&impl.music);  // retoma a partir do cursor atual
    impl.musicPlaying = true;
}

void SoundManager::stopMusic() {
    if (!impl_) return;
    auto& impl = *impl_;
    if (!impl.musicLoaded) return;
    ma_sound_stop(&impl.music);
    ma_sound_seek_to_pcm_frame(&impl.music, 0);  // volta ao inicio mesmo se estava pausado
    impl.musicPlaying = false;
}

void SoundManager::seekMusic(double seconds) {
    if (!impl_) return;
    auto& impl = *impl_;
    if (!impl.musicLoaded) return;

    // Usa a taxa de amostragem real do arquivo de audio (nao a do engine).
    ma_uint32 sampleRate = 0;
    if (ma_sound_get_data_format(&impl.music, nullptr, nullptr, &sampleRate, nullptr, 0) != MA_SUCCESS ||
        sampleRate == 0) {
        sampleRate = ma_engine_get_sample_rate(&impl.engine);
    }

    double clampedSec = std::max(0.0, seconds);
    ma_uint64 targetFrame = static_cast<ma_uint64>(std::llround(clampedSec * static_cast<double>(sampleRate)));

    // Evita ultrapassar o fim da faixa e encerrar o gravador acidentalmente.
    ma_uint64 totalFrames = 0;
    if (ma_sound_get_length_in_pcm_frames(&impl.music, &totalFrames) == MA_SUCCESS && totalFrames > 0) {
        const ma_uint64 margin = std::min<ma_uint64>(totalFrames - 1, static_cast<ma_uint64>(sampleRate / 20));
        const ma_uint64 maxFrame = (totalFrames > margin + 1) ? (totalFrames - 1 - margin) : (totalFrames - 1);
        targetFrame = std::min(targetFrame, maxFrame);
    }

    ma_sound_seek_to_pcm_frame(&impl.music, targetFrame);
    impl.syncPlayingState();
}

double SoundManager::getMusicTimeMs() const {
    if (!impl_) return 0.0;
    auto& impl = *impl_;
    if (!impl.musicLoaded) return 0.0;
    float seconds = 0.0f;
    ma_sound_get_cursor_in_seconds(&impl.music, &seconds);
    return static_cast<double>(seconds) * 1000.0;
}

double SoundManager::getMusicDurationMs() const {
    if (!impl_) return 0.0;
    auto& impl = *impl_;
    if (!impl.musicLoaded) return 0.0;
    float seconds = 0.0f;
    if (ma_sound_get_length_in_seconds(&impl.music, &seconds) != MA_SUCCESS || seconds <= 0.0f) {
        return 0.0;
    }
    return static_cast<double>(seconds) * 1000.0;
}

bool SoundManager::isMusicFinished() const {
    if (!impl_) return false;
    auto& impl = *impl_;
    if (!impl.musicLoaded || impl.musicLoop) return false;
    return ma_sound_at_end(&impl.music) == MA_TRUE;
}

void SoundManager::toggleBackground() {
    if (!impl_) return;
    auto& impl = *impl_;
    // Alterna mudo por volume para nao pausar o relogio nem quebrar sincronia.
    impl.musicMuted = !impl.musicMuted;
    impl.applyMusicVolume();
}

bool SoundManager::isBackgroundPlaying() const {
    if (!impl_) return false;
    auto& impl = *impl_;
    return impl.musicLoaded &&
           !impl.musicMuted &&
           ma_sound_is_playing(&impl.music) == MA_TRUE;
}

void SoundManager::setMusicVolume(float volume) {
    if (!impl_) return;
    auto& impl = *impl_;
    impl.musicVolume = std::clamp(volume, 0.0f, 1.0f);
    impl.applyMusicVolume();
}