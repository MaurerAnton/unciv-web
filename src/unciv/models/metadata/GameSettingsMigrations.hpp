#pragma once

#include <nlohmann/json.hpp>

#include "unciv/models/metadata/GameSettings.hpp"

namespace unciv::models::metadata {

// Mirrors com.unciv.models.metadata.GameSettingsMigrations.kt.
constexpr int kCurrentGameSettingsVersion = 2;

// Applies legacy JSON schema migrations to a deserialized GameSettings instance.
void doMigrations(GameSettings& settings, const nlohmann::json& json);

// Returns true when settings.version differs from kCurrentGameSettingsVersion (including nullopt).
bool isMigrationNecessary(const GameSettings& settings);

} // namespace unciv::models::metadata
