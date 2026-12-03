#include "models/GameSettings.hpp"

namespace unciv {

nlohmann::json GameSettings::toJson() const {
    nlohmann::json j;
    j["buttonScale"] = buttonScale;
    j["labelScale"] = labelScale;
    j["musicVolume"] = musicVolume;
    j["soundVolume"] = soundVolume;
    j["isMusicOn"] = isMusicOn;
    j["isSoundOn"] = isSoundOn;
    j["tutorialsEnabled"] = tutorialsEnabled;
    j["animatedWater"] = animatedWater;
    j["language"] = language;
    j["lastGame"] = lastGame;
    j["recentGames"] = recentGames;
    return j;
}

GameSettings GameSettings::fromJson(const nlohmann::json& j) {
    GameSettings settings;
    settings.buttonScale = j.value("buttonScale", 1.0f);
    settings.labelScale = j.value("labelScale", 1.0f);
    settings.musicVolume = j.value("musicVolume", "50");
    settings.soundVolume = j.value("soundVolume", "50");
    settings.isMusicOn = j.value("isMusicOn", true);
    settings.isSoundOn = j.value("isSoundOn", true);
    settings.tutorialsEnabled = j.value("tutorialsEnabled", true);
    settings.animatedWater = j.value("animatedWater", true);
    settings.language = j.value("language", "English");
    settings.lastGame = j.value("lastGame", "");
    settings.recentGames = j.value("recentGames", std::vector<std::string>());
    return settings;
}

} // namespace unciv