#pragma once

#include <string>
#include <unordered_map>
#include <memory>
#include <vector>
#include <nlohmann/json.hpp>

#include "models/Policy.hpp"
#include "models/Promotion.hpp"

namespace unciv {

// GameBasics - matches original project's GameBasics class
// b659e3b37: upstream switched these collections to LinkedHashLists so that the
// order of the json files survives into the picker screens. The port uses hash
// maps, so a screen that wants the json order has to sort its own list.
class GameBasics {
public:
    static GameBasics& instance();
    
    // Data maps
    std::unordered_map<std::string, std::unique_ptr<class Terrain>> terrains;
    std::unordered_map<std::string, std::unique_ptr<class TileImprovement>> improvements;
    std::unordered_map<std::string, std::unique_ptr<class TileResource>> resources;
    std::unordered_map<std::string, std::unique_ptr<class Building>> buildings;
    std::unordered_map<std::string, std::unique_ptr<class Technology>> technologies;
    std::unordered_map<std::string, std::unique_ptr<class Unit>> units;
    // f7e7506b7: social policies, kept as branches because that is how they are
    // picked - Policies below is the same thing flat, by name.
    std::unordered_map<std::string, PolicyBranch> PolicyBranches;
    std::unordered_map<std::string, Policy> Policies;
    std::unordered_map<std::string, Promotion> promotions;
    std::unordered_map<std::string, std::string> civilizations;
    std::unordered_map<std::string, std::string> leaders;
    // Readable civilization name ("Babylon", "Rome", ...) -> leader name.
    std::unordered_map<std::string, std::string> civilizationLeaders;
    // Readable civilization name -> {primaryColor, secondaryColor} hex codes.
    std::unordered_map<std::string, std::pair<std::string, std::string>> civilizationColors;
    // c6ebb733a: city names belong to the civilization, not to the city - the
    // nth city of Babylon is named from Babylon's list.
    std::unordered_map<std::string, std::vector<std::string>> civilizationCities;
    // 53e332e9e: every lesson the game can teach, by name - the texts themselves
    // are read out of Tutorials.json so that no screen has to carry them.
    std::unordered_map<std::string, std::vector<std::string>> tutorials;

    // Load from JSON files
    bool loadFromDirectory(const std::string& path);

    // 53e332e9e: the paragraphs of one lesson, empty when there is no such
    // lesson (or it has not been loaded).
    std::vector<std::string> tutorialTexts(const std::string& tutorialName) const;
    
private:
    GameBasics() = default;
    GameBasics(const GameBasics&) = delete;
    GameBasics& operator=(const GameBasics&) = delete;
};

} // namespace unciv