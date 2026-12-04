#pragma once

#include <opencv2/opencv.hpp>
#include <vector>
#include <cmath>
#if CV_VERSION_MAJOR >= 5
#include <opencv2/geometry/2d.hpp>
#endif

class RedTracker {
private:
    cv::Point position_;
    bool detected_;
    double minArea_;
    cv::Mat blurred_, hsv_, mask1_, mask2_, mask_;
    std::vector<cv::Point> bestContour_;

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

        // 2. Encontra a extremidade oposta (lado contrário em relação ao centro)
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

        // 4. Recua 6 pixels em direção ao centro para centralizar o ponto na ponta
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
        : position_(-1, -1), detected_(false), minArea_(minArea) {}

    void update(const cv::Mat& bgrFrame) {
        cv::GaussianBlur(bgrFrame, blurred_, cv::Size(5, 5), 0);
        cv::cvtColor(blurred_, hsv_, cv::COLOR_BGR2HSV);

        cv::inRange(hsv_, cv::Scalar(0, 145, 80), cv::Scalar(8, 255, 255), mask1_);
        cv::inRange(hsv_, cv::Scalar(172, 145, 80), cv::Scalar(180, 255, 255), mask2_);
        cv::bitwise_or(mask1_, mask2_, mask_);

        cv::Mat kernel = cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(5, 5));
        cv::morphologyEx(mask_, mask_, cv::MORPH_OPEN, kernel, cv::Point(-1, -1), 2);
        cv::morphologyEx(mask_, mask_, cv::MORPH_CLOSE, kernel, cv::Point(-1, -1), 2);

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