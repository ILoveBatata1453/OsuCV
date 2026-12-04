#include <iostream>
#include <exception>
#include "RhythmGame.hpp"

int main() {
    try {
        RhythmGame game(0, 1280, 720, 4);
        game.run();
    } catch (const std::exception& e) {
        std::cerr << "[Erro Fatal] " << e.what() << std::endl;
        return -1;
    }

    return 0;
}