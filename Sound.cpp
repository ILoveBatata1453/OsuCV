#include "Sound.hpp"
#include "miniaudio.h"

#include <iostream>
#include <filesystem>

namespace fs = std::filesystem;

struct SoundManager::Impl {
    static constexpr int kPopPoolSize = 4;

    ma_engine engine{};
    bool engineInitialized = false;

    ma_sound popSounds[kPopPoolSize]{};
    bool popSoundInitialized[kPopPoolSize]{};
    int popIndex = 0;
    int popLoadedCount = 0;

    ma_sound background{};
    bool bgmLoaded = false;
    bool bgmPlaying = false;

    ~Impl() {
        shutdown();
    }

    void shutdown() {
        if (bgmPlaying) {
            ma_sound_stop(&background);
            bgmPlaying = false;
        }
        if (bgmLoaded) {
            ma_sound_uninit(&background);
            bgmLoaded = false;
        }
        for (int i = 0; i < kPopPoolSize; ++i) {
            if (popSoundInitialized[i]) {
                ma_sound_uninit(&popSounds[i]);
                popSoundInitialized[i] = false;
            }
        }
        popLoadedCount = 0;
        popIndex = 0;

        if (engineInitialized) {
            ma_engine_uninit(&engine);
            engineInitialized = false;
        }
    }
};

static fs::path findAudioFile(const std::string& filename) {
    fs::path name(filename);
    if (fs::exists(name)) {
        return fs::absolute(name);
    }

    fs::path current = fs::current_path();
    fs::path candidate = current / name;
    if (fs::exists(candidate)) {
        return candidate;
    }

    fs::path parentCandidate = current.parent_path() / name;
    if (fs::exists(parentCandidate)) {
        return parentCandidate;
    }

    return name;
}

SoundManager::SoundManager() : impl_(std::make_unique<Impl>()) {}
SoundManager::~SoundManager() = default;

bool SoundManager::init(const std::string& popFile, const std::string& bgmFile) {
    auto& impl = *impl_;
    impl.shutdown();

    if (ma_engine_init(nullptr, &impl.engine) != MA_SUCCESS) {
        std::cerr << "Falha ao inicializar o engine de audio." << std::endl;
        return false;
    }
    impl.engineInitialized = true;

    fs::path popPath = findAudioFile(popFile);
    ma_result popResult = ma_sound_init_from_file(
        &impl.engine,
        popPath.string().c_str(),
        MA_SOUND_FLAG_DECODE,
        nullptr,
        nullptr,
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

    fs::path bgmPath = findAudioFile(bgmFile);
    if (ma_sound_init_from_file(
            &impl.engine,
            bgmPath.string().c_str(),
            MA_SOUND_FLAG_STREAM,
            nullptr,
            nullptr,
            &impl.background) == MA_SUCCESS) {
        ma_sound_set_looping(&impl.background, MA_TRUE);
        ma_sound_set_volume(&impl.background, 0.35f);
        impl.bgmLoaded = true;
    } else {
        std::cerr << "Musica de fundo nao encontrada (opcional): " << bgmPath.string() << std::endl;
        impl.bgmLoaded = false;
    }

    return true;
}

void SoundManager::shutdown() {
    impl_->shutdown();
}

void SoundManager::playPop() {
    auto& impl = *impl_;
    if (impl.popLoadedCount == 0) return;

    ma_sound* current = &impl.popSounds[impl.popIndex];
    impl.popIndex = (impl.popIndex + 1) % impl.popLoadedCount;
    ma_sound_seek_to_pcm_frame(current, 0);
    ma_sound_start(current);
}

void SoundManager::playBackground() {
    auto& impl = *impl_;
    if (!impl.bgmLoaded || impl.bgmPlaying) return;
    ma_sound_start(&impl.background);
    impl.bgmPlaying = true;
}

void SoundManager::stopBackground() {
    auto& impl = *impl_;
    if (!impl.bgmPlaying) return;
    ma_sound_stop(&impl.background);
    impl.bgmPlaying = false;
}

void SoundManager::toggleBackground() {
    auto& impl = *impl_;
    if (!impl.bgmLoaded) return;
    if (impl.bgmPlaying) {
        stopBackground();
    } else {
        playBackground();
    }
}

bool SoundManager::isBackgroundPlaying() const {
    return impl_->bgmPlaying;
}