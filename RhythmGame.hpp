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

    SoundManager sound_;

    const double beatInterval_ = 1.35;
    const double hitWindowRatio_ = 0.32;

    void tryHit() {
        if (tracker_.isDetected() && pulseActive_ && !pulseAlreadyHit_) {
            Target& currentTarget = targets_[activeTargetIndex_];

            if (currentTarget.contains(tracker_.getPosition())) {
                score_++;
                pulseAlreadyHit_ = true;
                sound_.playPop();
                std::cout << "Acerto no alvo " << (activeTargetIndex_ + 1)
                          << "! Pontuacao: " << score_ << std::endl;
            }
        }
    }

    void renderHUD(cv::Mat& frame) const {
        const cv::Scalar darkInk(20, 20, 25);

        cv::putText(frame, "Acertos: " + std::to_string(score_), cv::Point(30, 50),
                    cv::FONT_HERSHEY_SIMPLEX, 1.2, darkInk, 3, cv::LINE_AA);

        std::string sequenceText = "Siga a ordem ";
        for (size_t i = 0; i < targets_.size(); ++i) {
            if (i > 0) sequenceText += " -> ";
            sequenceText += std::to_string(i + 1);
        }
        sequenceText += " no ritmo do anel  [M] Musica  [ESC] Sair";

        cv::putText(frame, sequenceText,
                    cv::Point(30, frame.rows - 25),
                    cv::FONT_HERSHEY_SIMPLEX, 0.7, darkInk, 2, cv::LINE_AA);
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
        int lastBeatIndex = 0;
        cv::Mat frame;

        while (true) {
            cap_ >> frame;
            if (frame.empty()) {
                throw std::runtime_error("Perda de conexao com a webcam: frame vazio recebido durante o jogo.");
            }

            cv::flip(frame, frame, 1);

            tracker_.update(frame);
            tracker_.draw(frame);

            auto now = std::chrono::steady_clock::now();
            double elapsedSeconds = std::chrono::duration<double>(now - startTime).count();

            int currentBeatIndex = static_cast<int>(elapsedSeconds / beatInterval_);
            double beatFraction = (elapsedSeconds - (currentBeatIndex * beatInterval_)) / beatInterval_;

            if (currentBeatIndex != lastBeatIndex) {
                if (pulseAlreadyHit_) {
                    targets_[activeTargetIndex_].reposition(frameWidth_, frameHeight_, targets_);
                }
                activeTargetIndex_ = currentBeatIndex % static_cast<int>(targets_.size());
                pulseAlreadyHit_ = false;
                lastBeatIndex = currentBeatIndex;
            }

            pulseActive_ = (beatFraction >= (1.0 - hitWindowRatio_));
            tryHit();

            int nextIndex = (activeTargetIndex_ + 1) % static_cast<int>(targets_.size());
            if (!pulseAlreadyHit_ && targets_.size() > 1) {
                cv::line(frame, targets_[activeTargetIndex_].getCenter(),
                         targets_[nextIndex].getCenter(), cv::Scalar(60, 60, 70), 2, cv::LINE_AA);
            }

            for (size_t i = 0; i < targets_.size(); ++i) {
                bool isCurrent = (static_cast<int>(i) == activeTargetIndex_);
                if (isCurrent && pulseAlreadyHit_) {
                    continue;
                }
                targets_[i].draw(frame, isCurrent, pulseActive_, beatFraction);
            }

            renderHUD(frame);
            cv::imshow(windowName_, frame);

            int key = cv::waitKey(10);
            if (key == 27) break;
            if (key == 'm' || key == 'M') {
                sound_.toggleBackground();
            }

            if (cv::getWindowProperty(windowName_, cv::WND_PROP_VISIBLE) < 1) {
                break;
            }
        }
    }
};