#pragma once

#include <opencv2/opencv.hpp>
#include <vector>
#include <cmath>
#include <string>
#include <fstream>
#include <sstream>
#include <algorithm>
#if CV_VERSION_MAJOR >= 5
#include <opencv2/geometry/2d.hpp>
#endif

class RedTracker {
private:
    cv::Point position_;
    bool detected_;
    double minArea_;
    cv::Mat blurred_, hsv_, mask1_, mask2_, mask_;
    cv::Mat morphKernel_;
    std::vector<cv::Point> bestContour_;

    int hLowMax_ = 8;
    int hHighMin_ = 172;
    int hSingleMin_ = 0;
    int hSingleMax_ = 180;
    int sMin_ = 145;
    int vMin_ = 80;
    bool useSingleHueRange_ = false;

    cv::Scalar rangeLow1_, rangeHigh1_, rangeLow2_, rangeHigh2_;

    static void stripUtf8Bom(std::string& s) {
        if (s.size() >= 3 &&
            static_cast<unsigned char>(s[0]) == 0xEF &&
            static_cast<unsigned char>(s[1]) == 0xBB &&
            static_cast<unsigned char>(s[2]) == 0xBF) {
            s.erase(0, 3);
        }
    }

    void recomputeRanges() {
        if (useSingleHueRange_) {
            int lo = std::clamp(hSingleMin_, 0, 180);
            int hi = std::clamp(hSingleMax_, 0, 180);
            if (hi < lo) hi = lo;
            rangeLow1_ = cv::Scalar(lo, static_cast<double>(sMin_), static_cast<double>(vMin_));
            rangeHigh1_ = cv::Scalar(hi, 255.0, 255.0);
            rangeLow2_ = cv::Scalar(0, 0, 0);
            rangeHigh2_ = cv::Scalar(0, 0, 0);
        } else {
            int lo1 = std::clamp(hLowMax_, 0, 180);
            int hi1 = std::clamp(hHighMin_, 0, 180);
            rangeLow1_ = cv::Scalar(0, static_cast<double>(sMin_), static_cast<double>(vMin_));
            rangeHigh1_ = cv::Scalar(lo1, 255.0, 255.0);
            rangeLow2_ = cv::Scalar(hi1, static_cast<double>(sMin_), static_cast<double>(vMin_));
            rangeHigh2_ = cv::Scalar(180, 255.0, 255.0);
        }
    }

    cv::Point findTopTip(const std::vector<cv::Point>& contour, const cv::Point& center) const {
        if (contour.empty()) return center;

        // 1. Encontra a extremidade mais distante do centroide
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

        // 2. Encontra a extremidade oposta (lado contrario em relacao ao centro)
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

        // 3. Seleciona a ponta superior (menor Y na imagem)
        cv::Point tip = (maxDist2 < 0.0 || p1.y <= p2.y) ? p1 : p2;

        // 4. Recua 6 pixels em direcao ao centro para centralizar o ponto na ponta
        double toCenterX = center.x - tip.x;
        double toCenterY = center.y - tip.y;
        double dist = std::hypot(toCenterX, toCenterY);
        if (dist > 12.0) {
            tip.x += static_cast<int>((toCenterX / dist) * 6.0);
            tip.y += static_cast<int>((toCenterY / dist) * 6.0);
        }

        return tip;
    }

public:
    explicit RedTracker(double minArea = 600.0)
        : position_(-1, -1),
          detected_(false),
          minArea_(std::clamp(minArea, 50.0, 5000.0)),
          morphKernel_(cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(5, 5))) {
        recomputeRanges();
    }

    void update(const cv::Mat& bgrFrame) {
        if (bgrFrame.empty()) {
            bestContour_.clear();
            detected_ = false;
            return;
        }

        cv::GaussianBlur(bgrFrame, blurred_, cv::Size(5, 5), 0);
        cv::cvtColor(blurred_, hsv_, cv::COLOR_BGR2HSV);

        cv::inRange(hsv_, rangeLow1_, rangeHigh1_, mask1_);
        if (useSingleHueRange_) {
            mask1_.copyTo(mask_);
        } else {
            cv::inRange(hsv_, rangeLow2_, rangeHigh2_, mask2_);
            cv::bitwise_or(mask1_, mask2_, mask_);
        }

        cv::morphologyEx(mask_, mask_, cv::MORPH_OPEN, morphKernel_, cv::Point(-1, -1), 2);
        cv::morphologyEx(mask_, mask_, cv::MORPH_CLOSE, morphKernel_, cv::Point(-1, -1), 2);

        std::vector<std::vector<cv::Point>> contours;
        cv::findContours(mask_, contours, cv::RETR_EXTERNAL, cv::CHAIN_APPROX_SIMPLE);

        double maxArea = 0.0;
        int bestIdx = -1;
        for (size_t i = 0; i < contours.size(); ++i) {
            double area = cv::contourArea(contours[i]);
            if (area > maxArea) {
                maxArea = area;
                bestIdx = static_cast<int>(i);
            }
        }

        if (bestIdx != -1 && maxArea > minArea_) {
            bestContour_ = contours[bestIdx];
            cv::Moments m = cv::moments(bestContour_);
            if (m.m00 > 0.0) {
                cv::Point center(
                    static_cast<int>(m.m10 / m.m00),
                    static_cast<int>(m.m01 / m.m00)
                );
                position_ = findTopTip(bestContour_, center);
                detected_ = true;
                return;
            }
        }

        bestContour_.clear();
        detected_ = false;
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
                // H no OpenCV (8-bit) varia em [0, 180) representando [0, 360) graus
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

        sMin_ = static_cast<int>(std::clamp(std::lround(meanS - marginS), 0L, 255L));
        vMin_ = static_cast<int>(std::clamp(std::lround(meanV - marginV), 0L, 255L));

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

        recomputeRanges();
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
        recomputeRanges();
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
        return file.good();
    }

    bool loadConfig(const std::string& path = "tracker_config.txt") {
        std::ifstream file(path);
        if (!file.is_open()) return false;

        bool newUseSingle = useSingleHueRange_;
        int newHLowMax = hLowMax_;
        int newHHighMin = hHighMin_;
        int newHSingleMin = hSingleMin_;
        int newHSingleMax = hSingleMax_;
        int newSMin = sMin_;
        int newVMin = vMin_;
        double newMinArea = minArea_;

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
            if (val.empty()) continue;

            try {
                if (key == "useSingleHueRange") {
                    newUseSingle = (std::stoi(val) != 0);
                } else if (key == "hLowMax") {
                    newHLowMax = std::clamp(std::stoi(val), 0, 180);
                } else if (key == "hHighMin") {
                    newHHighMin = std::clamp(std::stoi(val), 0, 180);
                } else if (key == "hSingleMin") {
                    newHSingleMin = std::clamp(std::stoi(val), 0, 180);
                } else if (key == "hSingleMax") {
                    newHSingleMax = std::clamp(std::stoi(val), 0, 180);
                } else if (key == "sMin") {
                    newSMin = std::clamp(std::stoi(val), 0, 255);
                } else if (key == "vMin") {
                    newVMin = std::clamp(std::stoi(val), 0, 255);
                } else if (key == "minArea") {
                    newMinArea = std::clamp(std::stod(val), 50.0, 5000.0);
                }
            } catch (...) {
                // Linha malformada ignorada sem corromper o restante
            }
        }

        if (newHSingleMax < newHSingleMin) {
            std::swap(newHSingleMin, newHSingleMax);
        }

        useSingleHueRange_ = newUseSingle;
        hLowMax_ = newHLowMax;
        hHighMin_ = newHHighMin;
        hSingleMin_ = newHSingleMin;
        hSingleMax_ = newHSingleMax;
        sMin_ = newSMin;
        vMin_ = newVMin;
        minArea_ = newMinArea;

        recomputeRanges();
        return true;
    }

    static std::string trim(const std::string& s) {
        size_t a = s.find_first_not_of(" \t\r\n");
        if (a == std::string::npos) return "";
        size_t b = s.find_last_not_of(" \t\r\n");
        return s.substr(a, b - a + 1);
    }

    int getHLowMax() const { return hLowMax_; }
    int getHHighMin() const { return hHighMin_; }
    int getHSingleMin() const { return hSingleMin_; }
    int getHSingleMax() const { return hSingleMax_; }
    int getSMin() const { return sMin_; }
    int getVMin() const { return vMin_; }
    double getMinArea() const { return minArea_; }
    bool getUseSingleHueRange() const { return useSingleHueRange_; }

    void setHLowMax(int v) { hLowMax_ = std::clamp(v, 0, 180); recomputeRanges(); }
    void setHHighMin(int v) { hHighMin_ = std::clamp(v, 0, 180); recomputeRanges(); }
    void setHSingleMin(int v) { hSingleMin_ = std::clamp(v, 0, 180); recomputeRanges(); }
    void setHSingleMax(int v) { hSingleMax_ = std::clamp(v, 0, 180); recomputeRanges(); }
    void setSMin(int v) { sMin_ = std::clamp(v, 0, 255); recomputeRanges(); }
    void setVMin(int v) { vMin_ = std::clamp(v, 0, 255); recomputeRanges(); }
    void setMinArea(double v) { minArea_ = std::clamp(v, 50.0, 5000.0); }
    void setUseSingleHueRange(bool v) { useSingleHueRange_ = v; recomputeRanges(); }

    const cv::Mat& getMask() const { return mask_; }

    void draw(cv::Mat& frame) const {
        if (detected_) {
            if (!bestContour_.empty()) {
                std::vector<std::vector<cv::Point>> drawContours = {bestContour_};
                cv::drawContours(frame, drawContours, 0, cv::Scalar(0, 255, 0), 2, cv::LINE_AA);
            }
            cv::circle(frame, position_, 10, cv::Scalar(255, 0, 0), -1, cv::LINE_AA);
            cv::circle(frame, position_, 10, cv::Scalar(255, 255, 255), 2, cv::LINE_AA);
        }
    }

    bool isDetected() const { return detected_; }
    cv::Point getPosition() const { return position_; }
};