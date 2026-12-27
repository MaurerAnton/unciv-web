#pragma once

#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/metadata/BaseRuleset.hpp"
#include "unciv/models/metadata/Player.hpp"

namespace unciv::models::metadata {

// Mirrors com.unciv.models.metadata.GameParameters.
// Default values represent the default new game configuration.
class GameParameters {
public:
    static constexpr const char* kDefaultSpeed = "Quick";

    std::string difficulty = "Prince";
    // Speed name string (not an instance of ruleset::Speed).
    std::string speed = kDefaultSpeed;

    bool randomNumberOfPlayers = false;
    int minNumberOfPlayers = 3;
    int maxNumberOfPlayers = 3;
    std::vector<Player> players;

    bool randomNumberOfCityStates = false;
    int minNumberOfCityStates = 6;
    int maxNumberOfCityStates = 6;
    int numberOfCityStates = 6;

    bool enableRandomNationsPool = false;
    std::vector<std::string> randomNationsPool;

    bool noCityRazing = false;
    bool noBarbarians = false;
    bool ragingBarbarians = false;
    bool oneCityChallenge = false;
    bool godMode = false;
    bool nuclearWeaponsEnabled = true;
    bool espionageEnabled = false;
    bool noStartBias = false;
    bool shufflePlayerOrder = false;
    bool allowDuplicateCivs = false;

    std::vector<std::string> victoryTypes;
    std::string startingEra = "Ancient era";

    // Deprecated since Unciv 4.21.0; retained for save compatibility with showCivilizationStats.
    bool showVictoryStats = true;
    bool showDemographics = false;
    bool showRankings = true;
    bool showCharts = true;
    bool hideOtherCivilizationStats = false;
    bool showAdditionalRankingTypes = false;

    // Multiplayer parameters
    bool isOnlineMultiplayer = false;
    std::optional<std::string> multiplayerServerUrl = std::nullopt;
    bool anyoneCanSpectate = true;
    // After this amount of minutes, anyone can choose to skip turn of the current player.
    int minutesUntilSkipTurn = 60 * 24;
    // Initial player timer before they can be forced to resign permanently.
    int minutesUntilForceResign = 3 * 24 * 60;
    // Time a player recovers on their timer per turn (not added if turn was skipped).
    int minutesRecoveredPerTurn = 60 * 24;

    std::string baseRuleset;
    gdx::OrderedSet<std::string> mods;

    int maxTurns = 500;

    std::string acceptedModCheckErrors;

    GameParameters();

    // Mirrors Kotlin's custom getter/setter for `showCivilizationStats: Boolean?`:
    //   get() = field ?: showVictoryStats
    //   set(value) { field = value; if (value != null) showVictoryStats = value }
    bool getShowCivilizationStats() const;
    std::optional<bool> getShowCivilizationStatsRaw() const { return showCivilizationStats_; }
    void setShowCivilizationStats(std::optional<bool> value);
    void setShowCivilizationStats(bool value);

    // Deep clone; intentionally resets `godMode` to false, matching upstream.
    GameParameters clone() const;

    // Debug and GameStarter console representation.
    std::string toString() const;

    // Returns a fresh OrderedSet containing `baseRuleset` first, followed by `mods` in order.
    gdx::OrderedSet<std::string> getModsAndBaseRuleset() const;

    bool operator==(const GameParameters& other) const;
    bool operator!=(const GameParameters& other) const { return !(*this == other); }

    nlohmann::json toJson() const;
    static GameParameters fromJson(const nlohmann::json& j);

private:
    std::optional<bool> showCivilizationStats_ = std::nullopt;
};

void to_json(nlohmann::json& j, const GameParameters& params);
void from_json(const nlohmann::json& j, GameParameters& params);

} // namespace unciv::models::metadata
