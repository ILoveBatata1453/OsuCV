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

    bool init(const std::string& popFile = "bolha.mp3", const std::string& bgmFile = "background.mp3");
    void shutdown();
    void playPop();
    void playBackground();
    void stopBackground();
    void toggleBackground();
    bool isBackgroundPlaying() const;
};