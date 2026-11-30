#pragma once

#include <opencv2/opencv.hpp>
#if CV_VERSION_MAJOR >= 5
#include <opencv2/geometry/2d.hpp>
#endif

using namespace cv;

class RedTracker {
private:
    Point position_;
    bool detected_;
    double minArea_;
    Mat hsv_, mask1_, mask2_, mask_;

public:
    explicit RedTracker(double minArea = 600.0)
        : position_(-1, -1), detected_(false), minArea_(minArea) {}

    void update(const Mat& bgrFrame) {
        cvtColor(bgrFrame, hsv_, COLOR_BGR2HSV);

        inRange(hsv_, Scalar(0, 120, 70), Scalar(10, 255, 255), mask1_);
        inRange(hsv_, Scalar(170, 120, 70), Scalar(180, 255, 255), mask2_);
        mask_ = mask1_ | mask2_;

        erode(mask_, mask_, Mat(), Point(-1, -1), 2);
        dilate(mask_, mask_, Mat(), Point(-1, -1), 2);

        Moments m = moments(mask_, true);
        if (m.m00 > minArea_) {
            position_ = Point(static_cast<int>(m.m10 / m.m00), static_cast<int>(m.m01 / m.m00));
            detected_ = true;
        } else {
            detected_ = false;
        }
    }

    void draw(Mat& frame) const {
        if (detected_) {
            circle(frame, position_, 10, Scalar(255, 0, 0), -1, LINE_AA);
        }
    }

    bool isDetected() const { return detected_; }
    Point getPosition() const { return position_; }
};