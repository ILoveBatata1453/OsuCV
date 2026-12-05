#pragma once

#include <opencv2/opencv.hpp>
#include <vector>
#include <random>
#include <string>
#include <algorithm>

class Target {
private:
    int id_;
    cv::Point center_;
    int radius_;
    bool visible_;

    // Dados de beatmap (fases)
    int tempoMs_ = 0;          // instante alvo em ms (sincronizado ao relogio da musica)
    int duracaoMs_ = 0;        // duracao de aproximacao/aparicao em ms
    int x_ = 0, y_ = 0;        // coordenadas fixas (fase)
    bool hit_ = false;         // ja foi acertado
    bool missed_ = false;      // ja contou como erro (passou do tempo)

public:
    Target(int id, int radius = 52)
        : id_(id), center_(0, 0), radius_(radius), visible_(true) {}

    int getId() const { return id_; }
    cv::Point getCenter() const { return center_; }
    int getRadius() const { return radius_; }
    bool isVisible() const { return visible_; }
    void setVisible(bool visible) { visible_ = visible; }

    bool contains(const cv::Point& pt) const {
        return cv::norm(pt - center_) <= radius_;
    }

    // ----- Dados de beatmap -----
    int getTempoMs() const { return tempoMs_; }
    int getDuracaoMs() const { return duracaoMs_; }
    bool isHit() const { return hit_; }
    bool isMissed() const { return missed_; }
    bool isCompleted() const { return hit_ || missed_; }

    void setBeatmapData(int tempoMs, int x, int y, int duracaoMs) {
        tempoMs_ = tempoMs;
        duracaoMs_ = std::max(1, duracaoMs);
        x_ = x;
        y_ = y;
        center_ = cv::Point(x, y);
        hit_ = false;
        missed_ = false;
        visible_ = false;  // inicia escondido, aparece em (tempoMs - duracaoMs)
    }

    // Restaura estado do alvo para reutilizacao (tutorial)
    void resetState(bool visible = true) {
        hit_ = false;
        missed_ = false;
        visible_ = visible;
    }

    // Posiciona direto (usado pelo tutorial aleatorio)
    void setPosition(int x, int y) {
        x_ = x;
        y_ = y;
        center_ = cv::Point(x, y);
    }

    // Marca como acertado (estoura)
    void markHit() {
        hit_ = true;
        visible_ = false;
    }

    // Marca como erro (passou do limite)
    void markMissed() {
        missed_ = true;
        visible_ = false;
    }

    void reposition(int frameWidth, int frameHeight, const std::vector<Target>& allTargets) {
        static std::mt19937 rng(std::random_device{}());
        int margin = radius_ + 50;

        int minX = std::min(margin, std::max(0, frameWidth / 2));
        int maxX = std::max(minX, frameWidth - margin);
        int minY = std::min(margin + 60, std::max(0, frameHeight / 2));
        int maxY = std::max(minY, frameHeight - margin);

        std::uniform_int_distribution<int> distX(minX, maxX);
        std::uniform_int_distribution<int> distY(minY, maxY);

        cv::Point candidate(minX, minY);
        for (int attempt = 0; attempt < 60; ++attempt) {
            candidate = cv::Point(distX(rng), distY(rng));
            bool overlap = false;

            for (const auto& other : allTargets) {
                if (other.getId() == id_ || !other.isVisible()) continue;
                if (cv::norm(candidate - other.getCenter()) < radius_ * 2.8) {
                    overlap = true;
                    break;
                }
            }

            if (!overlap) {
                center_ = candidate;
                x_ = candidate.x;
                y_ = candidate.y;
                return;
            }
        }
        center_ = candidate;
        x_ = center_.x;
        y_ = center_.y;
    }

    void draw(cv::Mat& frame, bool isCurrent, bool pulseActive, double beatFraction) const {
        if (!visible_) return;

        const cv::Scalar darkInk(20, 20, 25);
        const cv::Scalar darkRing(35, 35, 45);

        if (isCurrent) {
            double clampedFraction = std::clamp(beatFraction, 0.0, 1.0);
            int ringRadius = radius_ + static_cast<int>((1.0 - clampedFraction) * 75);
            cv::circle(frame, center_, ringRadius, darkRing, 3, cv::LINE_AA);

            cv::Scalar fillColor = pulseActive ? cv::Scalar(70, 225, 90) : cv::Scalar(60, 200, 240);
            cv::circle(frame, center_, radius_, fillColor, -1, cv::LINE_AA);
            cv::circle(frame, center_, radius_, darkInk, 3, cv::LINE_AA);
        } else {
            cv::Scalar idleFill(175, 185, 195);
            cv::circle(frame, center_, radius_, idleFill, -1, cv::LINE_AA);
            cv::circle(frame, center_, radius_, cv::Scalar(55, 60, 70), 3, cv::LINE_AA);
        }

        std::string label = std::to_string(id_ + 1);
        double fontScale = (label.size() >= 3) ? 0.85 : 1.1;
        int baseline = 0;
        cv::Size textSize = cv::getTextSize(label, cv::FONT_HERSHEY_SIMPLEX, fontScale, 2, &baseline);
        cv::Point textOrg(center_.x - textSize.width / 2, center_.y + textSize.height / 2);

        cv::putText(frame, label, textOrg, cv::FONT_HERSHEY_SIMPLEX, fontScale, darkInk, 3, cv::LINE_AA);
    }
};