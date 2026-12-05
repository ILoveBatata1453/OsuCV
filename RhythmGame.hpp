#pragma once

#include <opencv2/opencv.hpp>
#include <vector>
#include <string>
#include <chrono>
#include <stdexcept>
#include <iostream>
#include <algorithm>
#include <filesystem>
#include <cmath>
#include <fstream>
#include <sstream>
#include <cctype>

#include "Target.hpp"
#include "RedTracker.hpp"
#include "Sound.hpp"
#include "ScoreManager.hpp"

namespace fs = std::filesystem;

// ---------------- Estruturas de beatmap / fase ----------------

struct BeatmapNote {
    int tempoMs = 0;
    int x = 0;
    int y = 0;
    int duracaoMs = 0;
};

struct StageInfo {
    std::string id;
    std::string title;
    std::string artist;
    std::string difficulty;
    std::vector<BeatmapNote> notes;
    int bestScore = 0;
    std::string bestRank = "D";
};

class RhythmGame {
private:
    // ================= Maquina de estados =================
    enum class GameState {
        MAIN_MENU,
        STAGE_SELECT,
        PLAYING,
        PAUSED,
        COUNTDOWN,
        RESULTS,
        RECORDER_SELECT,
        RECORDER
    };

    enum class GameMode { TUTORIAL, STAGE };

    // ================= Constantes =================
    static constexpr double TUTORIAL_SLOW_SEC   = 1.60;
    static constexpr double TUTORIAL_NORMAL_SEC = 1.35;
    static constexpr double TUTORIAL_FAST_SEC   = 1.00;

    static constexpr int kBeatmapRefWidth  = 1280;
    static constexpr int kBeatmapRefHeight = 720;
    static constexpr double kStageLateWindowMs = 150.0;
    static constexpr int kMissPenalty = 25;
    static constexpr int kStageSelectVisibleRows = 6;

    // ================= Recursos =================
    cv::VideoCapture cap_;
    std::string windowName_;
    int frameWidth_;
    int frameHeight_;
    int tutorialTargetCount_;

    RedTracker tracker_;
    SoundManager sound_;
    ScoreManager scoreManager_;

    // ================= Estado =================
    GameState gameState_ = GameState::MAIN_MENU;
    GameMode gameMode_ = GameMode::TUTORIAL;
    bool menuBgmActive_ = false;

    // Menu principal
    struct MenuItem { std::string text; std::string hint; };
    std::vector<MenuItem> mainMenuItems_;
    int mainMenuSelected_ = 0;

    // Seletor de fases
    std::vector<StageInfo> stages_;
    int stageSelectSelected_ = 0;
    bool stagePreviewPlaying_ = false;

    // Pausa
    struct PauseMenuItem { std::string text; };
    std::vector<PauseMenuItem> pauseItems_;
    int pauseSelected_ = 0;

    // Resultados
    struct ResultItem { std::string text; };
    std::vector<ResultItem> resultItems_;
    int resultSelected_ = 0;

    // Recorder
    std::vector<std::string> recorderFolders_;
    int recorderSelectSelected_ = 0;
    bool recorderActive_ = false;
    std::string recorderStageId_;
    std::vector<BeatmapNote> recorderNotes_;
    int recorderDurationMs_ = 1000;
    bool recorderPaused_ = false;
    cv::Point recorderFlashPos_{0, 0};
    std::chrono::steady_clock::time_point recorderFlashTime_{};
    bool recorderHasFlash_ = false;

    // ================= Jogo (tutorial e fase) =================
    std::vector<Target> targets_;
    int score_ = 0;
    int combo_ = 0;
    int maxCombo_ = 0;
    int hits_ = 0;
    int misses_ = 0;
    double hitWindowRatio_ = 0.32;

    // Tutorial
    double tutorialBeatInterval_ = TUTORIAL_SLOW_SEC;
    double tutorialBeatElapsed_ = 0.0;
    double currentBeatFraction_ = 0.0;
    int activeTargetIndex_ = 0;
    bool pulseActive_ = false;
    bool pulseAlreadyHit_ = false;

    // Fase (beatmap)
    bool stageMusicStarted_ = false;

    // Contagem regressiva
    std::chrono::steady_clock::time_point countdownStart_{};
    int countdownSeconds_ = 3;
    bool countdownFromPause_ = false;

    // ================= Helpers de input (multiplataforma) =================
    static bool isUpKey(int key) {
        return key == 2490368 || key == 65362 || key == 'W' || key == 'w';
    }
    static bool isDownKey(int key) {
        return key == 2621440 || key == 65364 || key == 'S' || key == 's';
    }
    static bool isConfirmKey(int key) {
        return key == 13 || key == 10 || key == 32;
    }
    static bool isBackKey(int key) {
        return key == 27;
    }
    static bool isBackspaceKey(int key) {
        return key == 8 || key == 127 || key == 65288;
    }

    // ================= Conversao de coordenadas (1280x720 <-> resolucao ativa) =================
    int mapBeatmapX(int x) const {
        double scaled = static_cast<double>(x) * frameWidth_ / kBeatmapRefWidth;
        return std::clamp(static_cast<int>(std::lround(scaled)), 0, std::max(0, frameWidth_ - 1));
    }

    int mapBeatmapY(int y) const {
        double scaled = static_cast<double>(y) * frameHeight_ / kBeatmapRefHeight;
        return std::clamp(static_cast<int>(std::lround(scaled)), 0, std::max(0, frameHeight_ - 1));
    }

    int toBeatmapX(int x) const {
        double scaled = static_cast<double>(x) * kBeatmapRefWidth / std::max(1, frameWidth_);
        return std::clamp(static_cast<int>(std::lround(scaled)), 0, kBeatmapRefWidth);
    }

    int toBeatmapY(int y) const {
        double scaled = static_cast<double>(y) * kBeatmapRefHeight / std::max(1, frameHeight_);
        return std::clamp(static_cast<int>(std::lround(scaled)), 0, kBeatmapRefHeight);
    }

    int scaledTargetRadius() const {
        double scale = std::min(static_cast<double>(frameWidth_) / kBeatmapRefWidth,
                                static_cast<double>(frameHeight_) / kBeatmapRefHeight);
        return std::clamp(static_cast<int>(std::lround(52.0 * scale)), 24, 64);
    }

    // ================= Utilitarios de desenho =================
    void drawCenteredText(cv::Mat& frame, const std::string& text, int y,
                          double scale, const cv::Scalar& color, int thickness) const {
        int baseline = 0;
        cv::Size textSize = cv::getTextSize(text, cv::FONT_HERSHEY_SIMPLEX, scale, thickness, &baseline);
        cv::Point textOrg((frame.cols - textSize.width) / 2, y + textSize.height / 2);
        cv::putText(frame, text, textOrg, cv::FONT_HERSHEY_SIMPLEX, scale, color, thickness, cv::LINE_AA);
    }

    void drawCenteredTextInRect(cv::Mat& frame, const std::string& text, int x, int w, int y,
                                double scale, const cv::Scalar& color, int thickness) const {
        int baseline = 0;
        cv::Size ts = cv::getTextSize(text, cv::FONT_HERSHEY_SIMPLEX, scale, thickness, &baseline);
        cv::Point org(x + (w - ts.width) / 2, y + ts.height / 2);
        cv::putText(frame, text, org, cv::FONT_HERSHEY_SIMPLEX, scale, color, thickness, cv::LINE_AA);
    }

    void drawMenuButton(cv::Mat& frame, const cv::Rect& rect, const std::string& text, bool active) const {
        cv::Scalar fill = active ? cv::Scalar(50, 175, 85) : cv::Scalar(35, 50, 75);
        cv::Scalar border = active ? cv::Scalar(130, 255, 150) : cv::Scalar(100, 135, 175);
        int borderThick = active ? 3 : 2;

        cv::rectangle(frame, rect, fill, -1, cv::LINE_AA);
        cv::rectangle(frame, rect, border, borderThick, cv::LINE_AA);

        double scale = 0.85;
        int baseline = 0;
        cv::Size ts = cv::getTextSize(text, cv::FONT_HERSHEY_SIMPLEX, scale, 2, &baseline);
        int maxTextW = std::max(20, rect.width - 24);
        if (ts.width > maxTextW) {
            scale *= static_cast<double>(maxTextW) / ts.width;
            ts = cv::getTextSize(text, cv::FONT_HERSHEY_SIMPLEX, scale, 2, &baseline);
        }

        cv::Point org(rect.x + (rect.width - ts.width) / 2,
                      rect.y + (rect.height + ts.height) / 2);
        cv::putText(frame, text, org, cv::FONT_HERSHEY_SIMPLEX, scale,
                    cv::Scalar(255, 255, 255), 2, cv::LINE_AA);
    }

    void dimBackground(cv::Mat& frame, double factor) const {
        cv::Mat overlay = cv::Mat::zeros(frame.size(), frame.type());
        cv::addWeighted(frame, 1.0 - factor, overlay, factor, 0, frame);
    }

    // ================= Audio de menu e previa =================
    void ensureMenuBgm() {
        if (!menuBgmActive_) {
            stagePreviewPlaying_ = false;
            if (sound_.loadMusic("background.mp3", true)) {
                sound_.playMusic();
            }
            menuBgmActive_ = true;
        }
    }

    void playStagePreview(const StageInfo& stage) {
        menuBgmActive_ = false;
        fs::path audioPath = fs::path("songs") / stage.id / "audio.mp3";
        if (sound_.loadMusic(audioPath.string(), false)) {
            sound_.playMusic();
            stagePreviewPlaying_ = true;
        } else {
            stagePreviewPlaying_ = false;
        }
    }

    void stopStagePreview() {
        if (stagePreviewPlaying_) {
            sound_.stopMusic();
            stagePreviewPlaying_ = false;
        }
    }

    // ================= Fase / Beatmap =================
    static std::string trim(const std::string& s) {
        size_t a = s.find_first_not_of(" \t\r\n");
        if (a == std::string::npos) return "";
        size_t b = s.find_last_not_of(" \t\r\n");
        return s.substr(a, b - a + 1);
    }

    static std::string toLower(std::string s) {
        std::transform(s.begin(), s.end(), s.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return s;
    }

    void parseInfoTxt(const fs::path& path, StageInfo& stage) {
        std::ifstream file(path);
        if (!file.is_open()) return;
        std::string line;
        while (std::getline(file, line)) {
            line = trim(line);
            if (line.empty() || line[0] == '#') continue;
            size_t eq = line.find('=');
            if (eq == std::string::npos) continue;
            std::string key = toLower(trim(line.substr(0, eq)));
            std::string val = trim(line.substr(eq + 1));
            if (key == "title" || key == "titulo") stage.title = val;
            else if (key == "artist" || key == "artista") stage.artist = val;
            else if (key == "difficulty" || key == "dificuldade") stage.difficulty = val;
        }
    }

    void parseBeatmapCsv(const fs::path& path, std::vector<BeatmapNote>& out) {
        out.clear();
        std::ifstream file(path);
        if (!file.is_open()) return;
        std::string line;
        bool headerSkipped = false;
        while (std::getline(file, line)) {
            line = trim(line);
            if (line.empty() || line[0] == '#') continue;
            if (!headerSkipped) {
                std::string lower = toLower(line);
                headerSkipped = true;
                if (lower.find("tempo") != std::string::npos || lower.find("x,y") != std::string::npos) {
                    continue;
                }
            }
            std::stringstream ss(line);
            std::string t, x, y, d;
            if (std::getline(ss, t, ',') && std::getline(ss, x, ',') &&
                std::getline(ss, y, ',') && std::getline(ss, d)) {
                try {
                    BeatmapNote note;
                    note.tempoMs = std::stoi(trim(t));
                    note.x = std::stoi(trim(x));
                    note.y = std::stoi(trim(y));
                    note.duracaoMs = std::stoi(trim(d));
                    if (note.tempoMs >= 0 && note.duracaoMs > 0) {
                        out.push_back(note);
                    }
                } catch (...) { }
            }
        }
        std::sort(out.begin(), out.end(),
                  [](const BeatmapNote& a, const BeatmapNote& b) { return a.tempoMs < b.tempoMs; });
    }

    void loadStages() {
        stages_.clear();
        fs::path songsDir = "songs";
        if (!fs::exists(songsDir) || !fs::is_directory(songsDir)) {
            stageSelectSelected_ = 0;
            return;
        }
        std::vector<fs::path> folders;
        for (const auto& entry : fs::directory_iterator(songsDir)) {
            if (entry.is_directory()) folders.push_back(entry.path());
        }
        std::sort(folders.begin(), folders.end(),
                  [](const fs::path& a, const fs::path& b) {
                      return a.filename().string() < b.filename().string();
                  });
        for (const auto& folder : folders) {
            fs::path audioPath = folder / "audio.mp3";
            if (!fs::exists(audioPath)) continue;
            StageInfo stage;
            stage.id = folder.filename().string();
            stage.bestScore = scoreManager_.getBestScore(stage.id);
            stage.bestRank = scoreManager_.getBestRank(stage.id);
            fs::path infoPath = folder / "info.txt";
            fs::path beatmapPath = folder / "beatmap.csv";
            if (fs::exists(infoPath)) parseInfoTxt(infoPath, stage);
            if (stage.title.empty()) stage.title = stage.id;
            if (stage.artist.empty()) stage.artist = "Desconhecido";
            if (stage.difficulty.empty()) stage.difficulty = "Medio";
            if (fs::exists(beatmapPath)) parseBeatmapCsv(beatmapPath, stage.notes);
            stages_.push_back(stage);
        }

        if (stages_.empty()) {
            stageSelectSelected_ = 0;
        } else {
            stageSelectSelected_ = std::clamp(stageSelectSelected_, 0, static_cast<int>(stages_.size()) - 1);
        }
    }

    void enterStageSelect(const std::string& preferredStageId = "") {
        gameState_ = GameState::STAGE_SELECT;
        if (stages_.empty()) {
            stageSelectSelected_ = 0;
            stopStagePreview();
            return;
        }
        if (!preferredStageId.empty()) {
            for (size_t i = 0; i < stages_.size(); ++i) {
                if (stages_[i].id == preferredStageId) {
                    stageSelectSelected_ = static_cast<int>(i);
                    break;
                }
            }
        }
        stageSelectSelected_ = std::clamp(stageSelectSelected_, 0, static_cast<int>(stages_.size()) - 1);
        playStagePreview(stages_[stageSelectSelected_]);
    }

    // ================= Pontuacao =================
    int scoreForCombo(int combo) const {
        return static_cast<int>(std::lround(100.0 * (1.0 + (combo / 50.0))));
    }

    int computeMaxPossibleScore(int noteCount) const {
        int total = 0;
        for (int c = 1; c <= noteCount; ++c) total += scoreForCombo(c);
        return total;
    }

    std::string computeRank(int score, int maxPossible) const {
        if (maxPossible <= 0) return "D";
        double ratio = static_cast<double>(score) / maxPossible;
        if (ratio >= 0.95) return "S";
        if (ratio >= 0.85) return "A";
        if (ratio >= 0.70) return "B";
        if (ratio >= 0.50) return "C";
        return "D";
    }

    // ================= Tutorial: velocidade por acertos =================
    void updateTutorialSpeed() {
        if (hits_ < 5) tutorialBeatInterval_ = TUTORIAL_SLOW_SEC;
        else if (hits_ < 15) tutorialBeatInterval_ = TUTORIAL_NORMAL_SEC;
        else tutorialBeatInterval_ = TUTORIAL_FAST_SEC;
    }

    std::string tutorialSpeedName() const {
        if (tutorialBeatInterval_ == TUTORIAL_SLOW_SEC) return "Lento";
        if (tutorialBeatInterval_ == TUTORIAL_NORMAL_SEC) return "Normal";
        return "Rapido";
    }

    // ================= Acerto binario (tutorial) =================
    void tryHitTarget(Target& target) {
        if (tracker_.isDetected() && pulseActive_ && !pulseAlreadyHit_) {
            if (target.isVisible() && target.contains(tracker_.getPosition())) {
                target.markHit();
                pulseAlreadyHit_ = true;
                score_ += scoreForCombo(++combo_);
                maxCombo_ = std::max(maxCombo_, combo_);
                hits_++;
                updateTutorialSpeed();
                sound_.playPop();
                std::cout << "Acerto! Pontuacao: " << score_ << " Combo: " << combo_ << std::endl;
            }
        }
    }

    // ================= Inicializacao de alvos (tutorial) =================
    void initTutorialTargets(int count) {
        targets_.clear();
        targets_.reserve(count);
        int r = scaledTargetRadius();
        for (int i = 0; i < count; ++i) targets_.emplace_back(i, r);
        for (auto& t : targets_) {
            t.resetState(true);
            t.reposition(frameWidth_, frameHeight_, targets_);
        }
    }

    // ================= Inicializacao de alvos (fase) =================
    void initStageTargets() {
        targets_.clear();
        const auto& notes = stages_[stageSelectSelected_].notes;
        targets_.reserve(notes.size());
        int r = scaledTargetRadius();
        for (size_t i = 0; i < notes.size(); ++i) {
            Target t(static_cast<int>(i), r);
            t.setBeatmapData(notes[i].tempoMs,
                             mapBeatmapX(notes[i].x),
                             mapBeatmapY(notes[i].y),
                             notes[i].duracaoMs);
            targets_.push_back(std::move(t));
        }
    }

    // ================= Atualizacao de alvos de fase (beatmap) =================
    void activateStageTargets(double currentTimeMs) {
        for (auto& target : targets_) {
            if (target.isCompleted()) continue;
            int appearTime = target.getTempoMs() - target.getDuracaoMs();
            if (currentTimeMs >= appearTime && currentTimeMs <= target.getTempoMs() + kStageLateWindowMs) {
                target.setVisible(true);
            }
        }
    }

    void checkStageHits(double currentTimeMs) {
        if (!tracker_.isDetected()) return;
        const cv::Point pointer = tracker_.getPosition();

        for (auto& target : targets_) {
            if (target.isCompleted() || !target.isVisible()) continue;

            double earlyStart = target.getTempoMs() - target.getDuracaoMs() * hitWindowRatio_;
            double lateEnd = target.getTempoMs() + kStageLateWindowMs;

            if (currentTimeMs >= earlyStart && currentTimeMs <= lateEnd && target.contains(pointer)) {
                target.markHit();
                score_ += scoreForCombo(++combo_);
                maxCombo_ = std::max(maxCombo_, combo_);
                hits_++;
                sound_.playPop();
                std::cout << "Acerto na fase! Pontuacao: " << score_ << " Combo: " << combo_ << std::endl;
                break;
            }
        }
    }

    void expireStageTargets(double currentTimeMs) {
        for (auto& target : targets_) {
            if (target.isCompleted()) continue;
            if (currentTimeMs > target.getTempoMs() + kStageLateWindowMs) {
                target.markMissed();
                misses_++;
                combo_ = 0;
                score_ = std::max(0, score_ - kMissPenalty);
                std::cout << "Miss! Pontuacao: " << score_ << " Erros: " << misses_ << std::endl;
            }
        }
    }

    // ================= Navegacao de menus =================
    void nextMainMenu() {
        mainMenuSelected_ = (mainMenuSelected_ + 1) % static_cast<int>(mainMenuItems_.size());
    }
    void prevMainMenu() {
        mainMenuSelected_ = (mainMenuSelected_ - 1 + static_cast<int>(mainMenuItems_.size())) %
                            static_cast<int>(mainMenuItems_.size());
    }

    // ================= Iniciar jogo =================
    void startStage() {
        if (stages_.empty()) return;
        stageSelectSelected_ = std::clamp(stageSelectSelected_, 0, static_cast<int>(stages_.size()) - 1);

        const auto& stage = stages_[stageSelectSelected_];
        fs::path audioPath = fs::path("songs") / stage.id / "audio.mp3";
        stopStagePreview();
        menuBgmActive_ = false;

        if (!sound_.loadMusic(audioPath.string(), false)) {
            std::cerr << "[Erro] Nao foi possivel carregar o audio da fase: " << audioPath << std::endl;
            return;
        }

        gameMode_ = GameMode::STAGE;
        gameState_ = GameState::COUNTDOWN;
        countdownStart_ = std::chrono::steady_clock::now();
        countdownSeconds_ = 3;
        countdownFromPause_ = false;
        score_ = 0;
        combo_ = 0;
        maxCombo_ = 0;
        hits_ = 0;
        misses_ = 0;
        pulseAlreadyHit_ = false;
        pulseActive_ = false;
        currentBeatFraction_ = 0.0;
        stageMusicStarted_ = false;
        initStageTargets();
    }

    void startTutorial() {
        stopStagePreview();
        menuBgmActive_ = false;

        gameMode_ = GameMode::TUTORIAL;
        gameState_ = GameState::COUNTDOWN;
        countdownStart_ = std::chrono::steady_clock::now();
        countdownSeconds_ = 3;
        countdownFromPause_ = false;
        score_ = 0;
        combo_ = 0;
        maxCombo_ = 0;
        hits_ = 0;
        misses_ = 0;
        activeTargetIndex_ = 0;
        pulseAlreadyHit_ = false;
        pulseActive_ = false;
        currentBeatFraction_ = 0.0;
        tutorialBeatElapsed_ = 0.0;
        tutorialBeatInterval_ = TUTORIAL_SLOW_SEC;
        initTutorialTargets(tutorialTargetCount_);
        sound_.loadMusic("background.mp3", true);
    }

    void resumeFromPause() {
        gameState_ = GameState::COUNTDOWN;
        countdownStart_ = std::chrono::steady_clock::now();
        countdownSeconds_ = 3;
        countdownFromPause_ = true;
    }

    // ================= Countdown =================
    void updateCountdown() {
        auto now = std::chrono::steady_clock::now();
        double elapsed = std::chrono::duration<double>(now - countdownStart_).count();
        int secondsRemaining = 3 - static_cast<int>(elapsed);
        if (secondsRemaining <= 0) {
            countdownSeconds_ = 0;
            gameState_ = GameState::PLAYING;
            if (countdownFromPause_) {
                sound_.resumeMusic();
            } else {
                stageMusicStarted_ = true;
                sound_.playMusic();
            }
            countdownFromPause_ = false;
        } else {
            countdownSeconds_ = secondsRemaining;
        }
    }

    void renderCountdown(cv::Mat& frame) {
        dimBackground(frame, 0.60);
        std::string number = std::to_string(std::max(1, countdownSeconds_));
        drawCenteredText(frame, number, frame.rows / 2, 5.0, cv::Scalar(255, 255, 255), 7);
        drawCenteredText(frame, number, frame.rows / 2, 5.0, cv::Scalar(20, 20, 25), 4);
    }

public:
    // ================= Construtor / Destrutor =================
    RhythmGame(int cameraIndex = 0, int targetWidth = 1280, int targetHeight = 720, int numTargets = 4)
        : cap_(cameraIndex),
          windowName_("OsuCV - 720p"),
          frameWidth_(targetWidth),
          frameHeight_(targetHeight),
          tutorialTargetCount_(std::max(1, numTargets)),
          tracker_(600.0) {

        if (!cap_.isOpened()) {
            throw std::runtime_error("Falha ao inicializar a webcam no indice " + std::to_string(cameraIndex) + ".");
        }

        cap_.set(cv::CAP_PROP_FRAME_WIDTH, targetWidth);
        cap_.set(cv::CAP_PROP_FRAME_HEIGHT, targetHeight);

        cv::namedWindow(windowName_, cv::WINDOW_AUTOSIZE);

        cv::Mat firstFrame;
        cap_ >> firstFrame;
        if (firstFrame.empty()) {
            throw std::runtime_error("A webcam abriu, mas retornou um frame inicial vazio.");
        }

        frameWidth_ = firstFrame.cols;
        frameHeight_ = firstFrame.rows;
        std::cout << "Resolucao ativa: " << frameWidth_ << "x" << frameHeight_ << std::endl;

        cv::imshow(windowName_, firstFrame);
        cv::waitKey(1);

        initTutorialTargets(tutorialTargetCount_);

        mainMenuItems_ = {
            {"JOGAR", "Vai para o seletor de fases"},
            {"TUTORIAL", "Modo de treino com alvos aleatorios"},
            {"GRAVADOR DE BEATMAP", "Cria beatmap.csv com o mouse"},
            {"SAIR", "Encerra o programa"}
        };

        pauseItems_ = {
            {"CONTINUAR"},
            {"REINICIAR"},
            {"SAIR"}
        };

        resultItems_ = {
            {"Jogar Novamente"},
            {"Voltar ao Seletor"}
        };

        sound_.init("bolha.mp3", "background.mp3");
        sound_.playMusic();
        menuBgmActive_ = true;

        scoreManager_.load("scores.csv");
        loadStages();
    }

    ~RhythmGame() {
        sound_.shutdown();
        if (cap_.isOpened()) cap_.release();
        cv::destroyAllWindows();
    }

    RhythmGame(const RhythmGame&) = delete;
    RhythmGame& operator=(const RhythmGame&) = delete;

    // ================= Renderizacao: HUD =================
    void renderHUD(cv::Mat& frame) const {
        const cv::Scalar darkInk(20, 20, 25);
        const cv::Scalar lightInk(255, 255, 255);
        std::string text;
        if (gameMode_ == GameMode::TUTORIAL) {
            text = "Pontos: " + std::to_string(score_) +
                   "   Combo: " + std::to_string(combo_) +
                   "   Erros: " + std::to_string(misses_) +
                   "   Velocidade: " + tutorialSpeedName();
        } else {
            int maxPossible = computeMaxPossibleScore(
                static_cast<int>(stages_[stageSelectSelected_].notes.size()));
            text = "Pontos: " + std::to_string(score_) +
                   "   Combo: " + std::to_string(combo_) +
                   "   Erros: " + std::to_string(misses_) +
                   "   Max: " + std::to_string(maxPossible);
        }

        double hudScale = std::clamp(frame.cols / 1280.0 * 0.85, 0.55, 0.9);
        cv::putText(frame, text, cv::Point(25, 45), cv::FONT_HERSHEY_SIMPLEX, hudScale,
                    darkInk, 5, cv::LINE_AA);
        cv::putText(frame, text, cv::Point(25, 45), cv::FONT_HERSHEY_SIMPLEX, hudScale,
                    lightInk, 2, cv::LINE_AA);

        std::string footer = "[M] Mudo   [ESC/P] Pausar";
        cv::putText(frame, footer, cv::Point(25, frame.rows - 22),
                    cv::FONT_HERSHEY_SIMPLEX, 0.6, darkInk, 4, cv::LINE_AA);
        cv::putText(frame, footer, cv::Point(25, frame.rows - 22),
                    cv::FONT_HERSHEY_SIMPLEX, 0.6, lightInk, 1, cv::LINE_AA);
    }

    // ================= Renderizacao: jogo =================
    void renderPlaying(cv::Mat& frame) {
        if (gameMode_ == GameMode::TUTORIAL) {
            if (targets_.size() > 1) {
                int nextIdx = (activeTargetIndex_ + 1) % static_cast<int>(targets_.size());
                if (targets_[activeTargetIndex_].isVisible() && targets_[nextIdx].isVisible()) {
                    cv::line(frame, targets_[activeTargetIndex_].getCenter(),
                             targets_[nextIdx].getCenter(), cv::Scalar(60, 60, 70), 2, cv::LINE_AA);
                }
            }
            for (size_t i = 0; i < targets_.size(); ++i) {
                bool isCurrent = (static_cast<int>(i) == activeTargetIndex_);
                targets_[i].draw(frame, isCurrent, pulseActive_, currentBeatFraction_);
            }
        } else {
            double currentTimeMs = sound_.getMusicTimeMs();
            for (auto& target : targets_) {
                if (target.isCompleted() || !target.isVisible()) continue;
                int appearTime = target.getTempoMs() - target.getDuracaoMs();
                double fraction = (currentTimeMs - appearTime) / static_cast<double>(target.getDuracaoMs());
                if (fraction < 0.0) continue;
                bool inWindow = currentTimeMs >= (target.getTempoMs() - target.getDuracaoMs() * hitWindowRatio_) &&
                                currentTimeMs <= (target.getTempoMs() + kStageLateWindowMs);
                target.draw(frame, true, inWindow, std::clamp(fraction, 0.0, 1.0));
            }
        }
        tracker_.draw(frame);
        renderHUD(frame);
    }

    // ================= Atualizacao: tutorial =================
    void updateTutorial(double dt) {
        if (targets_.empty()) return;

        tutorialBeatElapsed_ += std::clamp(dt, 0.0, 0.1);
        currentBeatFraction_ = std::clamp(tutorialBeatElapsed_ / tutorialBeatInterval_, 0.0, 1.0);
        pulseActive_ = (currentBeatFraction_ >= (1.0 - hitWindowRatio_));

        tryHitTarget(targets_[activeTargetIndex_]);

        if (tutorialBeatElapsed_ >= tutorialBeatInterval_) {
            if (!pulseAlreadyHit_) {
                misses_++;
                combo_ = 0;
                score_ = std::max(0, score_ - kMissPenalty);
                std::cout << "Tempo esgotado! Pontuacao: " << score_
                          << " Erros: " << misses_ << std::endl;
            }

            // Reposiciona o alvo concluido/perdido mantendo todos visiveis para a linha guia.
            targets_[activeTargetIndex_].setVisible(false);
            targets_[activeTargetIndex_].reposition(frameWidth_, frameHeight_, targets_);
            targets_[activeTargetIndex_].resetState(true);

            activeTargetIndex_ = (activeTargetIndex_ + 1) % static_cast<int>(targets_.size());
            pulseAlreadyHit_ = false;
            tutorialBeatElapsed_ = 0.0;
            currentBeatFraction_ = 0.0;
            pulseActive_ = false;
        }
    }

    // ================= Atualizacao: fase =================
    void updateStage() {
        if (!stageMusicStarted_) return;
        double currentTimeMs = sound_.getMusicTimeMs();
        activateStageTargets(currentTimeMs);
        checkStageHits(currentTimeMs);
        expireStageTargets(currentTimeMs);
        if (sound_.isMusicFinished()) {
            showResults();
        }
    }

    void showResults() {
        gameState_ = GameState::RESULTS;
        resultItems_.clear();
        resultItems_.push_back({"Jogar Novamente"});
        resultItems_.push_back({"Voltar ao Seletor"});
        resultSelected_ = 0;

        // Persistencia de recorde: atualiza em disco e em memoria se o novo score for maior.
        StageInfo& stage = stages_[stageSelectSelected_];
        std::string rank = computeRank(score_, computeMaxPossibleScore(static_cast<int>(stage.notes.size())));
        if (scoreManager_.update(stage.id, score_, rank)) {
            stage.bestScore = score_;
            stage.bestRank = rank;
            scoreManager_.save();
            std::cout << "[ScoreManager] Novo recorde para a fase '" << stage.id
                      << "': " << score_ << " (" << rank << ")" << std::endl;
        }
    }

    // ================= Renderizacao: menus =================
    void renderStageSelect(cv::Mat& frame) {
        dimBackground(frame, 0.55);
        drawCenteredText(frame, "SELECIONAR FASE", 48, 1.5, cv::Scalar(255, 255, 255), 3);
        tracker_.draw(frame);

        if (stages_.empty()) {
            drawCenteredText(frame, "Nenhuma fase encontrada em songs/", frame.rows / 2 - 20, 0.9,
                             cv::Scalar(100, 120, 255), 2);
            drawCenteredText(frame, "Estrutura esperada:", frame.rows / 2 + 25, 0.7,
                             cv::Scalar(220, 220, 220), 1);
            drawCenteredText(frame, "songs/<id>/audio.mp3, info.txt, beatmap.csv", frame.rows / 2 + 55, 0.65,
                             cv::Scalar(220, 220, 220), 1);
            drawCenteredText(frame, "[ESC] Voltar", frame.rows - 35, 0.7, cv::Scalar(220, 220, 220), 1);
            return;
        }

        int marginX = std::max(24, frame.cols / 20);
        int gap = 24;
        int topY = 100;
        int availH = std::max(200, frame.rows - topY - 60);
        int listW = std::max(240, (frame.cols - 2 * marginX - gap) * 52 / 100);
        int panelX = marginX + listW + gap;
        int panelW = std::max(180, frame.cols - panelX - marginX);

        int visible = std::min(kStageSelectVisibleRows, std::max(1, availH / 56));
        int rowH = std::min(60, availH / visible);

        int maxStart = std::max(0, static_cast<int>(stages_.size()) - visible);
        int start = std::clamp(stageSelectSelected_ - visible / 2, 0, maxStart);

        for (int i = 0; i < visible && (start + i) < static_cast<int>(stages_.size()); ++i) {
            int idx = start + i;
            bool active = (idx == stageSelectSelected_);
            cv::Scalar bg = active ? cv::Scalar(60, 100, 140) : cv::Scalar(30, 40, 55);
            cv::Scalar border = active ? cv::Scalar(100, 180, 255) : cv::Scalar(80, 100, 120);
            int ry = topY + i * rowH;
            cv::rectangle(frame, cv::Rect(marginX, ry, listW, rowH - 6), bg, -1, cv::LINE_AA);
            cv::rectangle(frame, cv::Rect(marginX, ry, listW, rowH - 6), border, 2, cv::LINE_AA);
            cv::putText(frame, stages_[idx].title, cv::Point(marginX + 14, ry + rowH / 2 - 2),
                        cv::FONT_HERSHEY_SIMPLEX, 0.7, cv::Scalar(255, 255, 255), 2, cv::LINE_AA);
            cv::putText(frame, stages_[idx].artist + "  [" + stages_[idx].difficulty + "]",
                        cv::Point(marginX + 14, ry + rowH - 12),
                        cv::FONT_HERSHEY_SIMPLEX, 0.48, cv::Scalar(200, 200, 200), 1, cv::LINE_AA);
        }

        const StageInfo& sel = stages_[stageSelectSelected_];
        int panelH = std::min(300, availH);
        cv::rectangle(frame, cv::Rect(panelX, topY, panelW, panelH), cv::Scalar(25, 35, 50), -1, cv::LINE_AA);
        cv::rectangle(frame, cv::Rect(panelX, topY, panelW, panelH), cv::Scalar(100, 140, 180), 2, cv::LINE_AA);

        int py = topY + 38;
        drawCenteredTextInRect(frame, sel.title, panelX, panelW, py, 0.9, cv::Scalar(255, 255, 255), 2);
        py += 44;
        cv::putText(frame, "Artista: " + sel.artist, cv::Point(panelX + 16, py), cv::FONT_HERSHEY_SIMPLEX, 0.6,
                    cv::Scalar(220, 220, 220), 1, cv::LINE_AA);
        py += 32;
        cv::putText(frame, "Dificuldade: " + sel.difficulty, cv::Point(panelX + 16, py), cv::FONT_HERSHEY_SIMPLEX, 0.6,
                    cv::Scalar(220, 220, 220), 1, cv::LINE_AA);
        py += 32;
        cv::putText(frame, "Alvos: " + std::to_string(sel.notes.size()), cv::Point(panelX + 16, py), cv::FONT_HERSHEY_SIMPLEX, 0.6,
                    cv::Scalar(220, 220, 220), 1, cv::LINE_AA);
        py += 32;
        cv::putText(frame, "Recorde: " + std::to_string(sel.bestScore) + "  [" + sel.bestRank + "]",
                    cv::Point(panelX + 16, py), cv::FONT_HERSHEY_SIMPLEX, 0.6,
                    cv::Scalar(220, 220, 220), 1, cv::LINE_AA);

        drawCenteredText(frame, "[Setas/W-S] Navegar   [Enter/Espaco] Jogar   [ESC] Voltar",
                         frame.rows - 28, 0.65, cv::Scalar(220, 220, 220), 1);
    }

    void renderMainMenu(cv::Mat& frame) {
        dimBackground(frame, 0.50);
        drawCenteredText(frame, "OsuCV", 85, 2.3, cv::Scalar(255, 255, 255), 5);
        drawCenteredText(frame, "OsuCV", 85, 2.3, cv::Scalar(20, 20, 25), 2);

        if (tracker_.isDetected()) {
            cv::putText(frame, "Objeto vermelho detectado", cv::Point(25, 38),
                        cv::FONT_HERSHEY_SIMPLEX, 0.75, cv::Scalar(0, 255, 0), 2, cv::LINE_AA);
        } else {
            cv::putText(frame, "Aproxime um objeto vermelho", cv::Point(25, 38),
                        cv::FONT_HERSHEY_SIMPLEX, 0.75, cv::Scalar(0, 255, 255), 2, cv::LINE_AA);
        }
        tracker_.draw(frame);

        int btnW = std::min(440, frame.cols - 80);
        int btnH = std::min(56, std::max(38, (frame.rows - 260) / static_cast<int>(mainMenuItems_.size()) - 12));
        int gap = 14;
        int totalH = static_cast<int>(mainMenuItems_.size()) * btnH +
                     (static_cast<int>(mainMenuItems_.size()) - 1) * gap;
        int startY = std::max(145, (frame.rows - totalH) / 2 + 10);
        int btnX = (frame.cols - btnW) / 2;

        for (size_t i = 0; i < mainMenuItems_.size(); ++i) {
            bool active = (i == static_cast<size_t>(mainMenuSelected_));
            cv::Rect rect(btnX, startY + static_cast<int>(i) * (btnH + gap), btnW, btnH);
            drawMenuButton(frame, rect, mainMenuItems_[i].text, active);
        }

        if (mainMenuSelected_ >= 0 && mainMenuSelected_ < static_cast<int>(mainMenuItems_.size())) {
            drawCenteredText(frame, mainMenuItems_[mainMenuSelected_].hint,
                             frame.rows - 70, 0.65, cv::Scalar(180, 230, 255), 1);
        }

        drawCenteredText(frame, "[Setas/W-S] Navegar   [Enter/Espaco] Confirmar   [M] Mudo   [ESC] Sair",
                         frame.rows - 32, 0.65, cv::Scalar(220, 220, 220), 2);
    }

    void renderPaused(cv::Mat& frame) {
        dimBackground(frame, 0.65);
        drawCenteredText(frame, "PAUSADO", 110, 2.0, cv::Scalar(255, 255, 255), 4);
        tracker_.draw(frame);

        int btnW = std::min(360, frame.cols - 80);
        int btnH = 54;
        int gap = 16;
        int totalH = static_cast<int>(pauseItems_.size()) * btnH +
                     (static_cast<int>(pauseItems_.size()) - 1) * gap;
        int startY = std::max(170, (frame.rows - totalH) / 2);
        int btnX = (frame.cols - btnW) / 2;

        for (size_t i = 0; i < pauseItems_.size(); ++i) {
            bool active = (i == static_cast<size_t>(pauseSelected_));
            cv::Rect rect(btnX, startY + static_cast<int>(i) * (btnH + gap), btnW, btnH);
            drawMenuButton(frame, rect, pauseItems_[i].text, active);
        }

        drawCenteredText(frame, "[Setas/W-S] Navegar   [Enter/Espaco] Confirmar   [ESC/P] Continuar",
                         frame.rows - 32, 0.65, cv::Scalar(220, 220, 220), 2);
    }

    void renderResults(cv::Mat& frame) {
        dimBackground(frame, 0.65);
        drawCenteredText(frame, "RESULTADOS", 62, 1.9, cv::Scalar(255, 255, 255), 4);

        const StageInfo& stage = stages_[stageSelectSelected_];
        int totalNotes = static_cast<int>(stage.notes.size());
        int maxPossible = computeMaxPossibleScore(totalNotes);
        std::string rank = computeRank(score_, maxPossible);
        double accuracy = (totalNotes > 0)
                              ? (static_cast<double>(hits_) / totalNotes) * 100.0
                              : 0.0;

        int leftX = std::max(40, frame.cols / 16);
        int cy = 135;
        int step = std::min(38, std::max(26, (frame.rows - 210) / 8));
        double statScale = std::clamp(frame.rows / 720.0 * 0.85, 0.6, 0.85);

        cv::putText(frame, "Fase: " + stage.title, cv::Point(leftX, cy), cv::FONT_HERSHEY_SIMPLEX, statScale,
                    cv::Scalar(255, 255, 255), 2, cv::LINE_AA); cy += step;
        cv::putText(frame, "Pontuacao: " + std::to_string(score_) + " / " + std::to_string(maxPossible),
                    cv::Point(leftX, cy), cv::FONT_HERSHEY_SIMPLEX, statScale,
                    cv::Scalar(255, 255, 255), 2, cv::LINE_AA); cy += step;
        cv::putText(frame, "Combo maximo: " + std::to_string(maxCombo_), cv::Point(leftX, cy),
                    cv::FONT_HERSHEY_SIMPLEX, statScale, cv::Scalar(255, 255, 255), 2, cv::LINE_AA); cy += step;
        cv::putText(frame, "Acertos: " + std::to_string(hits_), cv::Point(leftX, cy),
                    cv::FONT_HERSHEY_SIMPLEX, statScale, cv::Scalar(80, 255, 80), 2, cv::LINE_AA); cy += step;
        cv::putText(frame, "Erros: " + std::to_string(misses_), cv::Point(leftX, cy),
                    cv::FONT_HERSHEY_SIMPLEX, statScale, cv::Scalar(80, 80, 255), 2, cv::LINE_AA); cy += step;
        cv::putText(frame, "Precisao: " + std::to_string(static_cast<int>(std::lround(accuracy))) + "%",
                    cv::Point(leftX, cy), cv::FONT_HERSHEY_SIMPLEX, statScale,
                    cv::Scalar(255, 255, 255), 2, cv::LINE_AA); cy += step + 8;
        cv::putText(frame, "Rank: " + rank, cv::Point(leftX, cy), cv::FONT_HERSHEY_SIMPLEX, statScale * 1.4,
                    cv::Scalar(0, 215, 255), 3, cv::LINE_AA);

        int btnW = std::min(340, frame.cols / 2 - 40);
        int btnH = 54;
        int gap = 18;
        int btnX = frame.cols - btnW - std::max(40, frame.cols / 16);
        int startY = frame.rows / 2 - btnH - gap / 2;

        for (size_t i = 0; i < resultItems_.size(); ++i) {
            bool active = (i == static_cast<size_t>(resultSelected_));
            cv::Rect rect(btnX, startY + static_cast<int>(i) * (btnH + gap), btnW, btnH);
            drawMenuButton(frame, rect, resultItems_[i].text, active);
        }

        tracker_.draw(frame);
        drawCenteredText(frame, "[Setas/W-S] Navegar   [Enter/Espaco] Confirmar   [ESC] Voltar",
                         frame.rows - 28, 0.65, cv::Scalar(220, 220, 220), 2);
    }

    // ================= Gravador de Beatmap =================
    static void onRecorderMouse(int event, int x, int y, int /*flags*/, void* userdata) {
        if (event != cv::EVENT_LBUTTONDOWN || !userdata) return;
        RhythmGame* self = static_cast<RhythmGame*>(userdata);
        self->addRecorderNote(x, y);
    }

    void addRecorderNote(int x, int y) {
        if (!recorderActive_ || recorderPaused_) return;
        double currentTimeMs = sound_.getMusicTimeMs();

        BeatmapNote note;
        note.tempoMs = std::max(0, static_cast<int>(std::lround(currentTimeMs)));
        note.x = toBeatmapX(x);
        note.y = toBeatmapY(y);
        note.duracaoMs = recorderDurationMs_;
        recorderNotes_.push_back(note);

        recorderFlashPos_ = cv::Point(x, y);
        recorderFlashTime_ = std::chrono::steady_clock::now();
        recorderHasFlash_ = true;

        sound_.playPop();
    }

    void renderRecorder(cv::Mat& frame) {
        for (const auto& note : recorderNotes_) {
            cv::Point pt(mapBeatmapX(note.x), mapBeatmapY(note.y));
            cv::circle(frame, pt, 22, cv::Scalar(0, 200, 255), 2, cv::LINE_AA);
            cv::circle(frame, pt, 6, cv::Scalar(0, 200, 255), -1, cv::LINE_AA);
        }

        if (recorderHasFlash_) {
            double msSinceClick = std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - recorderFlashTime_).count();
            if (msSinceClick < 180.0) {
                cv::circle(frame, recorderFlashPos_, 30, cv::Scalar(0, 255, 0), 3, cv::LINE_AA);
            } else {
                recorderHasFlash_ = false;
            }
        }

        std::string status = recorderPaused_ ? " [PAUSADO]" : "";
        int currentMs = static_cast<int>(std::lround(sound_.getMusicTimeMs()));

        cv::putText(frame, "GRAVADOR DE BEATMAP" + status, cv::Point(25, 40),
                    cv::FONT_HERSHEY_SIMPLEX, 0.95, cv::Scalar(255, 255, 255), 2, cv::LINE_AA);
        cv::putText(frame, "Fase: " + recorderStageId_ + "   Tempo: " + std::to_string(currentMs) + " ms",
                    cv::Point(25, 72), cv::FONT_HERSHEY_SIMPLEX, 0.65, cv::Scalar(220, 220, 220), 1, cv::LINE_AA);
        cv::putText(frame, "Duracao: " + std::to_string(recorderDurationMs_) + " ms   Notas: " +
                    std::to_string(recorderNotes_.size()),
                    cv::Point(25, 102), cv::FONT_HERSHEY_SIMPLEX, 0.65, cv::Scalar(220, 220, 220), 1, cv::LINE_AA);
        cv::putText(frame, "1/2/3 Duracao | +/- Ajusta | Espaco Pausa | Z/Backspace Desfaz | S Salva | ESC Cancela",
                    cv::Point(25, frame.rows - 30), cv::FONT_HERSHEY_SIMPLEX, 0.52,
                    cv::Scalar(220, 220, 220), 1, cv::LINE_AA);
    }

    void saveRecorderBeatmap() {
        if (recorderNotes_.empty()) {
            std::cout << "[Recorder] Nenhuma nota gravada; beatmap.csv nao foi alterado." << std::endl;
            return;
        }
        std::sort(recorderNotes_.begin(), recorderNotes_.end(),
                  [](const BeatmapNote& a, const BeatmapNote& b) { return a.tempoMs < b.tempoMs; });

        fs::path dir = fs::path("songs") / recorderStageId_;
        fs::path path = dir / "beatmap.csv";
        std::ofstream file(path);
        if (!file.is_open()) {
            std::cerr << "[Recorder] Nao foi possivel salvar " << path << std::endl;
            return;
        }
        file << "tempo_ms,x,y,duracao_ms\n";
        for (const auto& n : recorderNotes_) {
            file << n.tempoMs << "," << n.x << "," << n.y << "," << n.duracaoMs << "\n";
        }
        std::cout << "[Recorder] Beatmap salvo em " << path << " (" << recorderNotes_.size() << " notas)" << std::endl;
        loadStages();
    }

    void stopRecorder(GameState nextState, const std::string& preferredStageId = "") {
        sound_.stopMusic();
        cv::setMouseCallback(windowName_, nullptr, nullptr);
        recorderActive_ = false;
        recorderPaused_ = false;
        recorderHasFlash_ = false;

        if (nextState == GameState::STAGE_SELECT) {
            enterStageSelect(preferredStageId);
        } else {
            gameState_ = nextState;
        }
    }

    // ================= Loop principal =================
    void run() {
        auto lastFrameTime = std::chrono::steady_clock::now();
        cv::Mat frame;

        while (true) {
            auto now = std::chrono::steady_clock::now();
            double dt = std::chrono::duration<double>(now - lastFrameTime).count();
            lastFrameTime = now;

            cap_ >> frame;
            if (frame.empty()) {
                throw std::runtime_error("Perda de conexao com a webcam: frame vazio recebido durante o jogo.");
            }

            cv::flip(frame, frame, 1);

            tracker_.update(frame);

            int key = cv::waitKeyEx(1);

            if (key == 'm' || key == 'M') {
                sound_.toggleBackground();
            }

            switch (gameState_) {
                case GameState::MAIN_MENU: {
                    renderMainMenu(frame);
                    if (key != -1) {
                        if (isUpKey(key)) prevMainMenu();
                        else if (isDownKey(key)) nextMainMenu();
                        else if (isConfirmKey(key)) {
                            switch (mainMenuSelected_) {
                                case 0:
                                    enterStageSelect();
                                    break;
                                case 1:
                                    startTutorial();
                                    break;
                                case 2:
                                    gameState_ = GameState::RECORDER_SELECT;
                                    recorderFolders_.clear();
                                    {
                                        fs::path songsDir = "songs";
                                        if (fs::exists(songsDir) && fs::is_directory(songsDir)) {
                                            for (const auto& entry : fs::directory_iterator(songsDir)) {
                                                if (entry.is_directory() &&
                                                    fs::exists(entry.path() / "audio.mp3")) {
                                                    recorderFolders_.push_back(entry.path().filename().string());
                                                }
                                            }
                                        }
                                        std::sort(recorderFolders_.begin(), recorderFolders_.end());
                                        recorderSelectSelected_ = 0;
                                    }
                                    break;
                                case 3:
                                    return;
                            }
                        } else if (isBackKey(key)) {
                            return;
                        }
                    }
                    break;
                }

                case GameState::STAGE_SELECT: {
                    renderStageSelect(frame);
                    if (key != -1) {
                        if (!stages_.empty() && isUpKey(key)) {
                            stageSelectSelected_ = (stageSelectSelected_ > 0)
                                                       ? stageSelectSelected_ - 1
                                                       : static_cast<int>(stages_.size()) - 1;
                            playStagePreview(stages_[stageSelectSelected_]);
                        } else if (!stages_.empty() && isDownKey(key)) {
                            stageSelectSelected_ = (stageSelectSelected_ + 1) % static_cast<int>(stages_.size());
                            playStagePreview(stages_[stageSelectSelected_]);
                        } else if (!stages_.empty() && isConfirmKey(key)) {
                            startStage();
                        } else if (isBackKey(key)) {
                            stopStagePreview();
                            ensureMenuBgm();
                            gameState_ = GameState::MAIN_MENU;
                        }
                    }
                    break;
                }

                case GameState::PAUSED: {
                    renderPaused(frame);
                    if (key != -1) {
                        if (isUpKey(key)) {
                            pauseSelected_ = (pauseSelected_ > 0)
                                                 ? pauseSelected_ - 1
                                                 : static_cast<int>(pauseItems_.size()) - 1;
                        } else if (isDownKey(key)) {
                            pauseSelected_ = (pauseSelected_ + 1) % static_cast<int>(pauseItems_.size());
                        } else if (key == 'p' || key == 'P' || isBackKey(key)) {
                            resumeFromPause();
                        } else if (isConfirmKey(key)) {
                            switch (pauseSelected_) {
                                case 0:
                                    resumeFromPause();
                                    break;
                                case 1:
                                    if (gameMode_ == GameMode::STAGE) startStage();
                                    else startTutorial();
                                    break;
                                case 2:
                                    sound_.stopMusic();
                                    if (gameMode_ == GameMode::STAGE) {
                                        enterStageSelect();
                                    } else {
                                        ensureMenuBgm();
                                        gameState_ = GameState::MAIN_MENU;
                                    }
                                    break;
                            }
                        }
                    }
                    break;
                }

                case GameState::COUNTDOWN: {
                    renderCountdown(frame);
                    updateCountdown();
                    break;
                }

                case GameState::PLAYING: {
                    if (key == 'p' || key == 'P' || isBackKey(key)) {
                        sound_.pauseMusic();
                        gameState_ = GameState::PAUSED;
                        pauseSelected_ = 0;
                        renderPaused(frame);
                        break;
                    }

                    if (gameMode_ == GameMode::TUTORIAL) {
                        updateTutorial(dt);
                    } else {
                        updateStage();
                    }

                    if (gameState_ == GameState::PLAYING) {
                        renderPlaying(frame);
                    } else if (gameState_ == GameState::RESULTS) {
                        renderResults(frame);
                    }
                    break;
                }

                case GameState::RESULTS: {
                    renderResults(frame);
                    if (key != -1) {
                        if (isUpKey(key) || isDownKey(key)) {
                            resultSelected_ = (resultSelected_ + 1) % static_cast<int>(resultItems_.size());
                        } else if (isConfirmKey(key)) {
                            if (resultSelected_ == 0) {
                                if (gameMode_ == GameMode::STAGE) startStage();
                                else startTutorial();
                            } else {
                                enterStageSelect();
                            }
                        } else if (isBackKey(key)) {
                            enterStageSelect();
                        }
                    }
                    break;
                }

                case GameState::RECORDER_SELECT: {
                    dimBackground(frame, 0.55);
                    drawCenteredText(frame, "GRAVADOR - SELECIONAR FASE", 48, 1.4, cv::Scalar(255, 255, 255), 3);
                    tracker_.draw(frame);
                    if (recorderFolders_.empty()) {
                        drawCenteredText(frame, "Nenhuma pasta com audio.mp3 em songs/", frame.rows / 2, 0.9,
                                         cv::Scalar(100, 120, 255), 2);
                        drawCenteredText(frame, "[ESC] Voltar", frame.rows - 35, 0.7, cv::Scalar(220, 220, 220), 1);
                    } else {
                        for (size_t i = 0; i < recorderFolders_.size(); ++i) {
                            bool active = (i == static_cast<size_t>(recorderSelectSelected_));
                            cv::Scalar color = active ? cv::Scalar(120, 255, 140) : cv::Scalar(210, 210, 210);
                            cv::putText(frame, (active ? "> " : "  ") + recorderFolders_[i],
                                        cv::Point(80, 120 + static_cast<int>(i) * 40),
                                        cv::FONT_HERSHEY_SIMPLEX, 0.8, color, 2, cv::LINE_AA);
                        }
                        drawCenteredText(frame, "[Setas/W-S] Navegar   [Enter] Gravar   [ESC] Voltar",
                                         frame.rows - 35, 0.65, cv::Scalar(220, 220, 220), 1);
                    }
                    if (key != -1) {
                        if (!recorderFolders_.empty() && isUpKey(key)) {
                            recorderSelectSelected_ = (recorderSelectSelected_ > 0)
                                                          ? recorderSelectSelected_ - 1
                                                          : static_cast<int>(recorderFolders_.size()) - 1;
                        } else if (!recorderFolders_.empty() && isDownKey(key)) {
                            recorderSelectSelected_ = (recorderSelectSelected_ + 1) % static_cast<int>(recorderFolders_.size());
                        } else if (!recorderFolders_.empty() && isConfirmKey(key)) {
                            std::string selectedId = recorderFolders_[recorderSelectSelected_];
                            fs::path audioPath = fs::path("songs") / selectedId / "audio.mp3";
                            menuBgmActive_ = false;
                            if (sound_.loadMusic(audioPath.string(), false)) {
                                recorderStageId_ = selectedId;
                                recorderNotes_.clear();
                                recorderDurationMs_ = 1000;
                                recorderActive_ = true;
                                recorderPaused_ = false;
                                recorderHasFlash_ = false;
                                gameState_ = GameState::RECORDER;
                                sound_.playMusic();
                                cv::setMouseCallback(windowName_, onRecorderMouse, this);
                            } else {
                                std::cerr << "[Recorder] Nao foi possivel carregar " << audioPath << std::endl;
                            }
                        } else if (isBackKey(key)) {
                            ensureMenuBgm();
                            gameState_ = GameState::MAIN_MENU;
                        }
                    }
                    break;
                }

                case GameState::RECORDER: {
                    if (!recorderPaused_ && sound_.isMusicFinished()) {
                        saveRecorderBeatmap();
                        stopRecorder(GameState::STAGE_SELECT, recorderStageId_);
                        break;
                    }
                    renderRecorder(frame);

                    if (key != -1) {
                        if (key == ' ') {
                            recorderPaused_ = !recorderPaused_;
                            if (recorderPaused_) sound_.pauseMusic();
                            else sound_.resumeMusic();
                        } else if (key == 'z' || key == 'Z' || isBackspaceKey(key)) {
                            if (!recorderNotes_.empty()) {
                                recorderNotes_.pop_back();
                                sound_.playPop();
                            }
                        } else if (key == 's' || key == 'S') {
                            saveRecorderBeatmap();
                            stopRecorder(GameState::STAGE_SELECT, recorderStageId_);
                        } else if (isBackKey(key)) {
                            stopRecorder(GameState::RECORDER_SELECT);
                        } else if (key == '1') {
                            recorderDurationMs_ = 1400;
                        } else if (key == '2') {
                            recorderDurationMs_ = 1000;
                        } else if (key == '3') {
                            recorderDurationMs_ = 700;
                        } else if (key == '+' || key == '=') {
                            recorderDurationMs_ += 100;
                        } else if (key == '-') {
                            recorderDurationMs_ = std::max(100, recorderDurationMs_ - 100);
                        }
                    }
                    break;
                }
            }

            cv::imshow(windowName_, frame);

            if (cv::getWindowProperty(windowName_, cv::WND_PROP_VISIBLE) < 1) {
                break;
            }
        }
    }
};