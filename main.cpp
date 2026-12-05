#include <iostream>
#include <exception>
#include <cstdlib>
#include "RhythmGame.hpp"

int main() {
    try {
        RhythmGame game(0, 1280, 720, 4);
        game.run();
    } catch (const std::exception& e) {
        std::cerr << "[Erro Fatal] " << e.what() << std::endl;
        return EXIT_FAILURE;
    } catch (...) {
        std::cerr << "[Erro Fatal] Excecao desconhecida." << std::endl;
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}