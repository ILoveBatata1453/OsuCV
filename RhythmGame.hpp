#pragma once

#include <opencv2/opencv.hpp>
#include <vector>
#include <string>
#include <array>
#include <chrono>
#include <stdexcept>
#include <iostream>
#include <iomanip>
#include <algorithm>
#include <filesystem>
#include <system_error>
#include <cmath>
#include <fstream>
#include <sstream>
#include <cctype>
#include <utility>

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
    bool slider = false;
    int fimMs = 0;
    std::vector<std::pair<int, int>> caminho;  // pontos do slider (x,y), o primeiro e a cabeca
};

struct StageInfo {
    std::string id;
    std::string title;
    std::string artist;
    std::string difficulty;
    std::vector<BeatmapNote> notes;
    int bestScore = 0;
    std::string bestRank = "D";
    bool useStageBgVideo = false;
};

class RhythmGame {
private:
    // ================= Maquina de estados =================
    enum class GameState {
        MAIN_MENU,
        CALIBRATION,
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
    static constexpr int kRecorderMaxDurationMs = 3000;
    static constexpr int kRecorderGridSnap = 40;   // snap de coordenadas em pixels (resolucao 1280x720)
    static constexpr int kRecorderNoteRadius = 22; // raio em pixels (1280x720) para clique na nota
    static constexpr int kRecorderPastWindowMs = 2500;
    static constexpr int kRecorderFutureWindowMs = 1500;

    // ================= Recursos =================
    cv::VideoCapture cap_;
    cv::VideoCapture bgVideo_;
    std::string windowName_;
    int frameWidth_;
    int frameHeight_;
    int tutorialTargetCount_;
    bool bgVideoActive_ = false;
    double bgVideoFps_ = 30.0;
    double bgVideoAccum_ = 0.0;
    cv::Mat lastBgFrame_;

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
    cv::Mat titleDiscImg_;

    // Seletor de fases
    std::vector<StageInfo> stages_;
    int stageSelectSelected_ = 0;
    bool stagePreviewPlaying_ = false;
    std::string stageSelectNotice_;
    std::chrono::steady_clock::time_point stageSelectNoticeTime_{};
    bool stageSelectNoticeVisible_ = false;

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
    bool recorderDirty_ = false;
    std::string recorderStageId_;
    std::vector<BeatmapNote> recorderNotes_;
    int recorderDurationMs_ = 1000;
    bool recorderPaused_ = false;
    cv::Point recorderFlashPos_{0, 0};
    std::chrono::steady_clock::time_point recorderFlashTime_{};
    bool recorderHasFlash_ = false;
    std::string recorderNotice_;
    std::chrono::steady_clock::time_point recorderNoticeTime_{};
    bool recorderNoticeVisible_ = false;
    int recorderSelectedNote_ = -1;     // indice da nota selecionada (-1 = nenhuma)
    bool recorderGridSnap_ = true;      // snap de grade ativo (tecla G)
    bool recorderDragging_ = false;     // esta arrastando uma nota?
    cv::Point recorderDragOffset_{0, 0}; // deslocamento (nota - mouse) em coords 1280x720
    bool recorderSliderMode_ = false;                 // modo de criacao de slider (tecla T)
    std::vector<cv::Point> recorderSliderPath_;       // pontos do slider em edicao (coords 1280x720)
    int recorderSliderStartMs_ = 0;                   // instante da cabeca do slider em edicao

    // ================= UI de calibracao =================
    struct CalSlider {
        cv::Rect rect;
        std::string label;
        double minVal = 0.0;
        double maxVal = 180.0;
        double step = 1.0;
        double value = 0.0;
    };

    struct CalibrationLayout {
        int panelW = 320;
        int panelX = 0;
        int previewTop = 78;
        int previewMaxH = 100;
        int slidersTop = 208;
        int sliderH = 16;
        int sliderStep = 56;
        int footerTop = 610;
    };

    struct CalibrationUI {
        std::array<CalSlider, 5> sliders;
        int selectedSlider = 0;
        bool dragging = false;
        int dragSlider = -1;
        cv::Point flashPoint{0, 0};
        bool flashActive = false;
        std::chrono::steady_clock::time_point flashTime{};
        std::string message;
        std::chrono::steady_clock::time_point messageTime{};
        bool messageVisible = false;
    };

    CalibrationUI cal_;
    cv::Mat lastCleanFrame_;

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
    double lastStageTimeMs_ = 0.0;
    bool stageEndGraceActive_ = false;
    double stageEndGraceElapsedMs_ = 0.0;

    // Contagem regressiva
    std::chrono::steady_clock::time_point countdownStart_{};
    int countdownSeconds_ = 3;
    bool countdownFromPause_ = false;

    // ----- Julgamento por timing -----
    static constexpr double kPerfectWindowMs  = 45.0;   // |desvio| <= 45 ms
    static constexpr double kGreatWindowMs    = 90.0;   // |desvio| <= 90 ms
    static constexpr double kJudgeFlashMs     = 600.0;  // duracao do texto flutuante
    static constexpr double kTimingBarRangeMs = 150.0;  // alcance da barra de timing
    static constexpr double kTimingBarTickMs  = 1500.0; // tempo que o tick fica visivel
    static constexpr int kOffsetStepMs  = 5;
    static constexpr int kOffsetLimitMs = 500;
    static constexpr double kSliderFollowFactor = 1.6;  // raio de seguimento = raio do alvo x fator
    static constexpr double kPreviewMs = 2000.0;        // previa: alvo visivel (cinza) antes da aproximacao
    static constexpr double kSliderHoldRatio = 0.6;     // fracao minima do slider seguida para acertar
    static constexpr const char* kSettingsPath = "settings.txt";

    enum class Judgement { PERFECT, GREAT, GOOD };

    int perfectCount_ = 0;
    int greatCount_ = 0;
    int goodCount_ = 0;

    // ----- Offset de latencia -----
    int globalOffsetMs_ = 0;

    // ----- Feedback visual -----
    double lastHitDeltaMs_ = 0.0;
    bool hasLastHitDelta_ = false;
    std::chrono::steady_clock::time_point lastHitDeltaTime_{};

    struct JudgeFlash {
        std::string text;
        cv::Point pos;
        cv::Scalar color;
        std::chrono::steady_clock::time_point time;
    };
    std::vector<JudgeFlash> judgeFlashes_;

    std::string offsetNotice_;
    std::chrono::steady_clock::time_point offsetNoticeTime_{};
    bool offsetNoticeVisible_ = false;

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
        return key == 8 || key == 65288;
    }
    static bool isDeleteKey(int key) {
        return key == 127 || key == 65535 || key == 3014656;
    }
    static bool isLeftKey(int key) {
        return key == 2424832 || key == 65361 || key == 'A' || key == 'a';
    }
    static bool isRightKey(int key) {
        return key == 2555904 || key == 65363 || key == 'D' || key == 'd';
    }

    static void stripUtf8Bom(std::string& s) {
        if (s.size() >= 3 &&
            static_cast<unsigned char>(s[0]) == 0xEF &&
            static_cast<unsigned char>(s[1]) == 0xBB &&
            static_cast<unsigned char>(s[2]) == 0xBF) {
            s.erase(0, 3);
        }
    }

    static std::string formatTimeMmSs(double ms) {
        int totalSec = std::max(0, static_cast<int>(ms / 1000.0));
        int min = totalSec / 60;
        int sec = totalSec % 60;
        std::ostringstream oss;
        oss << min << ":" << std::setw(2) << std::setfill('0') << sec;
        return oss.str();
    }

    bool hasSelectedStage() const {
        return !stages_.empty() &&
               stageSelectSelected_ >= 0 &&
               stageSelectSelected_ < static_cast<int>(stages_.size());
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

    void drawOverlayImage(cv::Mat& frame, const cv::Mat& img, int x, int y) const {
        if (img.empty() || frame.empty()) return;

        // Clipping seguro: intersecciona o retangulo da imagem com os limites do frame.
        int x0 = std::max(0, x);
        int y0 = std::max(0, y);
        int x1 = std::min(frame.cols, x + img.cols);
        int y1 = std::min(frame.rows, y + img.rows);
        if (x0 >= x1 || y0 >= y1) return;  // fora da tela

        int roiX = x0 - x;   // deslocamento dentro da imagem de origem
        int roiY = y0 - y;

        cv::Mat imgRoi = img(cv::Rect(roiX, roiY, x1 - x0, y1 - y0));
        cv::Mat frameRoi = frame(cv::Rect(x0, y0, x1 - x0, y1 - y0));

        int ch = img.channels();
        if (ch == 4) {
            // Alpha blending BGRA sobre BGR.
            std::vector<cv::Mat> channels(4);
            cv::split(imgRoi, channels);
            cv::Mat bgraBgr[3] = {channels[0], channels[1], channels[2]};
            cv::Mat bgr;
            cv::merge(bgraBgr, 3, bgr);

            cv::Mat alpha;
            channels[3].convertTo(alpha, CV_32F, 1.0 / 255.0);

            // Expande alpha (1 canal) para 3 canais para casar com o BGR no multiply.
            cv::Mat alpha3;
            cv::merge(std::vector<cv::Mat>{alpha, alpha, alpha}, alpha3);
            cv::Mat alphaInv3 = cv::Scalar(1.0) - alpha3;

            cv::Mat bgrFloat, frameFloat;
            bgr.convertTo(bgrFloat, CV_32F);
            frameRoi.convertTo(frameFloat, CV_32F);

            cv::Mat blended;
            cv::multiply(bgrFloat, alpha3, blended);
            cv::multiply(frameFloat, alphaInv3, frameFloat);
            cv::add(blended, frameFloat, blended);
            blended.convertTo(frameRoi, frameRoi.type());
        } else if (ch == 3) {
            imgRoi.copyTo(frameRoi);
        } else if (ch == 1) {
            cv::Mat bgr;
            cv::cvtColor(imgRoi, bgr, cv::COLOR_GRAY2BGR);
            bgr.copyTo(frameRoi);
        }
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

    void drawToast(cv::Mat& frame, const std::string& msg, int centerX, int y,
                   const cv::Scalar& textColor) const {
        int baseline = 0;
        cv::Size ts = cv::getTextSize(msg, cv::FONT_HERSHEY_SIMPLEX, 0.6, 1, &baseline);
        int mx = std::clamp(centerX - ts.width / 2, 16, std::max(16, frame.cols - ts.width - 16));
        int my = std::clamp(y, ts.height + 10, frame.rows - 12);
        cv::rectangle(frame, cv::Rect(mx - 10, my - ts.height - 6, ts.width + 20, ts.height + 12),
                      cv::Scalar(20, 25, 35), -1, cv::LINE_AA);
        cv::rectangle(frame, cv::Rect(mx - 10, my - ts.height - 6, ts.width + 20, ts.height + 12),
                      textColor, 1, cv::LINE_AA);
        cv::putText(frame, msg, cv::Point(mx, my),
                    cv::FONT_HERSHEY_SIMPLEX, 0.6, textColor, 1, cv::LINE_AA);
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
        fs::path audioPath = resolveSongsDir() / stage.id / "audio.mp3";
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

    void releaseBgVideo() {
        if (bgVideo_.isOpened()) {
            bgVideo_.release();
        }
        bgVideoActive_ = false;
        bgVideoFps_ = 30.0;
        bgVideoAccum_ = 0.0;
        lastBgFrame_.release();
    }

    bool readNextBgVideoFrame(cv::Mat& outRaw) {
        if (!bgVideo_.isOpened()) return false;
        bgVideo_ >> outRaw;
        if (!outRaw.empty()) return true;

        // Loop: reinicia o video do inicio
        bgVideo_.set(cv::CAP_PROP_POS_FRAMES, 0);
        bgVideo_ >> outRaw;
        return !outRaw.empty();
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
        bool firstLine = true;
        while (std::getline(file, line)) {
            if (firstLine) {
                stripUtf8Bom(line);
                firstLine = false;
            }
            line = trim(line);
            if (line.empty() || line[0] == '#') continue;
            size_t eq = line.find('=');
            if (eq == std::string::npos) continue;
            std::string key = toLower(trim(line.substr(0, eq)));
            std::string val = trim(line.substr(eq + 1));
            if (key == "title" || key == "titulo") stage.title = val;
            else if (key == "artist" || key == "artista") stage.artist = val;
            else if (key == "difficulty" || key == "dificuldade") stage.difficulty = val;
            else if (key == "mp4") {
                std::string lv = toLower(val);
                stage.useStageBgVideo = (lv == "true" || lv == "1");
            }
        }
    }

    static std::vector<std::string> splitCsvLine(const std::string& line) {
        std::vector<std::string> cols;
        std::stringstream ss(line);
        std::string item;
        while (std::getline(ss, item, ',')) cols.push_back(trim(item));
        return cols;
    }

    static std::vector<std::pair<int, int>> parseSliderPath(const std::string& text) {
        std::vector<std::pair<int, int>> pts;
        std::stringstream ss(text);
        std::string pair;
        while (std::getline(ss, pair, ';')) {
            size_t colon = pair.find(':');
            if (colon == std::string::npos) continue;
            try {
                pts.emplace_back(std::stoi(trim(pair.substr(0, colon))),
                                 std::stoi(trim(pair.substr(colon + 1))));
            } catch (...) {}
        }
        return pts;
    }

    // Formato: tempo_ms,x,y,duracao_ms[,tipo,fim_ms,caminho]
    // tipo = circle (padrao) ou slider. caminho = "x:y;x:y;..." (primeiro ponto = cabeca).
    void parseBeatmapCsv(const fs::path& path, std::vector<BeatmapNote>& out) {
        out.clear();
        std::ifstream file(path);
        if (!file.is_open()) return;
        std::string line;
        bool firstLine = true;
        bool headerSkipped = false;
        while (std::getline(file, line)) {
            if (firstLine) {
                stripUtf8Bom(line);
                firstLine = false;
            }
            line = trim(line);
            if (line.empty() || line[0] == '#') continue;
            if (!headerSkipped) {
                std::string lower = toLower(line);
                headerSkipped = true;
                if (lower.find("tempo") != std::string::npos || lower.find("x,y") != std::string::npos) {
                    continue;
                }
            }
            const auto cols = splitCsvLine(line);
            if (cols.size() < 4) continue;
            try {
                BeatmapNote note;
                note.tempoMs = std::stoi(cols[0]);
                note.x = std::stoi(cols[1]);
                note.y = std::stoi(cols[2]);
                note.duracaoMs = std::stoi(cols[3]);
                if (cols.size() >= 7 && toLower(cols[4]) == "slider") {
                    note.fimMs = std::stoi(cols[5]);
                    note.caminho = parseSliderPath(cols[6]);
                    note.slider = note.caminho.size() >= 2 && note.fimMs > note.tempoMs;
                    if (note.slider) {
                        note.caminho.front() = {note.x, note.y};
                    }
                }
                if (note.tempoMs >= 0 && note.duracaoMs > 0) {
                    out.push_back(note);
                }
            } catch (...) {}
        }
        std::sort(out.begin(), out.end(),
                  [](const BeatmapNote& a, const BeatmapNote& b) { return a.tempoMs < b.tempoMs; });
    }

    fs::path resolveSongsDir() const {
        std::error_code ec;
        fs::path current = fs::current_path(ec);
        if (!ec) {
            fs::path candidate = current / "songs";
            if (fs::exists(candidate, ec) && !ec && fs::is_directory(candidate, ec) && !ec) {
                return candidate;
            }
            fs::path parentCandidate = current.parent_path() / "songs";
            if (fs::exists(parentCandidate, ec) && !ec && fs::is_directory(parentCandidate, ec) && !ec) {
                return parentCandidate;
            }
        }
        return "songs";
    }

    void loadStages() {
        stages_.clear();
        std::error_code ec;
        fs::path songsDir = resolveSongsDir();
        if (!fs::exists(songsDir, ec) || ec || !fs::is_directory(songsDir, ec) || ec) {
            stageSelectSelected_ = 0;
            return;
        }
        std::vector<fs::path> folders;
        for (const auto& entry : fs::directory_iterator(songsDir, ec)) {
            if (ec) break;
            std::error_code entryEc;
            if (entry.is_directory(entryEc) && !entryEc) folders.push_back(entry.path());
        }
        std::sort(folders.begin(), folders.end(),
                  [](const fs::path& a, const fs::path& b) {
                      return a.filename().string() < b.filename().string();
                  });
        for (const auto& folder : folders) {
            std::error_code fileEc;
            fs::path audioPath = folder / "audio.mp3";
            if (!fs::exists(audioPath, fileEc) || fileEc) continue;
            StageInfo stage;
            stage.id = folder.filename().string();
            stage.bestScore = scoreManager_.getBestScore(stage.id);
            stage.bestRank = scoreManager_.getBestRank(stage.id);
            fs::path infoPath = folder / "info.txt";
            fs::path beatmapPath = folder / "beatmap.csv";
            if (fs::exists(infoPath, fileEc) && !fileEc) parseInfoTxt(infoPath, stage);
            if (stage.title.empty()) stage.title = stage.id;
            if (stage.artist.empty()) stage.artist = "Desconhecido";
            if (stage.difficulty.empty()) stage.difficulty = "Medio";
            if (fs::exists(beatmapPath, fileEc) && !fileEc) parseBeatmapCsv(beatmapPath, stage.notes);
            stages_.push_back(stage);
        }

        if (stages_.empty()) {
            stageSelectSelected_ = 0;
        } else {
            stageSelectSelected_ = std::clamp(stageSelectSelected_, 0, static_cast<int>(stages_.size()) - 1);
        }
    }

    void enterStageSelect(const std::string& preferredStageId = "") {
        releaseBgVideo();
        gameState_ = GameState::STAGE_SELECT;
        stageSelectNoticeVisible_ = false;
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
        if (tracker_.isTracking() && pulseActive_ && !pulseAlreadyHit_) {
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
        if (!hasSelectedStage()) return;
        const auto& notes = stages_[stageSelectSelected_].notes;
        targets_.reserve(notes.size());
        int r = scaledTargetRadius();
        for (size_t i = 0; i < notes.size(); ++i) {
            Target t(static_cast<int>(i), r);
            t.setBeatmapData(notes[i].tempoMs,
                             mapBeatmapX(notes[i].x),
                             mapBeatmapY(notes[i].y),
                             notes[i].duracaoMs);
            if (notes[i].slider) {
                std::vector<cv::Point> screenPath;
                screenPath.reserve(notes[i].caminho.size());
                for (const auto& p : notes[i].caminho) {
                    screenPath.emplace_back(mapBeatmapX(p.first), mapBeatmapY(p.second));
                }
                t.setSliderData(screenPath, notes[i].fimMs);
            }
            targets_.push_back(std::move(t));
        }
    }

    // ================= Atualizacao de alvos de fase (beatmap) =================
    void activateStageTargets(double currentTimeMs) {
        for (auto& target : targets_) {
            if (target.isCompleted() || target.isHeadHit()) continue;
            int appearTime = target.getTempoMs() - target.getDuracaoMs() - static_cast<int>(kPreviewMs);
            if (currentTimeMs >= appearTime &&
                currentTimeMs <= target.getTempoMs() + kStageLateWindowMs + std::max(0, globalOffsetMs_)) {
                target.setVisible(true);
            }
        }
    }

    Judgement classifyDelta(double deltaMs) const {
        const double a = std::abs(deltaMs);
        if (a <= kPerfectWindowMs) return Judgement::PERFECT;
        if (a <= kGreatWindowMs) return Judgement::GREAT;
        return Judgement::GOOD;
    }

    static double judgementWeight(Judgement j) {
        switch (j) {
            case Judgement::PERFECT: return 1.0;
            case Judgement::GREAT:   return 0.7;
            default:                 return 0.4;
        }
    }

    static void judgementStyle(Judgement j, std::string& label, cv::Scalar& color) {
        switch (j) {
            case Judgement::PERFECT:
                label = "PERFECT"; color = cv::Scalar(0, 255, 255); break;
            case Judgement::GREAT:
                label = "GREAT";   color = cv::Scalar(80, 255, 80);  break;
            default:
                label = "GOOD";    color = cv::Scalar(255, 180, 60); break;
        }
    }

    void recordJudgementCount(Judgement j) {
        switch (j) {
            case Judgement::PERFECT: perfectCount_++; break;
            case Judgement::GREAT:   greatCount_++;   break;
            default:                 goodCount_++;    break;
        }
    }

    void addJudgeFlash(const std::string& text, const cv::Point& pos, const cv::Scalar& color) {
        judgeFlashes_.push_back({text, pos, color, std::chrono::steady_clock::now()});
    }

    void registerStageHit(Target& target, double deltaMs) {
        const Judgement j = classifyDelta(deltaMs);
        std::string label;
        cv::Scalar color;
        judgementStyle(j, label, color);
        recordJudgementCount(j);

        target.markHit();
        ++combo_;
        maxCombo_ = std::max(maxCombo_, combo_);
        score_ += static_cast<int>(std::lround(scoreForCombo(combo_) * judgementWeight(j)));
        hits_++;

        lastHitDeltaMs_ = deltaMs;
        hasLastHitDelta_ = true;
        lastHitDeltaTime_ = std::chrono::steady_clock::now();

        addJudgeFlash(label, target.getCenter(), color);
        sound_.playPop();
        std::cout << label << " (" << std::lround(deltaMs) << " ms) Pontuacao: " << score_
                  << " Combo: " << combo_ << std::endl;
    }

    void registerMiss(Target& target) {
        target.markMissed();
        misses_++;
        combo_ = 0;
        score_ = std::max(0, score_ - kMissPenalty);
        addJudgeFlash("MISS", target.getCenter(), cv::Scalar(60, 60, 255));
        std::cout << "Miss! Pontuacao: " << score_ << " Erros: " << misses_ << std::endl;
    }

    void adjustOffset(int delta) {
        globalOffsetMs_ = std::clamp(globalOffsetMs_ + delta, -kOffsetLimitMs, kOffsetLimitMs);
        saveSettings();
        offsetNotice_ = "Offset: " + std::string(globalOffsetMs_ > 0 ? "+" : "") +
                        std::to_string(globalOffsetMs_) + " ms";
        offsetNoticeTime_ = std::chrono::steady_clock::now();
        offsetNoticeVisible_ = true;
    }

    void loadSettings() {
        std::ifstream file(kSettingsPath);
        if (!file.is_open()) return;
        std::string line;
        bool firstLine = true;
        while (std::getline(file, line)) {
            if (firstLine) {
                stripUtf8Bom(line);
                firstLine = false;
            }
            size_t eq = line.find('=');
            if (eq == std::string::npos) continue;
            if (trim(line.substr(0, eq)) != "offset_ms") continue;
            try {
                globalOffsetMs_ = std::clamp(std::stoi(trim(line.substr(eq + 1))),
                                             -kOffsetLimitMs, kOffsetLimitMs);
            } catch (...) {}
        }
    }

    void saveSettings() const {
        std::ofstream file(kSettingsPath, std::ios::trunc);
        if (!file.is_open()) return;
        file << "offset_ms=" << globalOffsetMs_ << "\n";
    }

    // Texto que sobe e some: MISS, PERFECT, GREAT, GOOD e SLIDER.
    void renderJudgeFlashes(cv::Mat& frame) {
        const auto now = std::chrono::steady_clock::now();
        auto elapsedMs = [&](const std::chrono::steady_clock::time_point& t) {
            return std::chrono::duration<double, std::milli>(now - t).count();
        };

        judgeFlashes_.erase(
            std::remove_if(judgeFlashes_.begin(), judgeFlashes_.end(),
                           [&](const JudgeFlash& f) { return elapsedMs(f.time) > kJudgeFlashMs; }),
            judgeFlashes_.end());

        for (const auto& f : judgeFlashes_) {
            const double t = elapsedMs(f.time) / kJudgeFlashMs;
            const double fade = std::clamp(1.0 - t, 0.0, 1.0);
            const int rise = static_cast<int>(std::lround(t * 40.0));

            int baseline = 0;
            cv::Size ts = cv::getTextSize(f.text, cv::FONT_HERSHEY_SIMPLEX, 0.8, 2, &baseline);
            cv::Point org(f.pos.x - ts.width / 2, f.pos.y - rise);
            cv::Scalar faded(f.color[0] * fade, f.color[1] * fade, f.color[2] * fade);

            cv::putText(frame, f.text, org, cv::FONT_HERSHEY_SIMPLEX, 0.8,
                        cv::Scalar(20, 20, 25), 4, cv::LINE_AA);
            cv::putText(frame, f.text, org, cv::FONT_HERSHEY_SIMPLEX, 0.8,
                        faded, 2, cv::LINE_AA);
        }
    }

    // Barra de timing: zona central Perfect, tick do ultimo acerto (cedo a esquerda, tarde a direita).
    void renderTimingBar(cv::Mat& frame) const {
        const int halfW = 120;
        const int barH = 8;
        const int cx = frame.cols / 2;
        const int y = frame.rows - 60;
        const double range = kTimingBarRangeMs;

        cv::rectangle(frame, cv::Rect(cx - halfW, y, halfW * 2, barH),
                      cv::Scalar(40, 40, 50), -1, cv::LINE_AA);

        const int perfectHalf = static_cast<int>(std::lround(kPerfectWindowMs / range * halfW));
        cv::rectangle(frame, cv::Rect(cx - perfectHalf, y, perfectHalf * 2, barH),
                      cv::Scalar(60, 140, 60), -1, cv::LINE_AA);

        cv::rectangle(frame, cv::Rect(cx - halfW, y, halfW * 2, barH),
                      cv::Scalar(120, 120, 130), 1, cv::LINE_AA);
        cv::line(frame, cv::Point(cx, y - 4), cv::Point(cx, y + barH + 4),
                 cv::Scalar(255, 255, 255), 2, cv::LINE_AA);

        const auto now = std::chrono::steady_clock::now();
        const double ageMs = std::chrono::duration<double, std::milli>(now - lastHitDeltaTime_).count();
        if (hasLastHitDelta_ && ageMs < kTimingBarTickMs) {
            const double clamped = std::clamp(lastHitDeltaMs_, -range, range);
            const int tx = cx + static_cast<int>(std::lround(clamped / range * halfW));
            cv::line(frame, cv::Point(tx, y - 2), cv::Point(tx, y + barH + 2),
                     cv::Scalar(0, 255, 255), 3, cv::LINE_AA);
        }

        cv::putText(frame, "Cedo", cv::Point(cx - halfW, y + barH + 18),
                    cv::FONT_HERSHEY_SIMPLEX, 0.45, cv::Scalar(180, 180, 180), 1, cv::LINE_AA);
        cv::putText(frame, "Tarde", cv::Point(cx + halfW - 40, y + barH + 18),
                    cv::FONT_HERSHEY_SIMPLEX, 0.45, cv::Scalar(180, 180, 180), 1, cv::LINE_AA);
    }

    void checkStageHits(double inputTimeMs) {
        if (!tracker_.isTracking()) return;
        const cv::Point pointer = tracker_.getPosition();

        for (auto& target : targets_) {
            if (target.isCompleted() || !target.isVisible() || target.isHeadHit()) continue;

            const double earlyStart = target.getTempoMs() - target.getDuracaoMs() * hitWindowRatio_;
            const double lateEnd = target.getTempoMs() + kStageLateWindowMs;
            if (inputTimeMs < earlyStart || inputTimeMs > lateEnd) continue;
            if (!target.contains(pointer)) continue;

            const double delta = inputTimeMs - target.getTempoMs();
            if (target.isSlider()) {
                registerSliderHead(target, delta);
            } else {
                registerStageHit(target, delta);
            }
            break;
        }
    }

    // Cabeca do slider acertada: feedback visual imediato; pontuacao e contagem de julgamento ao concluir.
    void registerSliderHead(Target& target, double deltaMs) {
        const Judgement j = classifyDelta(deltaMs);
        std::string label;
        cv::Scalar color;
        judgementStyle(j, label, color);

        target.markHeadHit(deltaMs);

        lastHitDeltaMs_ = deltaMs;
        hasLastHitDelta_ = true;
        lastHitDeltaTime_ = std::chrono::steady_clock::now();

        addJudgeFlash(label, target.getCenter(), color);
        sound_.playPop();
        std::cout << "Slider - cabeca " << label << " (" << std::lround(deltaMs) << " ms)" << std::endl;
    }

    // Slider seguido ate o fim com holdRatio suficiente.
    void registerSliderComplete(Target& target) {
        const Judgement j = classifyDelta(target.getHeadDeltaMs());
        recordJudgementCount(j);

        target.markHit();
        ++combo_;
        maxCombo_ = std::max(maxCombo_, combo_);
        score_ += static_cast<int>(std::lround(scoreForCombo(combo_) * judgementWeight(j)));
        hits_++;

        addJudgeFlash("SLIDER", target.pointAt(1.0), cv::Scalar(255, 200, 80));
        sound_.playPop();
        std::cout << "Slider completo! Pontuacao: " << score_ << " Combo: " << combo_ << std::endl;
    }

    void finishSlider(Target& target) {
        const double tracked = target.getTrackedMs();
        const double total = static_cast<double>(target.getSliderEndMs() - target.getTempoMs());
        const double denom = (tracked > 0.0) ? tracked : total;
        const double ratio = (denom > 0.0) ? std::clamp(target.getHeldMs() / denom, 0.0, 1.0) : 0.0;

        if (ratio >= kSliderHoldRatio) {
            registerSliderComplete(target);
        } else {
            std::cout << "Slider quebrado (" << std::lround(ratio * 100.0) << "% seguido)" << std::endl;
            registerMiss(target);
        }
    }

    // Verifica, a cada frame, se o objeto vermelho esta seguindo a bolinha dos sliders ativos.
    void updateSliders(double inputTimeMs, double dt) {
        const bool pointerValid = tracker_.isTracking();
        const cv::Point pointer = tracker_.getPosition();
        const double dtMs = std::clamp(dt, 0.0, 0.1) * 1000.0;

        for (auto& target : targets_) {
            if (!target.isSlider() || !target.isHeadHit() || target.isCompleted()) continue;

            const double progress = target.progressAt(inputTimeMs);
            const cv::Point ball = target.pointAt(progress);
            const double followRadius = target.getRadius() * kSliderFollowFactor;
            const bool holding = pointerValid && cv::norm(pointer - ball) <= followRadius;

            target.setHolding(holding);
            if (inputTimeMs >= target.getTempoMs()) {
                target.addTrackedMs(dtMs);
                if (holding) {
                    target.addHeldMs(dtMs);
                }
            }
            if (inputTimeMs >= target.getSliderEndMs()) {
                finishSlider(target);
            }
        }
    }

    void expireStageTargets(double inputTimeMs) {
        for (auto& target : targets_) {
            if (target.isCompleted() || target.isHeadHit()) continue;
            if (inputTimeMs > target.getTempoMs() + kStageLateWindowMs) {
                registerMiss(target);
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
        if (stage.notes.empty()) {
            stageSelectNotice_ = "Fase sem beatmap! Crie um no Gravador de Beatmap.";
            stageSelectNoticeTime_ = std::chrono::steady_clock::now();
            stageSelectNoticeVisible_ = true;
            return;
        }

        fs::path audioPath = resolveSongsDir() / stage.id / "audio.mp3";
        stopStagePreview();
        menuBgmActive_ = false;
        releaseBgVideo();

        if (!sound_.loadMusic(audioPath.string(), false)) {
            std::cerr << "[Erro] Nao foi possivel carregar o audio da fase: " << audioPath << std::endl;
            stageSelectNotice_ = "Erro ao carregar audio da fase.";
            stageSelectNoticeTime_ = std::chrono::steady_clock::now();
            stageSelectNoticeVisible_ = true;
            return;
        }

        // Carrega video de fundo se a fase solicitar (mp4=true no info.txt)
        if (stage.useStageBgVideo) {
            fs::path bgVideoPath = resolveSongsDir() / stage.id / "background.mp4";
            if (bgVideo_.open(bgVideoPath.string())) {
                double fps = bgVideo_.get(cv::CAP_PROP_FPS);
                bgVideoFps_ = (std::isfinite(fps) && fps >= 5.0 && fps <= 120.0) ? fps : 30.0;
                bgVideoAccum_ = 0.0;

                cv::Mat firstBg;
                if (readNextBgVideoFrame(firstBg)) {
                    cv::resize(firstBg, lastBgFrame_, cv::Size(frameWidth_, frameHeight_));
                    bgVideoActive_ = true;
                    std::cout << "[BgVideo] Video carregado (" << bgVideoFps_ << " fps): " << bgVideoPath << std::endl;
                } else {
                    std::cerr << "[BgVideo] Video aberto mas sem frames validos: " << bgVideoPath << std::endl;
                    releaseBgVideo();
                }
            } else {
                std::cerr << "[BgVideo] Falha ao abrir o video: " << bgVideoPath << std::endl;
                bgVideoActive_ = false;
            }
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
        lastStageTimeMs_ = 0.0;
        stageEndGraceActive_ = false;
        stageEndGraceElapsedMs_ = 0.0;
        perfectCount_ = 0;
        greatCount_ = 0;
        goodCount_ = 0;
        judgeFlashes_.clear();
        hasLastHitDelta_ = false;
        offsetNoticeVisible_ = false;
        initStageTargets();
    }

    void startTutorial() {
        stopStagePreview();
        menuBgmActive_ = false;
        releaseBgVideo();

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
            cap_.release();
            cv::destroyAllWindows();
            throw std::runtime_error("A webcam abriu, mas retornou um frame inicial vazio.");
        }

        cv::flip(firstFrame, firstFrame, 1);
        frameWidth_ = firstFrame.cols;
        frameHeight_ = firstFrame.rows;
        std::cout << "Resolucao ativa: " << frameWidth_ << "x" << frameHeight_ << std::endl;

        cv::imshow(windowName_, firstFrame);
        cv::waitKey(1);

        initTutorialTargets(tutorialTargetCount_);

        mainMenuItems_ = {
            {"JOGAR", "Vai para o seletor de fases"},
            {"TUTORIAL", "Modo de treino com alvos aleatorios"},
            {"GRAVADOR DE BEATMAP", "Cria ou edita beatmap.csv com o mouse"},
            {"CALIBRAR COR", "Ajusta os limites HSV do rastreador vermelho"},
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

        if (!sound_.init("", "background.mp3")) {
            std::cerr << "[Aviso] Jogo iniciando sem audio." << std::endl;
        } else {
            sound_.playMusic();
            menuBgmActive_ = true;
        }

        scoreManager_.load("scores.csv");
        loadStages();
        tracker_.loadConfig("tracker_config.txt");
        loadSettings();

        // Carrega disco.png (diretorio atual, depois pai) preservando canal alfa.
        std::error_code ec;
        fs::path current = fs::current_path(ec);
        fs::path discPath;
        if (!ec) {
            fs::path candidate = current / "disco.png";
            if (fs::exists(candidate, ec) && !ec) {
                discPath = candidate;
            } else {
                fs::path parentCandidate = current.parent_path() / "disco.png";
                if (fs::exists(parentCandidate, ec) && !ec) {
                    discPath = parentCandidate;
                }
            }
        }
        if (!discPath.empty()) {
            titleDiscImg_ = cv::imread(discPath.string(), cv::IMREAD_UNCHANGED);
            if (titleDiscImg_.empty()) {
                std::cerr << "[Aviso] Nao foi possivel carregar a imagem 'disco.png' em "
                          << discPath << " (menu sem icone)." << std::endl;
            } else if (titleDiscImg_.depth() == CV_16U) {
                titleDiscImg_.convertTo(titleDiscImg_, CV_8U, 1.0 / 256.0);
            } else {
                // Garante 3 ou 4 canais (BGR ou BGRA) para o desenho com alpha blending.
                int ch = titleDiscImg_.channels();
                if (ch != 3 && ch != 4 && ch != 1) {
                    cv::cvtColor(titleDiscImg_, titleDiscImg_, cv::COLOR_BGRA2BGR);
                }
            }

            if (!titleDiscImg_.empty()) {
                // Redimensiona proporcionalmente para acompanhar a altura do titulo "OsuCV".
                int baseline = 0;
                cv::Size textSize = cv::getTextSize("OsuCV", cv::FONT_HERSHEY_SIMPLEX, 2.3, 5, &baseline);
                int targetH = static_cast<int>(std::lround(1.45 * textSize.height));
                double scale = static_cast<double>(targetH) / titleDiscImg_.rows;
                if (scale > 0.0 && scale != 1.0) {
                    cv::resize(titleDiscImg_, titleDiscImg_, cv::Size(), scale, scale, cv::INTER_AREA);
                }
            }
        } else {
            std::cerr << "[Aviso] Arquivo 'disco.png' nao encontrado no diretorio atual nem no pai."
                      << " Menu sem icone de disco." << std::endl;
        }
    }

    ~RhythmGame() {
        releaseBgVideo();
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
            int noteCount = hasSelectedStage()
                                ? static_cast<int>(stages_[stageSelectSelected_].notes.size())
                                : static_cast<int>(targets_.size());
            int maxPossible = computeMaxPossibleScore(noteCount);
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
        if (gameMode_ == GameMode::STAGE) {
            footer += "   [[ / ]] Offset (" +
                      std::string(globalOffsetMs_ > 0 ? "+" : "") +
                      std::to_string(globalOffsetMs_) + " ms)";
        }
        cv::putText(frame, footer, cv::Point(25, frame.rows - 22),
                    cv::FONT_HERSHEY_SIMPLEX, 0.58, darkInk, 4, cv::LINE_AA);
        cv::putText(frame, footer, cv::Point(25, frame.rows - 22),
                    cv::FONT_HERSHEY_SIMPLEX, 0.58, lightInk, 1, cv::LINE_AA);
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
            double currentTimeMs = stageEndGraceActive_
                                       ? (lastStageTimeMs_ + stageEndGraceElapsedMs_)
                                       : sound_.getMusicTimeMs();
            // Trilhas dos sliders ficam por baixo dos alvos; a bolinha do slider fica por cima.
            for (const auto& target : targets_) {
                if (target.isSlider() && !target.isCompleted() &&
                    (target.isVisible() || target.isHeadHit())) {
                    target.drawTrack(frame);
                }
            }
            for (const auto& target : targets_) {
                if (target.isSlider() && target.isHeadHit() && !target.isCompleted()) {
                    target.drawBall(frame, target.progressAt(currentTimeMs));
                }
            }
            // Ordem reversa para manter a proxima nota sempre desenhada por cima
            for (auto it = targets_.rbegin(); it != targets_.rend(); ++it) {
                auto& target = *it;
                if (target.isCompleted() || !target.isVisible()) continue;
                int appearTime = target.getTempoMs() - target.getDuracaoMs();
                double fraction = (currentTimeMs - appearTime) / static_cast<double>(target.getDuracaoMs());
                const bool approaching = fraction >= 0.0;  // ainda em previa quando falso
                bool inWindow = currentTimeMs >= (target.getTempoMs() - target.getDuracaoMs() * hitWindowRatio_) &&
                                currentTimeMs <= (target.getTempoMs() + kStageLateWindowMs);
                target.draw(frame, approaching, approaching && inWindow, std::clamp(fraction, 0.0, 1.0));
            }
        }
        if (gameMode_ == GameMode::STAGE) {
            renderTimingBar(frame);
            renderJudgeFlashes(frame);

            if (offsetNoticeVisible_) {
                const double ms = std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - offsetNoticeTime_).count();
                if (ms < 1500.0) {
                    drawToast(frame, offsetNotice_, frame.cols / 2, 90, cv::Scalar(120, 220, 255));
                } else {
                    offsetNoticeVisible_ = false;
                }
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
    void updateStage(double dt) {
        if (!stageMusicStarted_) return;

        double currentTimeMs = 0.0;
        if (!stageEndGraceActive_) {
            currentTimeMs = sound_.getMusicTimeMs();
            lastStageTimeMs_ = std::max(lastStageTimeMs_, currentTimeMs);
            if (sound_.isMusicFinished()) {
                stageEndGraceActive_ = true;
                stageEndGraceElapsedMs_ = 0.0;
            }
        } else {
            stageEndGraceElapsedMs_ += std::clamp(dt, 0.0, 0.1) * 1000.0;
            currentTimeMs = lastStageTimeMs_ + stageEndGraceElapsedMs_;
        }

        // Compensacao de latencia: offset positivo julga o jogador "um pouco antes".
        const double inputTimeMs = currentTimeMs - globalOffsetMs_;

        activateStageTargets(currentTimeMs);   // visual segue o relogio real da musica
        checkStageHits(inputTimeMs);
        updateSliders(inputTimeMs, dt);
        expireStageTargets(inputTimeMs);

        if (stageEndGraceActive_) {
            const bool allDone = std::all_of(targets_.begin(), targets_.end(),
                                             [](const Target& t) { return t.isCompleted(); });
            const double graceLimitMs = kStageLateWindowMs + std::max(0, globalOffsetMs_);
            if (allDone || stageEndGraceElapsedMs_ >= graceLimitMs) {
                for (auto& target : targets_) {
                    if (!target.isCompleted()) {
                        if (target.isSlider() && target.isHeadHit()) {
                            finishSlider(target);
                        } else {
                            registerMiss(target);
                        }
                    }
                }
                showResults();
            }
        }
    }

    void showResults() {
        releaseBgVideo();
        gameState_ = GameState::RESULTS;
        resultItems_.clear();
        resultItems_.push_back({"Jogar Novamente"});
        resultItems_.push_back({"Voltar ao Seletor"});
        resultSelected_ = 0;

        if (!hasSelectedStage()) return;

        StageInfo& stage = stages_[stageSelectSelected_];
        if (stage.notes.empty()) return;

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

        if (!hasSelectedStage()) {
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
                    sel.notes.empty() ? cv::Scalar(100, 120, 255) : cv::Scalar(220, 220, 220), 1, cv::LINE_AA);
        py += 32;
        cv::putText(frame, "Recorde: " + std::to_string(sel.bestScore) + "  [" + sel.bestRank + "]",
                    cv::Point(panelX + 16, py), cv::FONT_HERSHEY_SIMPLEX, 0.6,
                    cv::Scalar(220, 220, 220), 1, cv::LINE_AA);

        if (sel.notes.empty() && py + 34 < topY + panelH) {
            py += 34;
            cv::putText(frame, "Sem beatmap.csv (use o Gravador)",
                        cv::Point(panelX + 16, py), cv::FONT_HERSHEY_SIMPLEX, 0.52,
                        cv::Scalar(100, 180, 255), 1, cv::LINE_AA);
        }

        if (stageSelectNoticeVisible_) {
            double msSince = std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - stageSelectNoticeTime_).count();
            if (msSince < 2500.0) {
                drawToast(frame, stageSelectNotice_, frame.cols / 2, frame.rows - 68, cv::Scalar(100, 200, 255));
            } else {
                stageSelectNoticeVisible_ = false;
            }
        }

        drawCenteredText(frame, "[Setas/W-S] Navegar   [Enter/Espaco] Jogar   [ESC] Voltar",
                         frame.rows - 28, 0.65, cv::Scalar(220, 220, 220), 1);
    }

    void renderMainMenu(cv::Mat& frame) {
        dimBackground(frame, 0.50);

        if (!titleDiscImg_.empty()) {
            // Desenha o conjunto [titulo "OsuCV" + espaco + disco.png] centralizado horizontalmente em y = 85.
            int baseline = 0;
            cv::Size textSize = cv::getTextSize("OsuCV", cv::FONT_HERSHEY_SIMPLEX, 2.3, 5, &baseline);
            int textW = textSize.width;
            int textH = textSize.height;
            const int spacing = 18;
            int totalW = textW + spacing + titleDiscImg_.cols;
            int startX = (frame.cols - totalW) / 2;

            // Texto com contorno duplo (mesmo efeito de drawCenteredText original).
            cv::Point textOrg(startX, 85 + textH / 2);
            cv::putText(frame, "OsuCV", textOrg, cv::FONT_HERSHEY_SIMPLEX, 2.3,
                        cv::Scalar(255, 255, 255), 5, cv::LINE_AA);
            cv::putText(frame, "OsuCV", textOrg, cv::FONT_HERSHEY_SIMPLEX, 2.3,
                        cv::Scalar(20, 20, 25), 2, cv::LINE_AA);

            // Disco alinhado verticalmente ao centro do texto.
            int discX = startX + textW + spacing;
            int discY = 85 - titleDiscImg_.rows / 2;
            drawOverlayImage(frame, titleDiscImg_, discX, discY);
        } else {
            // Comportamento original sem a imagem.
            drawCenteredText(frame, "OsuCV", 85, 2.3, cv::Scalar(255, 255, 255), 5);
            drawCenteredText(frame, "OsuCV", 85, 2.3, cv::Scalar(20, 20, 25), 2);
        }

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

        if (!hasSelectedStage()) {
            drawCenteredText(frame, "[ESC] Voltar", frame.rows - 28, 0.65, cv::Scalar(220, 220, 220), 2);
            return;
        }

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
        if (gameMode_ == GameMode::STAGE) {
            cv::putText(frame,
                        "Perfect: " + std::to_string(perfectCount_) +
                        "  Great: " + std::to_string(greatCount_) +
                        "  Good: " + std::to_string(goodCount_),
                        cv::Point(leftX, cy), cv::FONT_HERSHEY_SIMPLEX, statScale,
                        cv::Scalar(0, 255, 255), 2, cv::LINE_AA);
            cy += step;
        }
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
    bool isRecorderNoteVisible(const BeatmapNote& note, int idx, int currentMs) const {
        if (idx == recorderSelectedNote_) return true;
        int endMs = note.slider ? std::max(note.tempoMs, note.fimMs) : note.tempoMs;
        return endMs >= currentMs - kRecorderPastWindowMs &&
               note.tempoMs <= currentMs + kRecorderFutureWindowMs;
    }

    static void onRecorderMouse(int event, int x, int y, int /*flags*/, void* userdata) {
        if (!userdata) return;
        RhythmGame* self = static_cast<RhythmGame*>(userdata);
        if (self->gameState_ != GameState::RECORDER || !self->recorderActive_) return;

        if (event == cv::EVENT_RBUTTONDOWN) {
            self->finishSliderNote();
            return;
        }
        if (event == cv::EVENT_LBUTTONDOWN && self->recorderSliderMode_) {
            self->addSliderPoint(x, y);
            return;
        }

        if (event == cv::EVENT_LBUTTONDOWN) {
            int idx = self->findNoteAt(x, y);
            if (idx >= 0) {
                self->recorderSelectedNote_ = idx;
                self->recorderDragging_ = true;
                const BeatmapNote& n = self->recorderNotes_[idx];
                self->recorderDragOffset_ = cv::Point(n.x - self->toBeatmapX(x),
                                                      n.y - self->toBeatmapY(y));
            } else {
                self->recorderSelectedNote_ = -1;
                self->recorderDragging_ = false;
                self->addRecorderNote(x, y);
            }
        } else if (event == cv::EVENT_LBUTTONUP) {
            self->recorderDragging_ = false;
        } else if (event == cv::EVENT_MOUSEMOVE && self->recorderDragging_) {
            self->dragSelectedNoteTo(x, y);
        }
    }

    // Encontra o indice da nota visivel mais proxima do ponto (x,y) em coordenadas de tela.
    int findNoteAt(int x, int y) const {
        const int currentMs = static_cast<int>(std::lround(sound_.getMusicTimeMs()));
        const cv::Point pt(toBeatmapX(x), toBeatmapY(y));
        int bestIdx = -1;
        double bestDist = static_cast<double>(kRecorderNoteRadius);
        for (size_t i = 0; i < recorderNotes_.size(); ++i) {
            if (!isRecorderNoteVisible(recorderNotes_[i], static_cast<int>(i), currentMs)) continue;
            cv::Point npt(recorderNotes_[i].x, recorderNotes_[i].y);
            double dist = cv::norm(pt - npt);
            if (dist < bestDist) {
                bestDist = dist;
                bestIdx = static_cast<int>(i);
            }
        }
        return bestIdx;
    }

    // Move a nota selecionada para a posicao do mouse (em coords de tela), respeitando o snap de grade.
    void dragSelectedNoteTo(int screenX, int screenY) {
        if (recorderSelectedNote_ < 0 ||
            recorderSelectedNote_ >= static_cast<int>(recorderNotes_.size())) return;

        BeatmapNote& n = recorderNotes_[recorderSelectedNote_];
        cv::Point target(toBeatmapX(screenX) + recorderDragOffset_.x,
                         toBeatmapY(screenY) + recorderDragOffset_.y);
        target = snapBeatmapPoint(target);

        const int appliedDx = target.x - n.x;
        const int appliedDy = target.y - n.y;
        if (appliedDx == 0 && appliedDy == 0) return;

        n.x = target.x;
        n.y = target.y;
        for (auto& p : n.caminho) {
            p.first = std::clamp(p.first + appliedDx, 0, kBeatmapRefWidth);
            p.second = std::clamp(p.second + appliedDy, 0, kBeatmapRefHeight);
        }
        if (!n.caminho.empty()) {
            n.caminho.front() = {n.x, n.y};
        }
        recorderDirty_ = true;
    }

    // Deleta a nota selecionada, se houver.
    void deleteSelectedNote() {
        if (recorderSelectedNote_ < 0 ||
            recorderSelectedNote_ >= static_cast<int>(recorderNotes_.size())) return;
        recorderNotes_.erase(recorderNotes_.begin() + recorderSelectedNote_);
        recorderSelectedNote_ = -1;
        recorderDragging_ = false;
        recorderDirty_ = true;
        sound_.playPop();
    }

    void setRecorderNotice(const std::string& msg) {
        recorderNotice_ = msg;
        recorderNoticeTime_ = std::chrono::steady_clock::now();
        recorderNoticeVisible_ = true;
    }

    cv::Point snapBeatmapPoint(cv::Point p) const {
        if (recorderGridSnap_) {
            p.x = ((p.x + kRecorderGridSnap / 2) / kRecorderGridSnap) * kRecorderGridSnap;
            p.y = ((p.y + kRecorderGridSnap / 2) / kRecorderGridSnap) * kRecorderGridSnap;
        }
        p.x = std::clamp(p.x, 0, kBeatmapRefWidth);
        p.y = std::clamp(p.y, 0, kBeatmapRefHeight);
        return p;
    }

    void toggleSliderMode() {
        if (recorderSliderMode_) {
            cancelSliderNote();
            recorderSliderMode_ = false;
            setRecorderNotice("Modo slider desligado");
        } else {
            recorderSliderMode_ = true;
            recorderSelectedNote_ = -1;
            recorderDragging_ = false;
            setRecorderNotice("Modo slider: clique esq. para pontos, Enter ou clique dir. fecha");
        }
    }

    // Clique esquerdo no modo slider: o primeiro ponto define a cabeca e o instante de inicio.
    void addSliderPoint(int x, int y) {
        if (gameState_ != GameState::RECORDER || !recorderActive_) return;

        const cv::Point p = snapBeatmapPoint(cv::Point(toBeatmapX(x), toBeatmapY(y)));
        if (recorderSliderPath_.empty()) {
            recorderSliderStartMs_ = std::max(0, static_cast<int>(std::lround(sound_.getMusicTimeMs())));
        } else if (recorderSliderPath_.back() == p) {
            return;  // ponto repetido
        }
        recorderSliderPath_.push_back(p);

        recorderFlashPos_ = cv::Point(mapBeatmapX(p.x), mapBeatmapY(p.y));
        recorderFlashTime_ = std::chrono::steady_clock::now();
        recorderHasFlash_ = true;
    }

    // Fecha o slider: o instante atual da musica vira o fim do slider.
    void finishSliderNote() {
        if (!recorderSliderMode_) return;
        if (recorderSliderPath_.size() < 2) {
            setRecorderNotice("Slider precisa de pelo menos 2 pontos");
            return;
        }
        const int endMs = std::max(0, static_cast<int>(std::lround(sound_.getMusicTimeMs())));
        if (endMs <= recorderSliderStartMs_) {
            setRecorderNotice("Slider muito curto: deixe a musica avancar");
            return;
        }

        BeatmapNote note;
        note.tempoMs = recorderSliderStartMs_;
        note.x = recorderSliderPath_.front().x;
        note.y = recorderSliderPath_.front().y;
        note.duracaoMs = recorderDurationMs_;
        note.slider = true;
        note.fimMs = endMs;
        for (const auto& p : recorderSliderPath_) {
            note.caminho.emplace_back(p.x, p.y);
        }
        recorderNotes_.push_back(note);
        recorderDirty_ = true;

        setRecorderNotice("Slider adicionado (" + std::to_string(recorderSliderPath_.size()) + " pontos)");
        recorderSliderPath_.clear();
    }

    void cancelSliderNote() {
        if (!recorderSliderPath_.empty()) {
            recorderSliderPath_.clear();
            setRecorderNotice("Slider em edicao cancelado");
        }
    }

    void addRecorderNote(int x, int y) {
        if (gameState_ != GameState::RECORDER || !recorderActive_) return;
        double currentTimeMs = sound_.getMusicTimeMs();
        cv::Point snapped = snapBeatmapPoint(cv::Point(toBeatmapX(x), toBeatmapY(y)));

        BeatmapNote note;
        note.tempoMs = std::max(0, static_cast<int>(std::lround(currentTimeMs)));
        note.x = snapped.x;
        note.y = snapped.y;
        note.duracaoMs = recorderDurationMs_;
        recorderNotes_.push_back(note);
        recorderDirty_ = true;

        recorderFlashPos_ = cv::Point(mapBeatmapX(snapped.x), mapBeatmapY(snapped.y));
        recorderFlashTime_ = std::chrono::steady_clock::now();
        recorderHasFlash_ = true;
    }

    void renderRecorder(cv::Mat& frame) {
        const double currentTimeMs = sound_.getMusicTimeMs();
        const int currentMs = static_cast<int>(std::lround(currentTimeMs));
        const double durationMs = sound_.getMusicDurationMs();

        // Barra de progresso real da musica
        const int barX = 25;
        const int barW = std::max(100, frame.cols - 50);
        const int barY = 118;
        const int barH = 10;
        cv::rectangle(frame, cv::Rect(barX, barY, barW, barH), cv::Scalar(45, 50, 65), -1, cv::LINE_AA);
        double progress = (durationMs > 0.0)
                              ? std::clamp(currentTimeMs / durationMs, 0.0, 1.0)
                              : std::fmod(currentTimeMs / 60000.0, 1.0);
        int fillW = static_cast<int>(std::lround(barW * progress));
        if (fillW > 0) {
            cv::rectangle(frame, cv::Rect(barX, barY, fillW, barH), cv::Scalar(0, 210, 255), -1, cv::LINE_AA);
        }
        cv::rectangle(frame, cv::Rect(barX, barY, barW, barH), cv::Scalar(140, 160, 185), 1, cv::LINE_AA);

        // Marcacoes das notas na barra de progresso (quando a duracao esta disponivel)
        if (durationMs > 0.0) {
            for (const auto& note : recorderNotes_) {
                int nx = barX + static_cast<int>(std::lround(
                    std::clamp(note.tempoMs / durationMs, 0.0, 1.0) * barW));
                cv::line(frame, cv::Point(nx, barY - 2), cv::Point(nx, barY + barH + 2),
                         cv::Scalar(255, 255, 255), 1, cv::LINE_AA);
            }
        }

        // Notas visiveis na janela temporal ao redor do instante atual
        for (size_t i = 0; i < recorderNotes_.size(); ++i) {
            const auto& note = recorderNotes_[i];
            if (!isRecorderNoteVisible(note, static_cast<int>(i), currentMs)) continue;

            cv::Point pt(mapBeatmapX(note.x), mapBeatmapY(note.y));
            if (note.slider && note.caminho.size() >= 2) {
                std::vector<cv::Point> poly;
                poly.reserve(note.caminho.size());
                for (const auto& p : note.caminho) {
                    poly.emplace_back(mapBeatmapX(p.first), mapBeatmapY(p.second));
                }
                cv::polylines(frame, std::vector<std::vector<cv::Point>>{poly}, false,
                              cv::Scalar(120, 90, 50), 4, cv::LINE_AA);
            }
            bool selected = (static_cast<int>(i) == recorderSelectedNote_);
            cv::Scalar color = selected ? cv::Scalar(0, 255, 255) : cv::Scalar(0, 200, 255);
            int outerR = selected ? 28 : 22;
            int innerR = selected ? 8 : 6;
            int thick = selected ? 3 : 2;
            cv::circle(frame, pt, outerR, color, thick, cv::LINE_AA);
            cv::circle(frame, pt, innerR, color, -1, cv::LINE_AA);
            cv::putText(frame, std::to_string(static_cast<int>(i) + 1),
                        cv::Point(pt.x - 8, pt.y + 6),
                        cv::FONT_HERSHEY_SIMPLEX, 0.5, cv::Scalar(255, 255, 255), 1, cv::LINE_AA);
        }

        if (recorderSliderMode_ && !recorderSliderPath_.empty()) {
            std::vector<cv::Point> poly;
            poly.reserve(recorderSliderPath_.size());
            for (const auto& p : recorderSliderPath_) {
                poly.emplace_back(mapBeatmapX(p.x), mapBeatmapY(p.y));
            }
            if (poly.size() >= 2) {
                cv::polylines(frame, std::vector<std::vector<cv::Point>>{poly}, false,
                              cv::Scalar(0, 200, 255), 3, cv::LINE_AA);
            }
            for (const auto& p : poly) {
                cv::circle(frame, p, 7, cv::Scalar(0, 200, 255), -1, cv::LINE_AA);
            }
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
        if (recorderSliderMode_) status += " [SLIDER]";

        std::string timeLabel = formatTimeMmSs(currentTimeMs);
        if (durationMs > 0.0) {
            timeLabel += " / " + formatTimeMmSs(durationMs);
        }
        timeLabel += " (" + std::to_string(currentMs) + " ms)";

        cv::putText(frame, "GRAVADOR DE BEATMAP" + status, cv::Point(25, 38),
                    cv::FONT_HERSHEY_SIMPLEX, 0.95, cv::Scalar(255, 255, 255), 2, cv::LINE_AA);
        cv::putText(frame, "Fase: " + recorderStageId_ + "   Tempo: " + timeLabel,
                    cv::Point(25, 70), cv::FONT_HERSHEY_SIMPLEX, 0.62, cv::Scalar(220, 220, 220), 1, cv::LINE_AA);
        cv::putText(frame, "Duracao: " + std::to_string(recorderDurationMs_) + " ms   Notas: " +
                    std::to_string(recorderNotes_.size()) +
                    "   Selecionada: " + (recorderSelectedNote_ >= 0
                        ? std::to_string(recorderSelectedNote_ + 1) : std::string("-")) +
                    "   Grid: " + std::string(recorderGridSnap_ ? "ON" : "OFF"),
                    cv::Point(25, 98), cv::FONT_HERSHEY_SIMPLEX, 0.62, cv::Scalar(220, 220, 220), 1, cv::LINE_AA);

        if (recorderNoticeVisible_) {
            double msSince = std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - recorderNoticeTime_).count();
            if (msSince < 2200.0) {
                drawToast(frame, recorderNotice_, frame.cols / 2, frame.rows - 86, cv::Scalar(100, 200, 255));
            } else {
                recorderNoticeVisible_ = false;
            }
        }

        const std::string line1 = "[Clique] Nota/Arrastar | [T] Slider | [G] Grid | [A/D ou Setas] Seek +/-0.5s | [Espaco] Pausa";
        const std::string line2 = "[1/2/3] Duracao | [+/-] Ajusta | [Z] Desfaz | [Del/Backspace/X] Deletar | [S] Salva | [ESC] Sai";
        cv::putText(frame, line1, cv::Point(25, frame.rows - 42), cv::FONT_HERSHEY_SIMPLEX, 0.50,
                    cv::Scalar(20, 20, 25), 3, cv::LINE_AA);
        cv::putText(frame, line1, cv::Point(25, frame.rows - 42), cv::FONT_HERSHEY_SIMPLEX, 0.50,
                    cv::Scalar(225, 225, 225), 1, cv::LINE_AA);
        cv::putText(frame, line2, cv::Point(25, frame.rows - 18), cv::FONT_HERSHEY_SIMPLEX, 0.50,
                    cv::Scalar(20, 20, 25), 3, cv::LINE_AA);
        cv::putText(frame, line2, cv::Point(25, frame.rows - 18), cv::FONT_HERSHEY_SIMPLEX, 0.50,
                    cv::Scalar(225, 225, 225), 1, cv::LINE_AA);
    }

    bool saveRecorderBeatmap() {
        if (recorderNotes_.empty()) {
            std::cout << "[Recorder] Nenhuma nota gravada; beatmap.csv nao foi alterado." << std::endl;
            return false;
        }
        std::sort(recorderNotes_.begin(), recorderNotes_.end(),
                  [](const BeatmapNote& a, const BeatmapNote& b) { return a.tempoMs < b.tempoMs; });
        recorderSelectedNote_ = -1;
        recorderDragging_ = false;

        fs::path dir = resolveSongsDir() / recorderStageId_;
        fs::path path = dir / "beatmap.csv";
        std::ofstream file(path, std::ios::trunc);
        if (!file.is_open()) {
            std::cerr << "[Recorder] Nao foi possivel salvar " << path << std::endl;
            return false;
        }
        file << "tempo_ms,x,y,duracao_ms,tipo,fim_ms,caminho\n";
        for (const auto& n : recorderNotes_) {
            file << n.tempoMs << "," << n.x << "," << n.y << "," << n.duracaoMs;
            if (n.slider) {
                file << ",slider," << n.fimMs << ",";
                for (size_t k = 0; k < n.caminho.size(); ++k) {
                    if (k > 0) file << ";";
                    file << n.caminho[k].first << ":" << n.caminho[k].second;
                }
            } else {
                file << ",circle,,";
            }
            file << "\n";
        }
        recorderDirty_ = false;
        std::cout << "[Recorder] Beatmap salvo em " << path << " (" << recorderNotes_.size() << " notas)" << std::endl;
        loadStages();
        return true;
    }

    void stopRecorder(GameState nextState, const std::string& preferredStageId = "") {
        sound_.stopMusic();
        cv::setMouseCallback(windowName_, nullptr, nullptr);
        recorderActive_ = false;
        recorderDirty_ = false;
        recorderSliderMode_ = false;
        recorderSliderPath_.clear();
        recorderPaused_ = false;
        recorderHasFlash_ = false;
        recorderNoticeVisible_ = false;
        recorderSelectedNote_ = -1;
        recorderDragging_ = false;

        if (nextState == GameState::STAGE_SELECT) {
            enterStageSelect(preferredStageId);
        } else {
            gameState_ = nextState;
        }
    }

    // ================= Calibracao de cor =================
    CalibrationLayout computeCalibrationLayout() const {
        CalibrationLayout l;
        l.panelW = std::clamp(frameWidth_ / 3, 260, std::max(260, frameWidth_ - 160));
        l.panelX = std::max(0, frameWidth_ - l.panelW);
        l.previewTop = 78;
        l.previewMaxH = std::clamp(frameHeight_ / 5, 50, 110);
        l.slidersTop = l.previewTop + l.previewMaxH + 30;
        l.footerTop = std::max(l.slidersTop + 170, frameHeight_ - 96);
        l.sliderH = 16;
        int availSlidersH = std::max(170, l.footerTop - 16 - l.slidersTop);
        l.sliderStep = std::clamp(availSlidersH / 5, 34, 68);
        return l;
    }

    void rebuildCalibrationSliders() {
        CalibrationLayout l = computeCalibrationLayout();
        int sliderW = std::max(120, l.panelW - 44);
        int sliderX = l.panelX + 22;

        bool single = tracker_.getUseSingleHueRange();

        cal_.sliders[0].rect = cv::Rect(sliderX, l.slidersTop, sliderW, l.sliderH);
        cal_.sliders[0].label = single ? "H Min" : "H Baixo Max";
        cal_.sliders[0].minVal = 0.0;
        cal_.sliders[0].maxVal = 180.0;
        cal_.sliders[0].step = 1.0;
        cal_.sliders[0].value = single ? tracker_.getHSingleMin() : tracker_.getHLowMax();

        cal_.sliders[1].rect = cv::Rect(sliderX, l.slidersTop + l.sliderStep, sliderW, l.sliderH);
        cal_.sliders[1].label = single ? "H Max" : "H Alto Min";
        cal_.sliders[1].minVal = 0.0;
        cal_.sliders[1].maxVal = 180.0;
        cal_.sliders[1].step = 1.0;
        cal_.sliders[1].value = single ? tracker_.getHSingleMax() : tracker_.getHHighMin();

        cal_.sliders[2].rect = cv::Rect(sliderX, l.slidersTop + 2 * l.sliderStep, sliderW, l.sliderH);
        cal_.sliders[2].label = "Saturacao Min (S)";
        cal_.sliders[2].minVal = 0.0;
        cal_.sliders[2].maxVal = 255.0;
        cal_.sliders[2].step = 1.0;
        cal_.sliders[2].value = tracker_.getSMin();

        cal_.sliders[3].rect = cv::Rect(sliderX, l.slidersTop + 3 * l.sliderStep, sliderW, l.sliderH);
        cal_.sliders[3].label = "Brilho Min (V)";
        cal_.sliders[3].minVal = 0.0;
        cal_.sliders[3].maxVal = 255.0;
        cal_.sliders[3].step = 1.0;
        cal_.sliders[3].value = tracker_.getVMin();

        cal_.sliders[4].rect = cv::Rect(sliderX, l.slidersTop + 4 * l.sliderStep, sliderW, l.sliderH);
        cal_.sliders[4].label = "Area Minima (px)";
        cal_.sliders[4].minVal = 50.0;
        cal_.sliders[4].maxVal = 5000.0;
        cal_.sliders[4].step = 50.0;
        cal_.sliders[4].value = tracker_.getMinArea();

        cal_.selectedSlider = std::clamp(cal_.selectedSlider, 0, 4);
    }

    void enterCalibration() {
        releaseBgVideo();
        gameState_ = GameState::CALIBRATION;
        cal_ = CalibrationUI{};
        rebuildCalibrationSliders();
        cv::setMouseCallback(windowName_, onCalibrationMouse, this);
        cal_.message = "Clique no objeto para auto-calibrar";
        cal_.messageTime = std::chrono::steady_clock::now();
        cal_.messageVisible = true;
    }

    void exitCalibration() {
        tracker_.saveConfig("tracker_config.txt");
        cv::setMouseCallback(windowName_, nullptr, nullptr);
        gameState_ = GameState::MAIN_MENU;
    }

    static void onCalibrationMouse(int event, int x, int y, int /*flags*/, void* userdata) {
        if (!userdata) return;
        RhythmGame* self = static_cast<RhythmGame*>(userdata);
        self->handleCalibrationMouse(event, x, y);
    }

    void handleCalibrationMouse(int event, int x, int y) {
        if (gameState_ != GameState::CALIBRATION) return;

        if (event == cv::EVENT_LBUTTONDOWN) {
            for (int i = 0; i < 5; ++i) {
                cv::Rect hitRect(cal_.sliders[i].rect.x,
                                 cal_.sliders[i].rect.y - 6,
                                 cal_.sliders[i].rect.width,
                                 cal_.sliders[i].rect.height + 12);
                if (hitRect.contains(cv::Point(x, y))) {
                    cal_.selectedSlider = i;
                    cal_.dragging = true;
                    cal_.dragSlider = i;
                    updateSliderFromMouse(i, x);
                    return;
                }
            }

            CalibrationLayout l = computeCalibrationLayout();
            if (x < l.panelX && !lastCleanFrame_.empty()) {
                tracker_.calibrateFromPoint(lastCleanFrame_, cv::Point(x, y), 10);
                rebuildCalibrationSliders();
                savePendingConfig();
                sound_.playPop();
                cal_.flashPoint = cv::Point(x, y);
                cal_.flashActive = true;
                cal_.flashTime = std::chrono::steady_clock::now();
                cal_.message = "Auto-calibrado e salvo em tracker_config.txt!";
                cal_.messageTime = std::chrono::steady_clock::now();
                cal_.messageVisible = true;
            }
        } else if (event == cv::EVENT_MOUSEMOVE && cal_.dragging && cal_.dragSlider >= 0) {
            updateSliderFromMouse(cal_.dragSlider, x);
        } else if (event == cv::EVENT_LBUTTONUP) {
            if (cal_.dragging) {
                cal_.dragging = false;
                cal_.dragSlider = -1;
                savePendingConfig();
            }
        }
    }

    void updateSliderFromMouse(int sliderIdx, int mouseX) {
        auto& s = cal_.sliders[sliderIdx];
        double t = static_cast<double>(mouseX - s.rect.x) / std::max(1, s.rect.width);
        t = std::clamp(t, 0.0, 1.0);
        double val = std::lround(s.minVal + t * (s.maxVal - s.minVal));
        s.value = std::clamp(val, s.minVal, s.maxVal);
        applySliderValue(sliderIdx, s.value);
    }

    void applySliderValue(int sliderIdx, double val) {
        int iv = static_cast<int>(std::lround(val));
        bool single = tracker_.getUseSingleHueRange();
        switch (sliderIdx) {
            case 0:
                if (single) {
                    tracker_.setHSingleMin(iv);
                    if (iv > tracker_.getHSingleMax()) {
                        tracker_.setHSingleMax(iv);
                        cal_.sliders[1].value = static_cast<double>(iv);
                    }
                } else {
                    tracker_.setHLowMax(iv);
                }
                break;
            case 1:
                if (single) {
                    tracker_.setHSingleMax(iv);
                    if (iv < tracker_.getHSingleMin()) {
                        tracker_.setHSingleMin(iv);
                        cal_.sliders[0].value = static_cast<double>(iv);
                    }
                } else {
                    tracker_.setHHighMin(iv);
                }
                break;
            case 2: tracker_.setSMin(iv); break;
            case 3: tracker_.setVMin(iv); break;
            case 4: tracker_.setMinArea(val); break;
        }
    }

    void savePendingConfig() {
        tracker_.saveConfig("tracker_config.txt");
    }

    void renderCalibration(cv::Mat& frame) {
        tracker_.draw(frame);

        CalibrationLayout l = computeCalibrationLayout();

        cv::rectangle(frame, cv::Rect(l.panelX, 0, l.panelW, frame.rows), cv::Scalar(20, 25, 35), -1, cv::LINE_AA);
        cv::rectangle(frame, cv::Rect(l.panelX, 0, l.panelW, frame.rows), cv::Scalar(80, 100, 130), 2, cv::LINE_AA);

        cv::putText(frame, "CALIBRACAO DE COR", cv::Point(l.panelX + 16, 34),
                    cv::FONT_HERSHEY_SIMPLEX, 0.72, cv::Scalar(255, 255, 255), 2, cv::LINE_AA);

        std::string modeLabel = tracker_.getUseSingleHueRange() ? " [Unica]" : " [Dupla]";
        std::string statusText = (tracker_.isDetected() ? "DETECTADO" : "NAO DETECTADO") + modeLabel;
        cv::Scalar statusColor = tracker_.isDetected() ? cv::Scalar(0, 255, 0) : cv::Scalar(0, 80, 255);
        cv::putText(frame, statusText, cv::Point(l.panelX + 16, 62),
                    cv::FONT_HERSHEY_SIMPLEX, 0.56, statusColor, 2, cv::LINE_AA);

        // Preview da mascara do frame inteiro (nao recortada pela ROI de rastreamento)
        cv::Mat mask;
        if (!lastCleanFrame_.empty()) {
            tracker_.computeFullMask(lastCleanFrame_, mask);
        } else {
            mask = tracker_.getMask();
        }
        if (!mask.empty() && mask.cols > 0 && mask.rows > 0) {
            int maxW = std::max(1, l.panelW - 32);
            int previewW = maxW;
            int previewH = static_cast<int>(std::lround(previewW * static_cast<double>(mask.rows) / mask.cols));
            if (previewH > l.previewMaxH) {
                previewH = l.previewMaxH;
                previewW = static_cast<int>(std::lround(previewH * static_cast<double>(mask.cols) / mask.rows));
            }
            previewW = std::clamp(previewW, 1, maxW);
            previewH = std::clamp(previewH, 1, l.previewMaxH);

            int px = l.panelX + (l.panelW - previewW) / 2;
            int py = l.previewTop + (l.previewMaxH - previewH) / 2;

            if (px >= 0 && py >= 0 && px + previewW <= frame.cols && py + previewH <= frame.rows) {
                cv::Mat maskBgr, maskResized;
                cv::cvtColor(mask, maskBgr, cv::COLOR_GRAY2BGR);
                cv::resize(maskBgr, maskResized, cv::Size(previewW, previewH), 0, 0, cv::INTER_NEAREST);
                maskResized.copyTo(frame(cv::Rect(px, py, previewW, previewH)));
                cv::rectangle(frame, cv::Rect(px, py, previewW, previewH), cv::Scalar(100, 130, 160), 1, cv::LINE_AA);
            }
        }

        for (int i = 0; i < 5; ++i) {
            const auto& s = cal_.sliders[i];
            bool active = (i == cal_.selectedSlider);
            bool dragging = (cal_.dragSlider == i);

            cv::rectangle(frame, s.rect, cv::Scalar(60, 70, 90), -1, cv::LINE_AA);
            cv::rectangle(frame, s.rect,
                          (active || dragging) ? cv::Scalar(150, 255, 200) : cv::Scalar(100, 130, 160),
                          1, cv::LINE_AA);

            double t = (s.value - s.minVal) / std::max(1.0, s.maxVal - s.minVal);
            t = std::clamp(t, 0.0, 1.0);
            int fillW = static_cast<int>(std::lround(s.rect.width * t));
            if (fillW > 0) {
                cv::rectangle(frame, cv::Rect(s.rect.x, s.rect.y, fillW, s.rect.height),
                              (active || dragging) ? cv::Scalar(0, 255, 150) : cv::Scalar(0, 150, 255),
                              -1, cv::LINE_AA);
            }

            std::string valText = s.label + ": " + std::to_string(static_cast<int>(std::lround(s.value)));
            cv::putText(frame, valText, cv::Point(s.rect.x, s.rect.y - 6),
                        cv::FONT_HERSHEY_SIMPLEX, 0.48, cv::Scalar(225, 225, 225), 1, cv::LINE_AA);

            if (active && !dragging) {
                cv::rectangle(frame, s.rect, cv::Scalar(255, 255, 0), 2, cv::LINE_AA);
            }
        }

        int fy = l.footerTop;
        cv::putText(frame, "Cima/Baixo: selecionar slider", cv::Point(l.panelX + 16, fy),
                    cv::FONT_HERSHEY_SIMPLEX, 0.46, cv::Scalar(180, 180, 180), 1, cv::LINE_AA);
        cv::putText(frame, "Esq/Dir: ajustar valor", cv::Point(l.panelX + 16, fy + 18),
                    cv::FONT_HERSHEY_SIMPLEX, 0.46, cv::Scalar(180, 180, 180), 1, cv::LINE_AA);
        cv::putText(frame, "T: faixa dupla/unica  R: padrao", cv::Point(l.panelX + 16, fy + 36),
                    cv::FONT_HERSHEY_SIMPLEX, 0.46, cv::Scalar(180, 180, 180), 1, cv::LINE_AA);
        cv::putText(frame, "Clique video: auto-calibrar  ESC: sair", cv::Point(l.panelX + 16, fy + 54),
                    cv::FONT_HERSHEY_SIMPLEX, 0.46, cv::Scalar(180, 180, 180), 1, cv::LINE_AA);

        if (cal_.flashActive) {
            double msSince = std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - cal_.flashTime).count();
            if (msSince < 180.0) {
                cv::circle(frame, cal_.flashPoint, 30, cv::Scalar(0, 255, 0), 3, cv::LINE_AA);
            } else {
                cal_.flashActive = false;
            }
        }

        if (cal_.messageVisible) {
            double msSince = std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - cal_.messageTime).count();
            if (msSince < 2500.0) {
                drawToast(frame, cal_.message, l.panelX / 2, frame.rows - 32, cv::Scalar(0, 255, 150));
            } else {
                cal_.messageVisible = false;
            }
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

            cv::Mat webcamFrame;
            cap_ >> webcamFrame;
            if (webcamFrame.empty()) {
                throw std::runtime_error("Perda de conexao com a webcam: frame vazio recebido durante o jogo.");
            }

            // O tracker recebe a webcam espelhada para movimento natural (esquerda = esquerda).
            cv::Mat trackerFrame;
            cv::flip(webcamFrame, trackerFrame, 1);

            const bool useBgVideoNow = bgVideoActive_ &&
                (gameState_ == GameState::PLAYING ||
                 gameState_ == GameState::PAUSED ||
                 gameState_ == GameState::COUNTDOWN);

            if (useBgVideoNow) {
                if (gameState_ == GameState::PLAYING) {
                    bgVideoAccum_ += std::clamp(dt, 0.0, 0.1);
                    const double frameDur = 1.0 / std::max(1.0, bgVideoFps_);
                    cv::Mat latestRaw;
                    bool videoOk = true;
                    while (bgVideoAccum_ >= frameDur) {
                        bgVideoAccum_ -= frameDur;
                        if (!readNextBgVideoFrame(latestRaw)) {
                            std::cerr << "[BgVideo] Falha ao ler/reiniciar o video, voltando para webcam." << std::endl;
                            releaseBgVideo();
                            videoOk = false;
                            break;
                        }
                    }
                    if (videoOk && !latestRaw.empty()) {
                        cv::resize(latestRaw, lastBgFrame_, cv::Size(frameWidth_, frameHeight_));
                    }
                }

                if (bgVideoActive_ && !lastBgFrame_.empty()) {
                    lastBgFrame_.copyTo(frame);
                } else {
                    trackerFrame.copyTo(frame);
                }
            } else {
                frame = trackerFrame;
            }

            if (gameState_ == GameState::CALIBRATION) {
                trackerFrame.copyTo(lastCleanFrame_);
            }

            tracker_.update(trackerFrame);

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
                                        std::error_code ec;
                                        fs::path songsDir = resolveSongsDir();
                                        if (fs::exists(songsDir, ec) && !ec && fs::is_directory(songsDir, ec) && !ec) {
                                            for (const auto& entry : fs::directory_iterator(songsDir, ec)) {
                                                if (ec) break;
                                                std::error_code entryEc;
                                                if (entry.is_directory(entryEc) && !entryEc &&
                                                    fs::exists(entry.path() / "audio.mp3", entryEc) && !entryEc) {
                                                    recorderFolders_.push_back(entry.path().filename().string());
                                                }
                                            }
                                        }
                                        std::sort(recorderFolders_.begin(), recorderFolders_.end());
                                        recorderSelectSelected_ = 0;
                                    }
                                    break;
                                case 3:
                                    enterCalibration();
                                    break;
                                case 4:
                                    return;
                            }
                        } else if (isBackKey(key)) {
                            return;
                        } else if (key == 'c' || key == 'C') {
                            enterCalibration();
                        }
                    }
                    break;
                }

                case GameState::CALIBRATION: {
                    renderCalibration(frame);
                    if (key != -1) {
                        if (isUpKey(key)) {
                            cal_.selectedSlider = (cal_.selectedSlider > 0) ? cal_.selectedSlider - 1 : 4;
                            rebuildCalibrationSliders();
                        } else if (isDownKey(key)) {
                            cal_.selectedSlider = (cal_.selectedSlider < 4) ? cal_.selectedSlider + 1 : 0;
                            rebuildCalibrationSliders();
                        } else if (isLeftKey(key)) {
                            auto& s = cal_.sliders[cal_.selectedSlider];
                            s.value = std::clamp(s.value - s.step, s.minVal, s.maxVal);
                            applySliderValue(cal_.selectedSlider, s.value);
                            savePendingConfig();
                        } else if (isRightKey(key)) {
                            auto& s = cal_.sliders[cal_.selectedSlider];
                            s.value = std::clamp(s.value + s.step, s.minVal, s.maxVal);
                            applySliderValue(cal_.selectedSlider, s.value);
                            savePendingConfig();
                        } else if (key == 't' || key == 'T') {
                            tracker_.setUseSingleHueRange(!tracker_.getUseSingleHueRange());
                            rebuildCalibrationSliders();
                            savePendingConfig();
                        } else if (key == 'r' || key == 'R') {
                            tracker_.resetCalibration();
                            rebuildCalibrationSliders();
                            savePendingConfig();
                        } else if (isBackKey(key)) {
                            exitCalibration();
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
                            stageSelectNoticeVisible_ = false;
                            playStagePreview(stages_[stageSelectSelected_]);
                        } else if (!stages_.empty() && isDownKey(key)) {
                            stageSelectSelected_ = (stageSelectSelected_ + 1) % static_cast<int>(stages_.size());
                            stageSelectNoticeVisible_ = false;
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
                                        releaseBgVideo();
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

                    if (gameMode_ == GameMode::STAGE && key != -1) {
                        if (key == '[') adjustOffset(-kOffsetStepMs);
                        else if (key == ']') adjustOffset(kOffsetStepMs);
                    }

                    if (gameMode_ == GameMode::TUTORIAL) {
                        updateTutorial(dt);
                    } else {
                        updateStage(dt);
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
                        int topY = 110;
                        int rowH = 42;
                        int availH = std::max(rowH, frame.rows - topY - 70);
                        int visible = std::max(1, availH / rowH);
                        int maxStart = std::max(0, static_cast<int>(recorderFolders_.size()) - visible);
                        int start = std::clamp(recorderSelectSelected_ - visible / 2, 0, maxStart);

                        for (int i = 0; i < visible && (start + i) < static_cast<int>(recorderFolders_.size()); ++i) {
                            int idx = start + i;
                            bool active = (idx == recorderSelectSelected_);
                            cv::Scalar color = active ? cv::Scalar(120, 255, 140) : cv::Scalar(210, 210, 210);
                            cv::putText(frame, (active ? "> " : "  ") + recorderFolders_[idx],
                                        cv::Point(80, topY + i * rowH),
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
                            fs::path stageDir = resolveSongsDir() / selectedId;
                            fs::path audioPath = stageDir / "audio.mp3";
                            menuBgmActive_ = false;
                            if (sound_.loadMusic(audioPath.string(), false)) {
                                recorderStageId_ = selectedId;
                                recorderNotes_.clear();
                                std::error_code fileEc;
                                fs::path existingBeatmap = stageDir / "beatmap.csv";
                                if (fs::exists(existingBeatmap, fileEc) && !fileEc) {
                                    parseBeatmapCsv(existingBeatmap, recorderNotes_);
                                }
                                recorderDurationMs_ = 1000;
                                recorderActive_ = true;
                                recorderDirty_ = false;
                                recorderSliderMode_ = false;
                                recorderSliderPath_.clear();
                                recorderPaused_ = false;
                                recorderHasFlash_ = false;
                                recorderSelectedNote_ = -1;
                                recorderDragging_ = false;
                                if (!recorderNotes_.empty()) {
                                    setRecorderNotice("Carregadas " + std::to_string(recorderNotes_.size()) + " notas existentes");
                                } else {
                                    recorderNoticeVisible_ = false;
                                }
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
                        if (recorderDirty_ && !recorderNotes_.empty()) {
                            saveRecorderBeatmap();
                        }
                        stopRecorder(GameState::STAGE_SELECT, recorderStageId_);
                        break;
                    }
                    renderRecorder(frame);

                    if (key != -1) {
                        if (key == ' ') {
                            recorderPaused_ = !recorderPaused_;
                            if (recorderPaused_) sound_.pauseMusic();
                            else sound_.resumeMusic();
                        } else if (key == 'z' || key == 'Z') {
                            if (!recorderNotes_.empty()) {
                                recorderNotes_.pop_back();
                                if (recorderSelectedNote_ >= static_cast<int>(recorderNotes_.size())) {
                                    recorderSelectedNote_ = static_cast<int>(recorderNotes_.size()) - 1;
                                }
                                recorderDragging_ = false;
                                recorderDirty_ = true;
                                sound_.playPop();
                            }
                        } else if (isDeleteKey(key) || isBackspaceKey(key) || key == 'x' || key == 'X') {
                            if (recorderSelectedNote_ >= 0 &&
                                recorderSelectedNote_ < static_cast<int>(recorderNotes_.size())) {
                                deleteSelectedNote();
                            } else if (!recorderNotes_.empty()) {
                                recorderNotes_.pop_back();
                                recorderSelectedNote_ = -1;
                                recorderDragging_ = false;
                                recorderDirty_ = true;
                                sound_.playPop();
                            }
                        } else if (key == 's' || key == 'S') {
                            if (recorderNotes_.empty()) {
                                setRecorderNotice("Grave ao menos uma nota antes de salvar!");
                            } else {
                                saveRecorderBeatmap();
                                stopRecorder(GameState::STAGE_SELECT, recorderStageId_);
                            }
                        } else if (isBackKey(key) && recorderSliderMode_ && !recorderSliderPath_.empty()) {
                            cancelSliderNote();
                        } else if (key == 't' || key == 'T') {
                            toggleSliderMode();
                        } else if ((key == 13 || key == 10) && recorderSliderMode_) {
                            finishSliderNote();
                        } else if (isBackKey(key)) {
                            // Auto-save ao sair apenas se houve modificacoes.
                            if (recorderDirty_ && !recorderNotes_.empty()) {
                                saveRecorderBeatmap();
                            }
                            stopRecorder(GameState::RECORDER_SELECT);
                        } else if (isLeftKey(key) || isRightKey(key)) {
                            double seekDelta = isLeftKey(key) ? -0.5 : 0.5;
                            double currentSec = sound_.getMusicTimeMs() / 1000.0;
                            sound_.seekMusic(currentSec + seekDelta);
                            recorderSelectedNote_ = -1;
                            recorderDragging_ = false;
                        } else if (key == 'g' || key == 'G') {
                            recorderGridSnap_ = !recorderGridSnap_;
                            setRecorderNotice(std::string("Grid snap: ") + (recorderGridSnap_ ? "ON" : "OFF"));
                        } else if (key == '1') {
                            recorderDurationMs_ = 1400;
                            recorderSelectedNote_ = -1;
                        } else if (key == '2') {
                            recorderDurationMs_ = 1000;
                            recorderSelectedNote_ = -1;
                        } else if (key == '3') {
                            recorderDurationMs_ = 700;
                            recorderSelectedNote_ = -1;
                        } else if (key == '+' || key == '=') {
                            recorderDurationMs_ = std::min(kRecorderMaxDurationMs, recorderDurationMs_ + 100);
                            recorderSelectedNote_ = -1;
                        } else if (key == '-') {
                            recorderDurationMs_ = std::max(100, recorderDurationMs_ - 100);
                            recorderSelectedNote_ = -1;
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