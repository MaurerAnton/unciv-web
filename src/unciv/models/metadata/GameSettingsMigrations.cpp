#include "unciv/models/metadata/GameSettingsMigrations.hpp"

#include <chrono>
#include <cstdint>
#include <string>

namespace unciv::models::metadata {

namespace {

void migrateMultiplayerSettings(GameSettings& settings, const nlohmann::json& json) {
    if (!json.is_object()) {
        return;
    }

    if (json.contains("userId") && json.at("userId").is_string()) {
        settings.multiplayer.setUserId(json.at("userId").get<std::string>());
    }
    if (json.contains("multiplayerServer") && json.at("multiplayerServer").is_string()) {
        settings.multiplayer.setServer(json.at("multiplayerServer").get<std::string>());
    }
    if (json.contains("multiplayerTurnCheckerEnabled") &&
        json.at("multiplayerTurnCheckerEnabled").is_boolean()) {
        settings.multiplayer.turnCheckerEnabled =
            json.at("multiplayerTurnCheckerEnabled").get<bool>();
    }
    if (json.contains("multiplayerTurnCheckerPersistentNotificationEnabled") &&
        json.at("multiplayerTurnCheckerPersistentNotificationEnabled").is_boolean()) {
        settings.multiplayer.turnCheckerPersistentNotificationEnabled =
            json.at("multiplayerTurnCheckerPersistentNotificationEnabled").get<bool>();
    }
    if (json.contains("multiplayerTurnCheckerDelayInMinutes") &&
        json.at("multiplayerTurnCheckerDelayInMinutes").is_number()) {
        const auto& delayVal = json.at("multiplayerTurnCheckerDelayInMinutes");
        const std::int64_t minutes = delayVal.is_number_integer()
                                         ? delayVal.get<std::int64_t>()
                                         : static_cast<std::int64_t>(delayVal.get<double>());
        settings.multiplayer.turnCheckerDelay =
            std::chrono::duration_cast<gdx::Duration>(std::chrono::minutes(minutes));
    }
}

void migrateAutomaticPromotions(GameSettings& settings) {
    if (!settings.automatedUnitsChoosePromotions) {
        return;
    }
    settings.automaticPromotions = GameSettings::AutomaticPromotions::ForAutomatedUnits;
    settings.automatedUnitsChoosePromotions = false;
}

} // namespace

void doMigrations(GameSettings& settings, const nlohmann::json& json) {
    if (!settings.version.has_value()) {
        migrateMultiplayerSettings(settings, json);
        settings.version = 1;
    }
    migrateAutomaticPromotions(settings);
}

bool isMigrationNecessary(const GameSettings& settings) {
    return !settings.version.has_value() || *settings.version != kCurrentGameSettingsVersion;
}

} // namespace unciv::models::metadata
