#include "core/GameConfig.hpp"
#include "core/Version.hpp"

#include <iostream>

int main(int argc, char* argv[]) {
    std::cout << "UnCiv.cpp v" << UNCIV_VERSION << std::endl;
    std::cout << "A Civ-like game for Desktop (C++ port)" << std::endl;
    
    // TODO: Initialize game
    // GameConfig config;
    // Game game(config);
    // game.run();
    
    return 0;
}