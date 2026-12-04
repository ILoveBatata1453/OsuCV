#pragma once

#include <opencv2/opencv.hpp>
#if CV_VERSION_MAJOR >= 5
#include <opencv2/geometry/2d.hpp>
#endif

class RedTracker {
private:
    cv::Point position_;
    bool detected_;
    double minArea_;
    cv::Mat hsv_, mask1_, mask2_, mask_;

public:
    explicit RedTracker(double minArea = 600.0)
        : position_(-1, -1), detected_(false), minArea_(minArea) {}

    void update(const cv::Mat& bgrFrame) {
        cv::cvtColor(bgrFrame, hsv_, cv::COLOR_BGR2HSV);

        cv::inRange(hsv_, cv::Scalar(0, 120, 70), cv::Scalar(10, 255, 255), mask1_);
        cv::inRange(hsv_, cv::Scalar(170, 120, 70), cv::Scalar(180, 255, 255), mask2_);
        cv::bitwise_or(mask1_, mask2_, mask_);

        cv::erode(mask_, mask_, cv::Mat(), cv::Point(-1, -1), 2);
        cv::dilate(mask_, mask_, cv::Mat(), cv::Point(-1, -1), 2);

        cv::Moments m = cv::moments(mask_, true);
        if (m.m00 > minArea_) {
            position_ = cv::Point(
                static_cast<int>(m.m10 / m.m00),
                static_cast<int>(m.m01 / m.m00)
            );
            detected_ = true;
        } else {
            detected_ = false;
        }
    }

    void draw(cv::Mat& frame) const {
        if (detected_) {
            cv::circle(frame, position_, 10, cv::Scalar(255, 0, 0), -1, cv::LINE_AA);
            cv::circle(frame, position_, 10, cv::Scalar(255, 255, 255), 2, cv::LINE_AA);
        }
    }

    bool isDetected() const { return detected_; }
    cv::Point getPosition() const { return position_; }
};