#pragma once

#include <opencv2/opencv.hpp>
#include <vector>
#include <cmath>
#include <string>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <chrono>
#include <cstddef>
#include <unordered_map>
#if CV_VERSION_MAJOR >= 5
#include <opencv2/geometry/2d.hpp>
#endif

namespace redtracker_detail {
struct Vec2 {
    double x = 0.0;
    double y = 0.0;
};
inline Vec2 operator+(Vec2 a, Vec2 b) { return {a.x + b.x, a.y + b.y}; }
inline Vec2 operator-(Vec2 a, Vec2 b) { return {a.x - b.x, a.y - b.y}; }
inline Vec2 operator*(double s, Vec2 a) { return {s * a.x, s * a.y}; }
inline double vnorm(Vec2 a) { return std::hypot(a.x, a.y); }
}

// Rastreador de objeto vermelho com:
//  - mascara em dois niveis (frouxa para candidatos, estrita para confirmar nucleo)
//  - filtro alpha-beta no centroide (posicao + velocidade, em px/s, com dt real)
//  - offset suave para a ponta em movimento lento (sem saltos na velocidade)
//  - janela de busca centrada na predicao, com fallback para o frame inteiro
//  - coasting: mantem a estimativa por alguns frames quando o objeto some
class RedTracker {
public:
    using Vec2 = redtracker_detail::Vec2;

    // Parametros ajustaveis (todos podem ser lidos/gravados em tracker_config.txt).
    struct Tuning {
        double blurK = 3;            // kernel gaussiano (impar). 3 = menos borrao introduzido
        double sSlack = 40;          // quanto S e relaxado na mascara frouxa (candidatos)
        double vSlack = 30;          // quanto V e relaxado na mascara frouxa
        double coreMin = 0.30;       // fracao minima do blob que deve passar no limiar estrito
        double openIter = 1;         // abertura morfologica (kernel 3x3)
        double closeIter = 2;        // fechamento morfologico (kernel 5x5), une trechos borrados
        double roiBase = 90;         // raio minimo da janela de busca (px)
        double roiLookahead = 0.10;  // segundos de deslocamento somados ao raio da janela
        double gate = 160;           // distancia maxima da predicao para aceitar blob na ROI
        double fullGate = 320;       // distancia maxima da predicao na busca em frame inteiro
        double alpha = 0.7;          // ganho de posicao (alpha-beta)
        double beta = 0.25;          // ganho de velocidade (alpha-beta)
        double maxCoast = 5;         // frames sem medicao antes de considerar o alvo perdido
        double coastDamping = 0.85;  // amortecimento da velocidade durante a predicao
        double tipFadeSpeed = 700;   // px/s: acima disso a saida usa centroide em vez da ponta
        double maxSpeed = 4000;      // px/s: limite de seguranca da velocidade estimada
    };

    // Itera sobre todos os campos de Tuning (usado por load/save).
    template <typename T, typename F>
    static void forEachTuning(T& t, F&& f) {
        f("blurK", t.blurK);
        f("sSlack", t.sSlack);
        f("vSlack", t.vSlack);
        f("coreMin", t.coreMin);
        f("openIter", t.openIter);
        f("closeIter", t.closeIter);
        f("roiBase", t.roiBase);
        f("roiLookahead", t.roiLookahead);
        f("gate", t.gate);
        f("fullGate", t.fullGate);
        f("alpha", t.alpha);
        f("beta", t.beta);
        f("maxCoast", t.maxCoast);
        f("coastDamping", t.coastDamping);
        f("tipFadeSpeed", t.tipFadeSpeed);
        f("maxSpeed", t.maxSpeed);
    }

private:
    struct Measurement {
        Vec2 centroid;
        cv::Point tip;
        std::vector<cv::Point> contour;  // coordenadas do frame inteiro
    };

    Tuning tune_;

    double minArea_;
    bool useSingleHueRange_ = false;
    int hLowMax_ = 8;
    int hHighMin_ = 172;
    int hSingleMin_ = 0;
    int hSingleMax_ = 180;
    int sMin_ = 145;
    int vMin_ = 80;

    cv::Mat blurred_, hsv_, strictMask_, looseMask_, fullMask_;
    cv::Mat openKernel_, closeKernel_;

    // Estado do filtro (pos_ e vel_ rastreiam sempre o centroide para coerencia com o gating)
    Vec2 pos_{-1.0, -1.0};
    Vec2 vel_{};
    Vec2 tipOffset_{};           // (tip - centroid) suavizado
    bool initialized_ = false;   // true enquanto o alvo esta sendo rastreado
    bool detected_ = false;      // medicao valida neste frame
    int coast_ = 0;              // frames consecutivos sem medicao
    bool hasTime_ = false;
    std::chrono::steady_clock::time_point lastTime_{};
    std::vector<cv::Point> bestContour_;

    static void stripUtf8Bom(std::string& s) {
        if (s.size() >= 3 &&
            static_cast<unsigned char>(s[0]) == 0xEF &&
            static_cast<unsigned char>(s[1]) == 0xBB &&
            static_cast<unsigned char>(s[2]) == 0xBF) {
            s.erase(0, 3);
        }
    }

    void resetFilterState() {
        initialized_ = false;
        detected_ = false;
        coast_ = 0;
        vel_ = Vec2{};
        tipOffset_ = Vec2{};
        bestContour_.clear();
    }

    // Monta mascara HSV para os limiares dados, respeitando o wrap de hue.
    void buildMask(const cv::Mat& hsv, int sMinV, int vMinV, cv::Mat& out) const {
        if (useSingleHueRange_) {
            int lo = std::clamp(hSingleMin_, 0, 180);
            int hi = std::clamp(hSingleMax_, 0, 180);
            if (hi < lo) hi = lo;
            cv::inRange(hsv, cv::Scalar(lo, sMinV, vMinV), cv::Scalar(hi, 255, 255), out);
        } else {
            int lo1 = std::clamp(hLowMax_, 0, 180);
            int hi1 = std::clamp(hHighMin_, 0, 180);
            cv::Mat m1, m2;
            cv::inRange(hsv, cv::Scalar(0, sMinV, vMinV), cv::Scalar(lo1, 255, 255), m1);
            cv::inRange(hsv, cv::Scalar(hi1, sMinV, vMinV), cv::Scalar(180, 255, 255), m2);
            cv::bitwise_or(m1, m2, out);
        }
    }

    cv::Point findTopTip(const std::vector<cv::Point>& contour, const cv::Point& center) const {
        if (contour.empty()) return center;

        // 1. Extremidade mais distante do centroide
        cv::Point p1 = center;
        double maxDist1 = -1.0;
        for (const auto& pt : contour) {
            double dx = pt.x - center.x;
            double dy = pt.y - center.y;
            double d2 = dx * dx + dy * dy;
            if (d2 > maxDist1) {
                maxDist1 = d2;
                p1 = pt;
            }
        }

        // 2. Extremidade oposta (lado contrario em relacao ao centro)
        cv::Point p2 = center;
        double maxDist2 = -1.0;
        double v1x = p1.x - center.x;
        double v1y = p1.y - center.y;
        for (const auto& pt : contour) {
            double dx = pt.x - center.x;
            double dy = pt.y - center.y;
            if (dx * v1x + dy * v1y < 0.0) {
                double d2 = dx * dx + dy * dy;
                if (d2 > maxDist2) {
                    maxDist2 = d2;
                    p2 = pt;
                }
            }
        }

        // 3. Ponta superior (menor Y)
        cv::Point tip = (maxDist2 < 0.0 || p1.y <= p2.y) ? p1 : p2;

        // 4. Recua 6 px em direcao ao centro
        double toCenterX = center.x - tip.x;
        double toCenterY = center.y - tip.y;
        double dist = std::hypot(toCenterX, toCenterY);
        if (dist > 12.0) {
            tip.x += static_cast<int>((toCenterX / dist) * 6.0);
            tip.y += static_cast<int>((toCenterY / dist) * 6.0);
        }
        return tip;
    }

    // Tempo desde a ultima chamada, limitado para evitar saltos.
    double advanceClock() {
        auto now = std::chrono::steady_clock::now();
        double dt = 1.0 / 30.0;
        if (hasTime_) dt = std::chrono::duration<double>(now - lastTime_).count();
        lastTime_ = now;
        hasTime_ = true;
        return std::clamp(dt, 1.0 / 240.0, 0.1);
    }

    Vec2 predictPos(double dt) const {
        if (!initialized_) return pos_;
        return pos_ + dt * vel_;
    }

    // Procura o melhor blob em uma regiao do frame.
    // Se usePred, aceita apenas blobs a ate 'gate' px da predicao (o mais proximo vence).
    // Senao, escolhe o de maior area.
    bool searchRegion(const cv::Mat& bgr, const cv::Rect& R, bool usePred,
                      const Vec2& pred, double gate, Measurement& out) {
        if (R.width < 5 || R.height < 5) return false;

        const cv::Mat sub = bgr(R);
        const int k = std::max(1, static_cast<int>(std::lround(tune_.blurK)) | 1);
        cv::GaussianBlur(sub, blurred_, cv::Size(k, k), 0);
        cv::cvtColor(blurred_, hsv_, cv::COLOR_BGR2HSV);

        const int sLoose = std::max(0, sMin_ - static_cast<int>(std::lround(tune_.sSlack)));
        const int vLoose = std::max(0, vMin_ - static_cast<int>(std::lround(tune_.vSlack)));
        buildMask(hsv_, sLoose, vLoose, looseMask_);
        buildMask(hsv_, sMin_, vMin_, strictMask_);

        const int openN = static_cast<int>(std::lround(tune_.openIter));
        const int closeN = static_cast<int>(std::lround(tune_.closeIter));
        if (openN > 0)
            cv::morphologyEx(looseMask_, looseMask_, cv::MORPH_OPEN, openKernel_, cv::Point(-1, -1), openN);
        if (closeN > 0)
            cv::morphologyEx(looseMask_, looseMask_, cv::MORPH_CLOSE, closeKernel_, cv::Point(-1, -1), closeN);

        // Mantem uma mascara no tamanho do frame inteiro para getMask()
        if (fullMask_.size() != bgr.size() || fullMask_.type() != CV_8UC1) {
            fullMask_ = cv::Mat::zeros(bgr.size(), CV_8UC1);
        } else {
            fullMask_.setTo(0);
        }
        looseMask_.copyTo(fullMask_(R));

        std::vector<std::vector<cv::Point>> contours;
        cv::findContours(looseMask_, contours, cv::RETR_EXTERNAL, cv::CHAIN_APPROX_SIMPLE);

        bool hasBest = false;
        double bestScore = 0.0;
        std::size_t bestIdx = 0;
        Vec2 bestCen;

        for (std::size_t i = 0; i < contours.size(); ++i) {
            const auto& c = contours[i];
            const double area = cv::contourArea(c);
            if (area < minArea_) continue;

            // Nucleo: quanto do blob tambem passa no limiar estrito.
            // Rejeita fundo "parecido" que so entra pelo limiar frouxo.
            const cv::Rect bb = cv::boundingRect(c);
            std::vector<cv::Point> local(c.size());
            for (std::size_t j = 0; j < c.size(); ++j) local[j] = c[j] - bb.tl();
            cv::Mat filled = cv::Mat::zeros(bb.size(), CV_8UC1);
            cv::drawContours(filled, std::vector<std::vector<cv::Point>>{local}, 0,
                             cv::Scalar(255), cv::FILLED);
            cv::Mat core;
            cv::bitwise_and(filled, strictMask_(bb), core);
            const double coreRatio = cv::countNonZero(core) / std::max(1.0, area);
            if (coreRatio < tune_.coreMin) continue;

            const cv::Moments mo = cv::moments(c);
            if (mo.m00 <= 0.0) continue;
            const Vec2 cen{mo.m10 / mo.m00 + R.x, mo.m01 / mo.m00 + R.y};

            double score;
            if (usePred) {
                const double d = vnorm(cen - pred);
                if (d > gate) continue;
                score = -d;
            } else {
                score = area;
            }
            if (!hasBest || score > bestScore) {
                hasBest = true;
                bestScore = score;
                bestIdx = i;
                bestCen = cen;
            }
        }

        if (!hasBest) return false;

        std::vector<cv::Point> global = contours[bestIdx];
        for (auto& p : global) p += R.tl();
        out.contour = global;
        out.centroid = bestCen;
        out.tip = findTopTip(global, cv::Point(cvRound(bestCen.x), cvRound(bestCen.y)));
        return true;
    }

    // Incorpora uma medicao ao filtro alpha-beta (sempre no centroide).
    void applyMeasurement(const Measurement& m, const Vec2& pred, double dt) {
        const Vec2 tip{static_cast<double>(m.tip.x), static_cast<double>(m.tip.y)};
        const Vec2 rawOffset = tip - m.centroid;

        if (!initialized_) {
            pos_ = m.centroid;
            vel_ = Vec2{};
            tipOffset_ = rawOffset;
            initialized_ = true;
        } else {
            const Vec2 r = m.centroid - pred;
            pos_ = pred + tune_.alpha * r;
            vel_ = vel_ + (tune_.beta / dt) * r;
            const double s = vnorm(vel_);
            if (s > tune_.maxSpeed) vel_ = (tune_.maxSpeed / s) * vel_;
            // Suaviza o deslocamento da ponta separadamente sem afetar a velocidade.
            tipOffset_ = (1.0 - tune_.alpha) * tipOffset_ + tune_.alpha * rawOffset;
        }

        detected_ = true;
        coast_ = 0;
        bestContour_ = m.contour;
    }

    // Sem medicao: segue a predicao por alguns frames, depois desiste.
    void onMiss(const Vec2& pred) {
        detected_ = false;
        bestContour_.clear();
        if (!initialized_) return;

        pos_ = pred;
        vel_ = tune_.coastDamping * vel_;
        ++coast_;
        if (coast_ > static_cast<int>(tune_.maxCoast)) {
            resetFilterState();
        }
    }

    void sanitizeTuning() {
        auto clampTo = [](double& v, double lo, double hi) { v = std::clamp(v, lo, hi); };
        clampTo(tune_.blurK, 1, 15);
        clampTo(tune_.sSlack, 0, 255);
        clampTo(tune_.vSlack, 0, 255);
        clampTo(tune_.coreMin, 0.0, 1.0);
        clampTo(tune_.openIter, 0, 5);
        clampTo(tune_.closeIter, 0, 5);
        clampTo(tune_.roiBase, 10, 1000);
        clampTo(tune_.roiLookahead, 0.0, 0.5);
        clampTo(tune_.gate, 10, 2000);
        clampTo(tune_.fullGate, 10, 2000);
        clampTo(tune_.alpha, 0.05, 1.0);
        clampTo(tune_.beta, 0.0, 1.0);
        clampTo(tune_.maxCoast, 0, 60);
        clampTo(tune_.coastDamping, 0.0, 1.0);
        clampTo(tune_.tipFadeSpeed, 1.0, 10000.0);
        clampTo(tune_.maxSpeed, 10.0, 20000.0);
    }

public:
    explicit RedTracker(double minArea = 600.0)
        : minArea_(std::clamp(minArea, 50.0, 5000.0)),
          openKernel_(cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(3, 3))),
          closeKernel_(cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(5, 5))) {}

    // Processa um frame da webcam. Chamar uma vez por frame.
    void update(const cv::Mat& bgrFrame) {
        const double dt = advanceClock();
        const Vec2 pred = predictPos(dt);

        if (bgrFrame.empty()) {
            onMiss(pred);
            return;
        }

        const cv::Rect full(0, 0, bgrFrame.cols, bgrFrame.rows);
        Measurement m;
        bool found = false;

        if (initialized_) {
            // 1) Busca local, centrada na predicao, com janela proporcional a velocidade
            const double half = tune_.roiBase + vnorm(vel_) * tune_.roiLookahead;
            const cv::Rect roi = cv::Rect(cvRound(pred.x - half), cvRound(pred.y - half),
                                          cvRound(2.0 * half), cvRound(2.0 * half)) & full;
            found = searchRegion(bgrFrame, roi, true, pred, tune_.gate, m);

            // 2) Recuperacao: frame inteiro, ainda limitado pela predicao
            if (!found) found = searchRegion(bgrFrame, full, true, pred, tune_.fullGate, m);
        } else {
            // Aquisicao: maior blob no frame inteiro
            found = searchRegion(bgrFrame, full, false, pred, 0.0, m);
        }

        if (found) {
            applyMeasurement(m, pred, dt);
        } else {
            onMiss(pred);
        }
    }

    // Gera a mascara frouxa do frame inteiro (usada no preview da tela de calibracao).
    void computeFullMask(const cv::Mat& bgrFrame, cv::Mat& outMask) const {
        if (bgrFrame.empty()) {
            outMask.release();
            return;
        }
        cv::Mat blurred, hsv;
        const int k = std::max(1, static_cast<int>(std::lround(tune_.blurK)) | 1);
        cv::GaussianBlur(bgrFrame, blurred, cv::Size(k, k), 0);
        cv::cvtColor(blurred, hsv, cv::COLOR_BGR2HSV);

        const int sLoose = std::max(0, sMin_ - static_cast<int>(std::lround(tune_.sSlack)));
        const int vLoose = std::max(0, vMin_ - static_cast<int>(std::lround(tune_.vSlack)));
        buildMask(hsv, sLoose, vLoose, outMask);

        const int openN = static_cast<int>(std::lround(tune_.openIter));
        const int closeN = static_cast<int>(std::lround(tune_.closeIter));
        if (openN > 0)
            cv::morphologyEx(outMask, outMask, cv::MORPH_OPEN, openKernel_, cv::Point(-1, -1), openN);
        if (closeN > 0)
            cv::morphologyEx(outMask, outMask, cv::MORPH_CLOSE, closeKernel_, cv::Point(-1, -1), closeN);
    }

    // ---------- Calibracao ----------
    void calibrateFromPoint(const cv::Mat& bgrFrame, const cv::Point& pt, int hueTolerance = 10) {
        if (bgrFrame.empty()) return;

        int half = 7;
        cv::Rect roiRect(pt.x - half, pt.y - half, 15, 15);
        roiRect = roiRect & cv::Rect(0, 0, bgrFrame.cols, bgrFrame.rows);
        if (roiRect.width <= 0 || roiRect.height <= 0) return;

        cv::Mat roi = bgrFrame(roiRect);
        cv::Mat blurredRoi, hsvRoi;
        cv::GaussianBlur(roi, blurredRoi, cv::Size(3, 3), 0);
        cv::cvtColor(blurredRoi, hsvRoi, cv::COLOR_BGR2HSV);

        double sumCos = 0.0, sumSin = 0.0;
        double sumS = 0.0, sumV = 0.0;
        int count = 0;
        for (int y = 0; y < hsvRoi.rows; ++y) {
            const cv::Vec3b* row = hsvRoi.ptr<cv::Vec3b>(y);
            for (int x = 0; x < hsvRoi.cols; ++x) {
                double h = static_cast<double>(row[x][0]);
                double s = static_cast<double>(row[x][1]);
                double v = static_cast<double>(row[x][2]);
                // Media circular do hue (OpenCV 8 bits: [0, 180) = [0, 360) graus)
                double rad = h * (2.0 * CV_PI / 180.0);
                sumCos += std::cos(rad);
                sumSin += std::sin(rad);
                sumS += s;
                sumV += v;
                ++count;
            }
        }
        if (count == 0) return;

        double meanH = std::atan2(sumSin, sumCos) * 180.0 / CV_PI;
        if (meanH < 0.0) meanH += 360.0;
        meanH /= 2.0;
        if (meanH >= 180.0) meanH -= 180.0;

        double meanS = sumS / count;
        double meanV = sumV / count;

        const int marginS = 40;
        const int marginV = 40;
        // Pisos minimos: evitam um tracker permissivo demais em objetos escuros/desaturados
        const int minS = 60;
        const int minV = 60;

        sMin_ = static_cast<int>(std::clamp(std::lround(meanS - marginS), static_cast<long>(minS), 255L));
        vMin_ = static_cast<int>(std::clamp(std::lround(meanV - marginV), static_cast<long>(minV), 255L));

        hueTolerance = std::clamp(hueTolerance, 1, 90);
        double hLow = meanH - static_cast<double>(hueTolerance);
        double hHigh = meanH + static_cast<double>(hueTolerance);

        if (hueTolerance >= 90) {
            useSingleHueRange_ = true;
            hSingleMin_ = 0;
            hSingleMax_ = 180;
        } else if (hLow < 0.0) {
            useSingleHueRange_ = false;
            hLowMax_ = static_cast<int>(std::clamp(std::lround(hHigh), 0L, 180L));
            hHighMin_ = static_cast<int>(std::clamp(std::lround(hLow + 180.0), 0L, 180L));
        } else if (hHigh > 180.0) {
            useSingleHueRange_ = false;
            hLowMax_ = static_cast<int>(std::clamp(std::lround(hHigh - 180.0), 0L, 180L));
            hHighMin_ = static_cast<int>(std::clamp(std::lround(hLow), 0L, 180L));
        } else {
            useSingleHueRange_ = true;
            hSingleMin_ = static_cast<int>(std::clamp(std::lround(hLow), 0L, 180L));
            hSingleMax_ = static_cast<int>(std::clamp(std::lround(hHigh), 0L, 180L));
        }

        // Reseta o filtro para readquirir imediatamente o novo objeto calibrado.
        resetFilterState();
    }

    void resetCalibration() {
        hLowMax_ = 8;
        hHighMin_ = 172;
        hSingleMin_ = 0;
        hSingleMax_ = 180;
        sMin_ = 145;
        vMin_ = 80;
        minArea_ = 600.0;
        useSingleHueRange_ = false;
        resetFilterState();
    }

    bool saveConfig(const std::string& path = "tracker_config.txt") const {
        std::ofstream file(path);
        if (!file.is_open()) return false;
        file << "# OsuCV RedTracker calibration config\n";
        file << "useSingleHueRange = " << (useSingleHueRange_ ? 1 : 0) << "\n";
        file << "hLowMax = " << hLowMax_ << "\n";
        file << "hHighMin = " << hHighMin_ << "\n";
        file << "hSingleMin = " << hSingleMin_ << "\n";
        file << "hSingleMax = " << hSingleMax_ << "\n";
        file << "sMin = " << sMin_ << "\n";
        file << "vMin = " << vMin_ << "\n";
        file << "minArea = " << minArea_ << "\n";
        file << "\n# Rastreamento (movimento rapido)\n";
        forEachTuning(static_cast<const Tuning&>(tune_), [&](const char* k, const auto& v) {
            file << k << " = " << v << "\n";
        });
        return file.good();
    }

    bool loadConfig(const std::string& path = "tracker_config.txt") {
        std::ifstream file(path);
        if (!file.is_open()) return false;

        std::unordered_map<std::string, std::string> kv;
        std::string line;
        bool firstLine = true;
        while (std::getline(file, line)) {
            if (firstLine) {
                stripUtf8Bom(line);
                firstLine = false;
            }
            size_t comment = line.find('#');
            if (comment != std::string::npos) line = line.substr(0, comment);
            line = trim(line);
            if (line.empty()) continue;

            size_t eq = line.find('=');
            if (eq == std::string::npos) continue;
            std::string key = trim(line.substr(0, eq));
            std::string val = trim(line.substr(eq + 1));
            if (!key.empty() && !val.empty()) kv[key] = val;
        }

        auto readInt = [&](const char* key, int& dst, int lo, int hi) {
            auto it = kv.find(key);
            if (it == kv.end()) return;
            try { dst = std::clamp(std::stoi(it->second), lo, hi); } catch (...) {}
        };
        auto readDouble = [&](const char* key, double& dst, double lo, double hi) {
            auto it = kv.find(key);
            if (it == kv.end()) return;
            try { dst = std::clamp(std::stod(it->second), lo, hi); } catch (...) {}
        };

        int useSingle = useSingleHueRange_ ? 1 : 0;
        readInt("useSingleHueRange", useSingle, 0, 1);
        useSingleHueRange_ = (useSingle != 0);
        readInt("hLowMax", hLowMax_, 0, 180);
        readInt("hHighMin", hHighMin_, 0, 180);
        readInt("hSingleMin", hSingleMin_, 0, 180);
        readInt("hSingleMax", hSingleMax_, 0, 180);
        if (hSingleMax_ < hSingleMin_) std::swap(hSingleMin_, hSingleMax_);
        readInt("sMin", sMin_, 0, 255);
        readInt("vMin", vMin_, 0, 255);
        readDouble("minArea", minArea_, 50.0, 5000.0);

        Tuning t = tune_;
        forEachTuning(t, [&](const char* k, auto& v) {
            auto it = kv.find(k);
            if (it == kv.end()) return;
            try { v = std::stod(it->second); } catch (...) {}
        });
        tune_ = t;
        sanitizeTuning();
        return true;
    }

    static std::string trim(const std::string& s) {
        size_t a = s.find_first_not_of(" \t\r\n");
        if (a == std::string::npos) return "";
        size_t b = s.find_last_not_of(" \t\r\n");
        return s.substr(a, b - a + 1);
    }

    // ---------- Acesso a parametros ----------
    int getHLowMax() const { return hLowMax_; }
    int getHHighMin() const { return hHighMin_; }
    int getHSingleMin() const { return hSingleMin_; }
    int getHSingleMax() const { return hSingleMax_; }
    int getSMin() const { return sMin_; }
    int getVMin() const { return vMin_; }
    double getMinArea() const { return minArea_; }
    bool getUseSingleHueRange() const { return useSingleHueRange_; }

    void setHLowMax(int v) { hLowMax_ = std::clamp(v, 0, 180); }
    void setHHighMin(int v) { hHighMin_ = std::clamp(v, 0, 180); }
    void setHSingleMin(int v) { hSingleMin_ = std::clamp(v, 0, 180); }
    void setHSingleMax(int v) { hSingleMax_ = std::clamp(v, 0, 180); }
    void setSMin(int v) { sMin_ = std::clamp(v, 0, 255); }
    void setVMin(int v) { vMin_ = std::clamp(v, 0, 255); }
    void setMinArea(double v) { minArea_ = std::clamp(v, 50.0, 5000.0); }
    void setUseSingleHueRange(bool v) { useSingleHueRange_ = v; }

    // Acesso mutavel aos parametros de rastreamento (ajuste em tempo de execucao).
    Tuning& tuning() { return tune_; }
    const Tuning& tuning() const { return tune_; }

    // Mascara frouxa no tamanho do frame inteiro (para depuracao).
    const cv::Mat& getMask() const { return fullMask_; }

    // ---------- Estado ----------
    // Medicao valida neste frame.
    bool isDetected() const { return detected_; }
    // Alvo sendo rastreado (medido ou estimado).
    bool isTracking() const { return initialized_; }
    // Sem medicao neste frame, mas ainda estimando pela velocidade.
    bool isCoasting() const { return initialized_ && coast_ > 0; }

    // Posicao filtrada (ponta em movimento lento, centroide em movimento rapido), em pixels.
    cv::Point getPosition() const {
        const double speed = vnorm(vel_);
        const double w = std::clamp(speed / tune_.tipFadeSpeed, 0.0, 1.0);
        const Vec2 out = pos_ + (1.0 - w) * tipOffset_;
        return cv::Point(cvRound(out.x), cvRound(out.y));
    }
    // Velocidade estimada em px/s.
    cv::Point2f getVelocity() const {
        return cv::Point2f(static_cast<float>(vel_.x), static_cast<float>(vel_.y));
    }

    void draw(cv::Mat& frame) const {
        if (detected_ && !bestContour_.empty()) {
            std::vector<std::vector<cv::Point>> drawContours = {bestContour_};
            cv::drawContours(frame, drawContours, 0, cv::Scalar(0, 255, 0), 2, cv::LINE_AA);
        }
        if (initialized_) {
            cv::Point p = getPosition();
            // Azul = medido; laranja = estimado (coasting)
            cv::Scalar fill = detected_ ? cv::Scalar(255, 0, 0) : cv::Scalar(0, 165, 255);
            cv::circle(frame, p, 10, fill, -1, cv::LINE_AA);
            cv::circle(frame, p, 10, cv::Scalar(255, 255, 255), 2, cv::LINE_AA);
        }
    }
};