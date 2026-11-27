#include <opencv2/opencv.hpp>
#include <iostream>
#include <exception>
#include "RhythmGame.hpp"

using namespace cv;
using namespace std;

int main() {
    try {
        RhythmGame game(0, 1280, 720, 4);
        game.run();
    } catch (const exception& e) {
        cerr << "[Erro Fatal] " << e.what() << endl;
        return -1;
    }

    return 0;
}