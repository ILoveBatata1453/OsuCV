#pragma once

#include <opencv2/opencv.hpp>
#include <vector>
#include <random>
#include <string>
#include <algorithm>

using namespace cv;
using namespace std;

class Target {
private:
    int id_;
    Point center_;
    int radius_;

public:
    Target(int id, int radius = 52)
        : id_(id), center_(0, 0), radius_(radius) {}

    int getId() const { return id_; }
    Point getCenter() const { return center_; }
    int getRadius() const { return radius_; }

    bool contains(const Point& pt) const {
        return norm(pt - center_) <= radius_;
    }

    void reposition(int frameWidth, int frameHeight, const vector<Target>& allTargets) {
        static mt19937 rng(random_device{}());
        int margin = radius_ + 50;

        uniform_int_distribution<int> distX(margin, max(margin + 1, frameWidth - margin));
        uniform_int_distribution<int> distY(margin + 60, max(margin + 61, frameHeight - margin));

        Point candidate;
        for (int attempt = 0; attempt < 60; ++attempt) {
            candidate = Point(distX(rng), distY(rng));
            bool overlap = false;

            for (const auto& other : allTargets) {
                if (other.getId() == id_) continue;
                if (norm(candidate - other.getCenter()) < radius_ * 2.8) {
                    overlap = true;
                    break;
                }
            }

            if (!overlap) {
                center_ = candidate;
                return;
            }
        }
        center_ = candidate;
    }

    void draw(Mat& frame, bool isCurrent, bool pulseActive, double beatFraction) const {
        const Scalar darkInk(20, 20, 25);
        const Scalar darkRing(35, 35, 45);

        if (isCurrent) {
            int ringRadius = radius_ + static_cast<int>((1.0 - beatFraction) * 75);
            circle(frame, center_, ringRadius, darkRing, 3, LINE_AA);

            Scalar fillColor = pulseActive ? Scalar(70, 225, 90) : Scalar(60, 200, 240);
            circle(frame, center_, radius_, fillColor, -1, LINE_AA);
            circle(frame, center_, radius_, darkInk, 3, LINE_AA);
        } else {
            Scalar idleFill(175, 185, 195);
            circle(frame, center_, radius_, idleFill, -1, LINE_AA);
            circle(frame, center_, radius_, Scalar(55, 60, 70), 3, LINE_AA);
        }

        string label = to_string(id_ + 1);
        int baseline = 0;
        Size textSize = getTextSize(label, FONT_HERSHEY_SIMPLEX, 1.1, 2, &baseline);
        Point textOrg(center_.x - textSize.width / 2, center_.y + textSize.height / 2);

        putText(frame, label, textOrg, FONT_HERSHEY_SIMPLEX, 1.1, darkInk, 3, LINE_AA);
    }
};