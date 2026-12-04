#pragma once

#include <opencv2/opencv.hpp>
#include <vector>
#include <string>
#include <chrono>
#include <stdexcept>
#include <iostream>
#include <algorithm>

#include "Target.hpp"
#include "RedTracker.hpp"
#include "Sound.hpp"

class RhythmGame {
private:
    enum class GameState { MENU, COUNTDOWN, PLAYING };

    struct MenuButton {
        cv::Point center;
        int radius;
        std::string text;
        double dwellSeconds = 0.0;
        bool selected = false;
    };

    cv::VideoCapture cap_;
    std::string windowName_;
    int frameWidth_;
    int frameHeight_;

    RedTracker tracker_;
    std::vector<Target> targets_;

    int activeTargetIndex_;
    bool pulseActive_;
    bool pulseAlreadyHit_;
    int score_;
    int misses_;

    SoundManager sound_;

    double beatInterval_ = 1.35;
    const double hitWindowRatio_ = 0.32;
    double currentBeatFraction_ = 0.0;

    GameState gameState_ = GameState::MENU;
    std::vector<MenuButton> menuButtons_;
    int selectedDifficulty_ = 1;
    std::chrono::steady_clock::time_point countdownStart_;
    int countdownSeconds_ = 3;
    const double menuDwellThreshold_ = 2.5;

    void tryHit() {
        if (tracker_.isDetected() && pulseActive_ && !pulseAlreadyHit_) {
            Target& currentTarget = targets_[activeTargetIndex_];

            if (currentTarget.isVisible() && currentTarget.contains(tracker_.getPosition())) {
                score_++;
                pulseAlreadyHit_ = true;
                currentTarget.setVisible(false);
                sound_.playPop();
                std::cout << "Acerto no alvo " << (activeTargetIndex_ + 1)
                          << "! Pontuacao: " << score_ << std::endl;
            }
        }
    }

    void renderHUD(cv::Mat& frame) const {
        const cv::Scalar darkInk(20, 20, 25);

        std::string statsText = "Acertos: " + std::to_string(score_) +
                                "   Erros: " + std::to_string(misses_);
        cv::putText(frame, statsText, cv::Point(30, 50),
                    cv::FONT_HERSHEY_SIMPLEX, 1.2, darkInk, 3, cv::LINE_AA);

        std::string sequenceText = "Siga a ordem ";
        for (size_t i = 0; i < targets_.size(); ++i) {
            if (i > 0) sequenceText += " -> ";
            sequenceText += std::to_string(i + 1);
        }
        sequenceText += " no ritmo do anel  [M] Musica  [ESC] Menu";

        cv::putText(frame, sequenceText,
                    cv::Point(30, frame.rows - 25),
                    cv::FONT_HERSHEY_SIMPLEX, 0.7, darkInk, 2, cv::LINE_AA);
    }

    void initMenuButtons() {
        menuButtons_.clear();
        int cx = frameWidth_ / 2;
        int cy = frameHeight_ / 2;
        menuButtons_.push_back({cv::Point(cx, cy - 60), 80, "JOGAR", 0.0, false});
        int diffY = cy + 130;
        int spacing = 170;
        menuButtons_.push_back({cv::Point(cx - spacing, diffY), 55, "LENTO", 0.0, false});
        menuButtons_.push_back({cv::Point(cx, diffY), 55, "NORMAL", 0.0, true});
        menuButtons_.push_back({cv::Point(cx + spacing, diffY), 55, "RAPIDO", 0.0, false});
    }

    void applyDifficulty(int index) {
        selectedDifficulty_ = index;
        for (size_t i = 0; i < menuButtons_.size(); ++i) {
            menuButtons_[i].selected = (i == static_cast<size_t>(index + 1));
        }
        switch (index) {
            case 0: beatInterval_ = 1.60; break;
            case 1: beatInterval_ = 1.35; break;
            case 2: beatInterval_ = 1.00; break;
        }
    }

    void drawCenteredText(cv::Mat& frame, const std::string& text, int y,
                          double scale, const cv::Scalar& color, int thickness) const {
        int baseline = 0;
        cv::Size textSize = cv::getTextSize(text, cv::FONT_HERSHEY_SIMPLEX, scale, thickness, &baseline);
        cv::Point textOrg((frame.cols - textSize.width) / 2, y + textSize.height / 2);
        cv::putText(frame, text, textOrg, cv::FONT_HERSHEY_SIMPLEX, scale, color, thickness, cv::LINE_AA);
    }

    void drawButton(cv::Mat& frame, const MenuButton& btn, bool active) const {
        cv::Scalar fill = active ? cv::Scalar(50, 180, 80) : cv::Scalar(40, 60, 90);
        cv::Scalar border = active ? cv::Scalar(120, 255, 140) : cv::Scalar(100, 140, 180);
        cv::circle(frame, btn.center, btn.radius, fill, -1, cv::LINE_AA);
        cv::circle(frame, btn.center, btn.radius, border, 3, cv::LINE_AA);
        int baseline = 0;
        cv::Size textSize = cv::getTextSize(btn.text, cv::FONT_HERSHEY_SIMPLEX, 0.8, 2, &baseline);
        cv::Point textOrg(btn.center.x - textSize.width / 2, btn.center.y + textSize.height / 2);
        cv::putText(frame, btn.text, textOrg, cv::FONT_HERSHEY_SIMPLEX, 0.8, cv::Scalar(255, 255, 255), 2, cv::LINE_AA);
        if (btn.dwellSeconds > 0.0) {
            double sweep = 360.0 * (btn.dwellSeconds / menuDwellThreshold_);
            cv::ellipse(frame, btn.center, cv::Size(btn.radius + 12, btn.radius + 12),
                        0, -90, -90 + sweep, cv::Scalar(0, 255, 0), 5, cv::LINE_AA);
        }
    }

    void renderMenu(cv::Mat& frame, double dt) {
        cv::Mat overlay = cv::Mat::zeros(frame.size(), frame.type());
        overlay = cv::Scalar(0, 0, 0);
        cv::addWeighted(frame, 0.55, overlay, 0.45, 0, frame);
        drawCenteredText(frame, "OsuCV", 80, 2.2, cv::Scalar(255, 255, 255), 4);
        drawCenteredText(frame, "OsuCV", 80, 2.2, cv::Scalar(20, 20, 25), 2);
        cv::Scalar statusColor;
        std::string statusText;
        if (tracker_.isDetected()) {
            statusText = "Objeto vermelho detectado";
            statusColor = cv::Scalar(0, 255, 0);
        } else {
            statusText = "Aproxime um objeto vermelho";
            statusColor = cv::Scalar(0, 255, 255);
        }
        cv::putText(frame, statusText, cv::Point(30, 40),
                    cv::FONT_HERSHEY_SIMPLEX, 0.9, statusColor, 2, cv::LINE_AA);
        cv::Point ptr = tracker_.getPosition();
        for (auto& btn : menuButtons_) {
            bool inside = tracker_.isDetected() && cv::norm(ptr - btn.center) <= btn.radius;
            if (inside) {
                btn.dwellSeconds += dt;
                if (btn.dwellSeconds >= menuDwellThreshold_) {
                    if (btn.text == "JOGAR") {
                        gameState_ = GameState::COUNTDOWN;
                        countdownStart_ = std::chrono::steady_clock::now();
                        countdownSeconds_ = 3;
                    } else if (btn.text == "LENTO") {
                        applyDifficulty(0);
                    } else if (btn.text == "NORMAL") {
                        applyDifficulty(1);
                    } else if (btn.text == "RAPIDO") {
                        applyDifficulty(2);
                    }
                    btn.dwellSeconds = 0.0;
                }
            } else {
                btn.dwellSeconds = 0.0;
            }
        }
        for (size_t i = 0; i < menuButtons_.size(); ++i) {
            bool isDifficulty = (i >= 1);
            bool active = isDifficulty ? menuButtons_[i].selected : false;
            drawButton(frame, menuButtons_[i], active);
        }
        std::string hint = "[ENTER/ESPACO] Jogar   [1][2][3] Dificuldade   [M] Musica   [ESC] Sair";
        drawCenteredText(frame, hint, frame.rows - 40, 0.75, cv::Scalar(220, 220, 220), 2);
    }

    void handleMenuKey(int key) {
        switch (key) {
            case 13:
            case 32:
                gameState_ = GameState::COUNTDOWN;
                countdownStart_ = std::chrono::steady_clock::now();
                countdownSeconds_ = 3;
                break;
            case '1':
                applyDifficulty(0);
                break;
            case '2':
                applyDifficulty(1);
                break;
            case '3':
                applyDifficulty(2);
                break;
        }
    }

    void updateCountdown(std::chrono::steady_clock::time_point& startTime, int& lastBeatIndex) {
        auto now = std::chrono::steady_clock::now();
        double elapsed = std::chrono::duration<double>(now - countdownStart_).count();
        int secondsRemaining = 3 - static_cast<int>(elapsed);
        if (secondsRemaining <= 0) {
            score_ = 0;
            misses_ = 0;
            lastBeatIndex = 0;
            activeTargetIndex_ = 0;
            pulseAlreadyHit_ = false;
            pulseActive_ = false;
            currentBeatFraction_ = 0.0;
            for (auto& target : targets_) {
                target.setVisible(true);
                target.reposition(frameWidth_, frameHeight_, targets_);
            }
            startTime = std::chrono::steady_clock::now();
            gameState_ = GameState::PLAYING;
            countdownSeconds_ = 3;
        } else {
            countdownSeconds_ = secondsRemaining;
        }
    }

    void renderCountdown(cv::Mat& frame) {
        cv::Mat overlay = cv::Mat::zeros(frame.size(), frame.type());
        overlay = cv::Scalar(0, 0, 0);
        cv::addWeighted(frame, 0.75, overlay, 0.25, 0, frame);
        std::string number = std::to_string(countdownSeconds_);
        drawCenteredText(frame, number, frame.rows / 2, 4.5, cv::Scalar(255, 255, 255), 6);
        drawCenteredText(frame, number, frame.rows / 2, 4.5, cv::Scalar(20, 20, 25), 3);
    }

    void updatePlaying(std::chrono::steady_clock::time_point now,
                       int& lastBeatIndex,
                       std::chrono::steady_clock::time_point& startTime) {
        double elapsedSeconds = std::chrono::duration<double>(now - startTime).count();
        int currentBeatIndex = static_cast<int>(elapsedSeconds / beatInterval_);
        double beatFraction = (elapsedSeconds - (currentBeatIndex * beatInterval_)) / beatInterval_;
        currentBeatFraction_ = std::clamp(beatFraction, 0.0, 1.0);

        if (currentBeatIndex != lastBeatIndex) {
            if (!pulseAlreadyHit_) {
                misses_++;
                targets_[activeTargetIndex_].setVisible(false);
                std::cout << "Tempo esgotado no alvo " << (activeTargetIndex_ + 1)
                          << "! Erros: " << misses_ << std::endl;
            }
            activeTargetIndex_ = currentBeatIndex % static_cast<int>(targets_.size());
            pulseAlreadyHit_ = false;
            lastBeatIndex = currentBeatIndex;
            if (!targets_[activeTargetIndex_].isVisible()) {
                targets_[activeTargetIndex_].reposition(frameWidth_, frameHeight_, targets_);
                targets_[activeTargetIndex_].setVisible(true);
            }
        }
        pulseActive_ = (currentBeatFraction_ >= (1.0 - hitWindowRatio_));
        tryHit();
    }

    void renderPlaying(cv::Mat& frame) {
        int nextIndex = (activeTargetIndex_ + 1) % static_cast<int>(targets_.size());
        if (targets_.size() > 1 &&
            targets_[activeTargetIndex_].isVisible() &&
            targets_[nextIndex].isVisible()) {
            cv::line(frame, targets_[activeTargetIndex_].getCenter(),
                     targets_[nextIndex].getCenter(), cv::Scalar(60, 60, 70), 2, cv::LINE_AA);
        }
        for (size_t i = 0; i < targets_.size(); ++i) {
            bool isCurrent = (static_cast<int>(i) == activeTargetIndex_);
            targets_[i].draw(frame, isCurrent, pulseActive_, currentBeatFraction_);
        }
        renderHUD(frame);
    }

public:
    RhythmGame(int cameraIndex = 0, int targetWidth = 1280, int targetHeight = 720, int numTargets = 4)
        : cap_(cameraIndex),
          windowName_("OsuCV - 720p"),
          frameWidth_(targetWidth),
          frameHeight_(targetHeight),
          tracker_(600.0),
          activeTargetIndex_(0),
          pulseActive_(false),
          pulseAlreadyHit_(false),
          score_(0),
          misses_(0),
          sound_() {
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

        int safeNumTargets = std::max(1, numTargets);
        targets_.reserve(safeNumTargets);
        for (int i = 0; i < safeNumTargets; ++i) {
            targets_.emplace_back(i, 52);
        }
        for (auto& target : targets_) {
            target.reposition(frameWidth_, frameHeight_, targets_);
        }

        initMenuButtons();
        applyDifficulty(selectedDifficulty_);

        sound_.init("bolha.mp3", "background.mp3");
        sound_.playBackground();
    }

    ~RhythmGame() {
        sound_.shutdown();
        if (cap_.isOpened()) {
            cap_.release();
        }
        cv::destroyAllWindows();
    }

    RhythmGame(const RhythmGame&) = delete;
    RhythmGame& operator=(const RhythmGame&) = delete;

    void run() {
        auto startTime = std::chrono::steady_clock::now();
        auto lastFrameTime = std::chrono::steady_clock::now();
        int lastBeatIndex = 0;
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
            tracker_.draw(frame);

            switch (gameState_) {
                case GameState::MENU:
                    renderMenu(frame, dt);
                    break;
                case GameState::COUNTDOWN:
                    updateCountdown(startTime, lastBeatIndex);
                    renderCountdown(frame);
                    break;
                case GameState::PLAYING:
                    updatePlaying(now, lastBeatIndex, startTime);
                    renderPlaying(frame);
                    break;
            }

            cv::imshow(windowName_, frame);

            int key = cv::waitKey(10);
            if (key != -1) {
                if (key == 27) {
                    if (gameState_ == GameState::MENU) {
                        break;
                    } else {
                        gameState_ = GameState::MENU;
                        for (auto& btn : menuButtons_) {
                            btn.dwellSeconds = 0.0;
                        }
                    }
                } else if (key == 'm' || key == 'M') {
                    sound_.toggleBackground();
                } else if (gameState_ == GameState::MENU) {
                    handleMenuKey(key);
                }
            }

            if (cv::getWindowProperty(windowName_, cv::WND_PROP_VISIBLE) < 1) {
                break;
            }
        }
    }
};