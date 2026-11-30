#pragma once

#include <opencv2/opencv.hpp>
#include <vector>
#include <string>
#include <chrono>
#include <stdexcept>
#include <iostream>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>

#include "Target.hpp"
#include "RedTracker.hpp"

using namespace cv;
using namespace std;

class RhythmGame {
private:
    VideoCapture cap_;
    string windowName_;
    int frameWidth_;
    int frameHeight_;

    RedTracker tracker_;
    vector<Target> targets_;

    int activeTargetIndex_;
    bool pulseActive_;
    bool pulseAlreadyHit_;
    int score_;
    bool popSoundReady_;

    const double beatInterval_ = 1.35;
    const double hitWindowRatio_ = 0.32;

    static string executableDir() {
        char buffer[MAX_PATH];
        DWORD len = GetModuleFileNameA(nullptr, buffer, MAX_PATH);
        string full(buffer, len);
        size_t slash = full.find_last_of("\\/");
        return slash == string::npos ? "." : full.substr(0, slash);
    }

    void openPopSound() {
        const string candidates[] = {
            executableDir() + "\\bolha.mp3",
            "bolha.mp3",
            "C:\\Users\\mariz\\Downloads\\som bolha estouro.mp3"
        };

        for (const string& path : candidates) {
            string command = "open \"" + path + "\" type mpegvideo alias pop";
            if (mciSendStringA(command.c_str(), nullptr, 0, nullptr) == 0) {
                popSoundReady_ = true;
                return;
            }
        }

        cerr << "Nao foi possivel abrir o som da bolha." << endl;
    }

    void playPopSound() const {
        if (!popSoundReady_) return;
        mciSendStringA("seek pop to start", nullptr, 0, nullptr);
        mciSendStringA("play pop", nullptr, 0, nullptr);
    }

    void closePopSound() {
        if (!popSoundReady_) return;
        mciSendStringA("close pop", nullptr, 0, nullptr);
        popSoundReady_ = false;
    }

    void tryHit() {
        if (tracker_.isDetected() && pulseActive_ && !pulseAlreadyHit_) {
            Target& currentTarget = targets_[activeTargetIndex_];

            if (currentTarget.contains(tracker_.getPosition())) {
                score_++;
                pulseAlreadyHit_ = true;
                playPopSound();
                cout << "Acerto no alvo " << (activeTargetIndex_ + 1)
                          << "! Pontuacao: " << score_ << endl;
            }
        }
    }

    void renderHUD(Mat& frame) const {
        const Scalar darkInk(20, 20, 25);

        putText(frame, "Acertos: " + to_string(score_), Point(30, 50),
                    FONT_HERSHEY_SIMPLEX, 1.2, darkInk, 3, LINE_AA);
        putText(frame, "Siga a ordem 1 -> 2 -> 3 -> 4 no ritmo do anel",
                    Point(30, frame.rows - 25),
                    FONT_HERSHEY_SIMPLEX, 0.7, darkInk, 2, LINE_AA);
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
          popSoundReady_(false) {
        if (!cap_.isOpened()) {
            throw runtime_error("Falha ao inicializar a webcam no indice " + to_string(cameraIndex) + ".");
        }

        cap_.set(CAP_PROP_FRAME_WIDTH, targetWidth);
        cap_.set(CAP_PROP_FRAME_HEIGHT, targetHeight);

        namedWindow(windowName_, WINDOW_AUTOSIZE);

        Mat firstFrame;
        cap_ >> firstFrame;
        if (firstFrame.empty()) {
            throw runtime_error("A webcam abriu, mas retornou um frame inicial vazio.");
        }

        frameWidth_ = firstFrame.cols;
        frameHeight_ = firstFrame.rows;
        cout << "Resolucao ativa: " << frameWidth_ << "x" << frameHeight_ << endl;

        imshow(windowName_, firstFrame);
        waitKey(1);

        targets_.reserve(numTargets);
        for (int i = 0; i < numTargets; ++i) {
            targets_.emplace_back(i, 52);
        }
        for (auto& target : targets_) {
            target.reposition(frameWidth_, frameHeight_, targets_);
        }

        openPopSound();
    }

    ~RhythmGame() {
        closePopSound();
        if (cap_.isOpened()) {
            cap_.release();
        }
        destroyAllWindows();
    }

    RhythmGame(const RhythmGame&) = delete;
    RhythmGame& operator=(const RhythmGame&) = delete;

    void run() {
        auto startTime = chrono::steady_clock::now();
        int lastBeatIndex = 0;
        Mat frame;

        while (true) {
            cap_ >> frame;
            if (frame.empty()) {
                throw runtime_error("Perda de conexao com a webcam: frame vazio recebido durante o jogo.");
            }

            flip(frame, frame, 1);

            // 1. Rastreamento da ponta vermelha
            tracker_.update(frame);
            tracker_.draw(frame);

            // 2. Atualizacao do ritmo e transicao dos alvos
            auto now = chrono::steady_clock::now();
            double elapsedSeconds = chrono::duration<double>(now - startTime).count();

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

            // 3. Renderizacao da linha guia e dos alvos
            int nextIndex = (activeTargetIndex_ + 1) % static_cast<int>(targets_.size());
            if (!pulseAlreadyHit_) {
                line(frame, targets_[activeTargetIndex_].getCenter(),
                         targets_[nextIndex].getCenter(), Scalar(60, 60, 70), 2, LINE_AA);
            }

            for (size_t i = 0; i < targets_.size(); ++i) {
                bool isCurrent = (static_cast<int>(i) == activeTargetIndex_);
                if (isCurrent && pulseAlreadyHit_) {
                    continue;
                }
                targets_[i].draw(frame, isCurrent, pulseActive_, beatFraction);
            }

            renderHUD(frame);
            imshow(windowName_, frame);

            if (waitKey(10) == 27) break;
        }
    }
};