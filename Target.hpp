#pragma once

#include <opencv2/opencv.hpp>
#include <vector>
#include <random>
#include <string>
#include <algorithm>
#include <cmath>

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
    bool hit_ = false;         // ja foi concluido com acerto
    bool missed_ = false;      // ja contou como erro

    // Dados de slider (fases)
    std::vector<cv::Point> path_;   // caminho em pixels de tela; path_[0] e a cabeca
    int sliderEndMs_ = 0;           // instante em que o slider termina
    bool headHit_ = false;          // cabeca acertada: slider em andamento
    double headDeltaMs_ = 0.0;      // desvio da cabeca em relacao a tempoMs
    double heldMs_ = 0.0;           // tempo acumulado seguindo o caminho
    double sliderTrackedMs_ = 0.0;  // tempo total efetivo de seguimento do slider
    bool holding_ = false;          // seguindo o caminho neste frame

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
        visible_ = false;  // inicia escondido, aparece na previa/aproximacao
        path_.clear();
        sliderEndMs_ = 0;
        headHit_ = false;
        headDeltaMs_ = 0.0;
        heldMs_ = 0.0;
        sliderTrackedMs_ = 0.0;
        holding_ = false;
    }

    // Restaura estado do alvo para reutilizacao (tutorial)
    void resetState(bool visible = true) {
        hit_ = false;
        missed_ = false;
        visible_ = visible;
        headHit_ = false;
        headDeltaMs_ = 0.0;
        heldMs_ = 0.0;
        sliderTrackedMs_ = 0.0;
        holding_ = false;
    }

    // Posiciona direto (usado pelo tutorial aleatorio)
    void setPosition(int x, int y) {
        x_ = x;
        y_ = y;
        center_ = cv::Point(x, y);
    }

    // Marca como concluido com acerto (estoura)
    void markHit() {
        hit_ = true;
        visible_ = false;
        holding_ = false;
    }

    // Marca como erro (passou do limite ou slider quebrado)
    void markMissed() {
        missed_ = true;
        visible_ = false;
        holding_ = false;
    }

    // ----- Slider -----
    // Caminho em coordenadas de tela. Garante que path_[0] coincida com a cabeca (center_).
    void setSliderData(const std::vector<cv::Point>& path, int endMs) {
        path_ = path;
        if (!path_.empty()) {
            path_[0] = center_;
        }
        sliderEndMs_ = endMs;
    }

    bool isSlider() const {
        return path_.size() >= 2 && sliderEndMs_ > tempoMs_;
    }
    bool isHeadHit() const { return headHit_; }
    bool isHolding() const { return holding_; }
    int getSliderEndMs() const { return sliderEndMs_; }
    double getHeadDeltaMs() const { return headDeltaMs_; }
    double getHeldMs() const { return heldMs_; }
    double getTrackedMs() const { return sliderTrackedMs_; }

    // A cabeca foi acertada: some o circulo e o slider passa a ser seguido.
    void markHeadHit(double deltaMs) {
        headHit_ = true;
        headDeltaMs_ = deltaMs;
        visible_ = false;
        heldMs_ = 0.0;
        sliderTrackedMs_ = 0.0;
        holding_ = false;
    }

    void setHolding(bool holding) { holding_ = holding; }
    void addHeldMs(double ms) { heldMs_ += ms; }
    void addTrackedMs(double ms) { sliderTrackedMs_ += ms; }

    // Progresso do slider (0 a 1) no instante timeMs.
    double progressAt(double timeMs) const {
        const double total = static_cast<double>(sliderEndMs_ - tempoMs_);
        if (total <= 0.0) return 0.0;
        return std::clamp((timeMs - tempoMs_) / total, 0.0, 1.0);
    }

    // Ponto da trilha a uma fracao do comprimento total (por comprimento de arco).
    cv::Point pointAt(double progress) const {
        if (path_.empty()) return center_;
        if (path_.size() == 1) return path_.front();

        double total = 0.0;
        for (size_t i = 1; i < path_.size(); ++i) {
            total += cv::norm(path_[i] - path_[i - 1]);
        }
        if (total <= 0.0) return path_.front();

        double want = std::clamp(progress, 0.0, 1.0) * total;
        for (size_t i = 1; i < path_.size(); ++i) {
            const double seg = cv::norm(path_[i] - path_[i - 1]);
            if (want <= seg || i + 1 == path_.size()) {
                const double t = (seg > 0.0) ? std::clamp(want / seg, 0.0, 1.0) : 0.0;
                const cv::Point2d a(path_[i - 1].x, path_[i - 1].y);
                const cv::Point2d b(path_[i].x, path_[i].y);
                const cv::Point2d p = a + t * (b - a);
                return cv::Point(cvRound(p.x), cvRound(p.y));
            }
            want -= seg;
        }
        return path_.back();
    }

    // Trilha do slider, desenhada por baixo dos alvos.
    void drawTrack(cv::Mat& frame) const {
        if (!isSlider()) return;
        const std::vector<std::vector<cv::Point>> poly{path_};
        const int w = radius_ * 2;
        cv::polylines(frame, poly, false, cv::Scalar(45, 45, 55), w + 6, cv::LINE_AA);
        cv::polylines(frame, poly, false, cv::Scalar(120, 90, 50), w, cv::LINE_AA);
    }

    // Bolinha que o jogador deve seguir: verde quando esta sendo seguida, laranja quando nao.
    void drawBall(cv::Mat& frame, double progress) const {
        const cv::Point p = pointAt(progress);
        const int r = std::max(6, radius_ * 6 / 10);
        const cv::Scalar fill = holding_ ? cv::Scalar(80, 230, 120) : cv::Scalar(60, 160, 255);
        cv::circle(frame, p, r, fill, -1, cv::LINE_AA);
        cv::circle(frame, p, r, cv::Scalar(20, 20, 25), 3, cv::LINE_AA);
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