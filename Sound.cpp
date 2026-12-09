#include "Sound.hpp"
#include "miniaudio.h"

#include <iostream>
#include <filesystem>
#include <algorithm>
#include <system_error>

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

static fs::path findAudioFile(const std::string& filename) {
    std::error_code ec;
    fs::path name = fs::u8path(filename);
    if (fs::exists(name, ec) && !ec) {
        fs::path abs = fs::absolute(name, ec);
        return ec ? name : abs;
    }

    fs::path current = fs::current_path(ec);
    if (!ec) {
        fs::path candidate = current / name;
        if (fs::exists(candidate, ec) && !ec) {
            return candidate;
        }

        fs::path parentCandidate = current.parent_path() / name;
        if (fs::exists(parentCandidate, ec) && !ec) {
            return parentCandidate;
        }
    }

    return name;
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

    // Carrega musica de fundo inicial (opcional)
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

    // Se a faixa nao-looping ja chegou ao fim, reinicia do inicio.
    if (!impl.musicLoop && ma_sound_at_end(&impl.music)) {
        ma_sound_seek_to_pcm_frame(&impl.music, 0);
        impl.musicPlaying = false;
    }

    if (impl.musicPlaying && ma_sound_is_playing(&impl.music) == MA_TRUE) return;
    impl.applyMusicVolume();
    ma_sound_start(&impl.music);
    impl.musicPlaying = true;
}

void SoundManager::pauseMusic() {
    if (!impl_) return;
    auto& impl = *impl_;
    if (!impl.musicLoaded || !impl.musicPlaying) return;
    ma_sound_stop(&impl.music);  // pausa preservando o cursor
    impl.musicPlaying = false;
}

void SoundManager::resumeMusic() {
    if (!impl_) return;
    auto& impl = *impl_;
    if (!impl.musicLoaded || impl.musicPlaying) return;
    if (!impl.musicLoop && ma_sound_at_end(&impl.music)) return;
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
    ma_uint32 sampleRate = ma_engine_get_sample_rate(&impl.engine);
    ma_uint64 frame = static_cast<ma_uint64>(std::max(0.0, seconds) * static_cast<double>(sampleRate));
    ma_sound_seek_to_pcm_frame(&impl.music, frame);
}

double SoundManager::getMusicTimeMs() const {
    if (!impl_) return 0.0;
    auto& impl = *impl_;
    if (!impl.musicLoaded) return 0.0;
    float seconds = 0.0f;
    ma_sound_get_cursor_in_seconds(&impl.music, &seconds);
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