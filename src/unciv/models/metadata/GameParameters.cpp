#include "unciv/models/metadata/GameParameters.hpp"

#include <algorithm>
#include <cstddef>
#include <sstream>
#include <utility>

namespace unciv::models::metadata {

namespace {

int readIntField(const nlohmann::json& j, const char* key, int fallback) {
    if (!j.contains(key)) return fallback;
    const auto& v = j.at(key);
    if (v.is_number_integer()) return v.get<int>();
    if (v.is_number()) return static_cast<int>(v.get<double>());
    return fallback;
}

bool readBoolField(const nlohmann::json& j, const char* key, bool fallback) {
    if (!j.contains(key)) return fallback;
    const auto& v = j.at(key);
    if (v.is_boolean()) return v.get<bool>();
    return fallback;
}

std::string readStringField(const nlohmann::json& j, const char* key, const std::string& fallback) {
    if (!j.contains(key)) return fallback;
    const auto& v = j.at(key);
    if (v.is_string()) return v.get<std::string>();
    return fallback;
}

std::string formatModsSummary(const gdx::OrderedSet<std::string>& mods) {
    if (mods.empty()) {
        return "no mods";
    }
    // Mirrors Kotlin: mods.joinToString(",", "mods=(", ")", 6)
    std::ostringstream oss;
    oss << "mods=(";
    constexpr std::size_t kLimit = 6;
    std::size_t count = 0;
    for (const auto& mod : mods) {
        if (count > 0) {
            oss << ',';
        }
        if (count == kLimit) {
            oss << "...";
            break;
        }
        oss << mod;
        ++count;
    }
    oss << ')';
    return oss.str();
}

} // namespace

GameParameters::GameParameters()
    : baseRuleset(fullName(BaseRuleset::Civ_V_GnK)) {
    players.reserve(4);
    players.emplace_back(Player::kDefaultChosenCiv, PlayerType::Human);
    for (int i = 0; i < 3; ++i) {
        players.emplace_back();
    }
}

bool GameParameters::getShowCivilizationStats() const {
    return showCivilizationStats_.value_or(showVictoryStats);
}

void GameParameters::setShowCivilizationStats(std::optional<bool> value) {
    showCivilizationStats_ = value;
    if (value.has_value()) {
        showVictoryStats = *value;
    }
}

void GameParameters::setShowCivilizationStats(bool value) {
    showCivilizationStats_ = value;
    showVictoryStats = value;
}

GameParameters GameParameters::clone() const {
    GameParameters parameters;
    parameters.difficulty = difficulty;
    parameters.speed = speed;
    parameters.randomNumberOfPlayers = randomNumberOfPlayers;
    parameters.minNumberOfPlayers = minNumberOfPlayers;
    parameters.maxNumberOfPlayers = maxNumberOfPlayers;
    parameters.players.clear();
    parameters.players.reserve(players.size());
    for (const auto& player : players) {
        parameters.players.push_back(player.clone());
    }
    parameters.randomNumberOfCityStates = randomNumberOfCityStates;
    parameters.minNumberOfCityStates = minNumberOfCityStates;
    parameters.maxNumberOfCityStates = maxNumberOfCityStates;
    parameters.numberOfCityStates = numberOfCityStates;
    parameters.enableRandomNationsPool = enableRandomNationsPool;
    parameters.randomNationsPool = randomNationsPool;
    parameters.noCityRazing = noCityRazing;
    parameters.noBarbarians = noBarbarians;
    parameters.ragingBarbarians = ragingBarbarians;
    parameters.oneCityChallenge = oneCityChallenge;
    // godMode intentionally reset on clone.
    parameters.godMode = false;
    parameters.nuclearWeaponsEnabled = nuclearWeaponsEnabled;
    parameters.espionageEnabled = espionageEnabled;
    parameters.noStartBias = noStartBias;
    parameters.shufflePlayerOrder = shufflePlayerOrder;
    parameters.allowDuplicateCivs = allowDuplicateCivs;
    parameters.victoryTypes = victoryTypes;
    parameters.startingEra = startingEra;
    parameters.setShowCivilizationStats(getShowCivilizationStats());
    parameters.showDemographics = showDemographics;
    parameters.showRankings = showRankings;
    parameters.showCharts = showCharts;
    parameters.hideOtherCivilizationStats = hideOtherCivilizationStats;
    parameters.showAdditionalRankingTypes = showAdditionalRankingTypes;
    parameters.isOnlineMultiplayer = isOnlineMultiplayer;
    parameters.multiplayerServerUrl = multiplayerServerUrl;
    parameters.anyoneCanSpectate = anyoneCanSpectate;
    parameters.minutesUntilSkipTurn = minutesUntilSkipTurn;
    parameters.minutesUntilForceResign = minutesUntilForceResign;
    parameters.minutesRecoveredPerTurn = minutesRecoveredPerTurn;
    parameters.baseRuleset = baseRuleset;
    parameters.mods = mods;
    parameters.maxTurns = maxTurns;
    parameters.acceptedModCheckErrors = acceptedModCheckErrors;
    return parameters;
}

std::string GameParameters::toString() const {
    std::vector<std::string> parts;
    parts.reserve(16);

    parts.push_back(difficulty + " " + speed + " " + startingEra);

    const auto humanCount = std::count_if(
        players.begin(), players.end(),
        [](const Player& p) { return p.playerType == PlayerType::Human; });
    const auto aiCount = std::count_if(
        players.begin(), players.end(),
        [](const Player& p) { return p.playerType == PlayerType::AI; });

    parts.push_back(std::to_string(humanCount) + " " + playerTypeName(PlayerType::Human));
    parts.push_back(std::to_string(aiCount) + " " + playerTypeName(PlayerType::AI));

    if (randomNumberOfPlayers) {
        parts.push_back("Random number of Players: " + std::to_string(minNumberOfPlayers) +
                        ".." + std::to_string(maxNumberOfPlayers));
    }
    if (randomNumberOfCityStates) {
        parts.push_back("Random number of City-States: " + std::to_string(minNumberOfCityStates) +
                        ".." + std::to_string(maxNumberOfCityStates));
    } else {
        parts.push_back(std::to_string(numberOfCityStates) + " CS");
    }

    if (isOnlineMultiplayer) parts.push_back("Online Multiplayer");
    if (noBarbarians) parts.push_back("No barbs");
    if (ragingBarbarians) parts.push_back("Raging barbs");
    if (oneCityChallenge) parts.push_back("OCC");
    if (!nuclearWeaponsEnabled) parts.push_back("No nukes");
    if (godMode) parts.push_back("God mode");

    parts.push_back("Enabled Victories: " + gdx::str::join(victoryTypes, ", "));
    parts.push_back(baseRuleset);
    parts.push_back(formatModsSummary(mods));

    return gdx::str::join(parts, ", ", "(", ")");
}

gdx::OrderedSet<std::string> GameParameters::getModsAndBaseRuleset() const {
    gdx::OrderedSet<std::string> result;
    result.add(baseRuleset);
    for (const auto& mod : mods) {
        result.add(mod);
    }
    return result;
}

bool GameParameters::operator==(const GameParameters& other) const {
    return difficulty == other.difficulty &&
           speed == other.speed &&
           randomNumberOfPlayers == other.randomNumberOfPlayers &&
           minNumberOfPlayers == other.minNumberOfPlayers &&
           maxNumberOfPlayers == other.maxNumberOfPlayers &&
           players == other.players &&
           randomNumberOfCityStates == other.randomNumberOfCityStates &&
           minNumberOfCityStates == other.minNumberOfCityStates &&
           maxNumberOfCityStates == other.maxNumberOfCityStates &&
           numberOfCityStates == other.numberOfCityStates &&
           enableRandomNationsPool == other.enableRandomNationsPool &&
           randomNationsPool == other.randomNationsPool &&
           noCityRazing == other.noCityRazing &&
           noBarbarians == other.noBarbarians &&
           ragingBarbarians == other.ragingBarbarians &&
           oneCityChallenge == other.oneCityChallenge &&
           godMode == other.godMode &&
           nuclearWeaponsEnabled == other.nuclearWeaponsEnabled &&
           espionageEnabled == other.espionageEnabled &&
           noStartBias == other.noStartBias &&
           shufflePlayerOrder == other.shufflePlayerOrder &&
           allowDuplicateCivs == other.allowDuplicateCivs &&
           victoryTypes == other.victoryTypes &&
           startingEra == other.startingEra &&
           showVictoryStats == other.showVictoryStats &&
           getShowCivilizationStats() == other.getShowCivilizationStats() &&
           showDemographics == other.showDemographics &&
           showRankings == other.showRankings &&
           showCharts == other.showCharts &&
           hideOtherCivilizationStats == other.hideOtherCivilizationStats &&
           showAdditionalRankingTypes == other.showAdditionalRankingTypes &&
           isOnlineMultiplayer == other.isOnlineMultiplayer &&
           multiplayerServerUrl == other.multiplayerServerUrl &&
           anyoneCanSpectate == other.anyoneCanSpectate &&
           minutesUntilSkipTurn == other.minutesUntilSkipTurn &&
           minutesUntilForceResign == other.minutesUntilForceResign &&
           minutesRecoveredPerTurn == other.minutesRecoveredPerTurn &&
           baseRuleset == other.baseRuleset &&
           mods == other.mods &&
           maxTurns == other.maxTurns &&
           acceptedModCheckErrors == other.acceptedModCheckErrors;
}

nlohmann::json GameParameters::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    j["difficulty"] = difficulty;
    j["speed"] = speed;

    j["randomNumberOfPlayers"] = randomNumberOfPlayers;
    j["minNumberOfPlayers"] = minNumberOfPlayers;
    j["maxNumberOfPlayers"] = maxNumberOfPlayers;

    nlohmann::json playersArr = nlohmann::json::array();
    for (const auto& player : players) {
        playersArr.push_back(player.toJson());
    }
    j["players"] = std::move(playersArr);

    j["randomNumberOfCityStates"] = randomNumberOfCityStates;
    j["minNumberOfCityStates"] = minNumberOfCityStates;
    j["maxNumberOfCityStates"] = maxNumberOfCityStates;
    j["numberOfCityStates"] = numberOfCityStates;

    j["enableRandomNationsPool"] = enableRandomNationsPool;
    j["randomNationsPool"] = randomNationsPool;

    j["noCityRazing"] = noCityRazing;
    j["noBarbarians"] = noBarbarians;
    j["ragingBarbarians"] = ragingBarbarians;
    j["oneCityChallenge"] = oneCityChallenge;
    j["godMode"] = godMode;
    j["nuclearWeaponsEnabled"] = nuclearWeaponsEnabled;
    j["espionageEnabled"] = espionageEnabled;
    j["noStartBias"] = noStartBias;
    j["shufflePlayerOrder"] = shufflePlayerOrder;
    j["allowDuplicateCivs"] = allowDuplicateCivs;

    j["victoryTypes"] = victoryTypes;
    j["startingEra"] = startingEra;

    j["showVictoryStats"] = showVictoryStats;
    if (showCivilizationStats_.has_value()) {
        j["showCivilizationStats"] = *showCivilizationStats_;
    }
    j["showDemographics"] = showDemographics;
    j["showRankings"] = showRankings;
    j["showCharts"] = showCharts;
    j["hideOtherCivilizationStats"] = hideOtherCivilizationStats;
    j["showAdditionalRankingTypes"] = showAdditionalRankingTypes;

    j["isOnlineMultiplayer"] = isOnlineMultiplayer;
    if (multiplayerServerUrl.has_value()) {
        j["multiplayerServerUrl"] = *multiplayerServerUrl;
    }
    j["anyoneCanSpectate"] = anyoneCanSpectate;
    j["minutesUntilSkipTurn"] = minutesUntilSkipTurn;
    j["minutesUntilForceResign"] = minutesUntilForceResign;
    j["minutesRecoveredPerTurn"] = minutesRecoveredPerTurn;

    j["baseRuleset"] = baseRuleset;
    j["mods"] = mods.toVector();

    j["maxTurns"] = maxTurns;
    j["acceptedModCheckErrors"] = acceptedModCheckErrors;
    return j;
}

GameParameters GameParameters::fromJson(const nlohmann::json& j) {
    GameParameters params;
    if (!j.is_object()) {
        return params;
    }

    params.difficulty = readStringField(j, "difficulty", params.difficulty);
    params.speed = readStringField(j, "speed", params.speed);

    params.randomNumberOfPlayers =
        readBoolField(j, "randomNumberOfPlayers", params.randomNumberOfPlayers);
    params.minNumberOfPlayers = readIntField(j, "minNumberOfPlayers", params.minNumberOfPlayers);
    params.maxNumberOfPlayers = readIntField(j, "maxNumberOfPlayers", params.maxNumberOfPlayers);

    if (j.contains("players") && j.at("players").is_array()) {
        params.players.clear();
        for (const auto& elem : j.at("players")) {
            params.players.push_back(Player::fromJson(elem));
        }
    }

    params.randomNumberOfCityStates =
        readBoolField(j, "randomNumberOfCityStates", params.randomNumberOfCityStates);
    params.minNumberOfCityStates =
        readIntField(j, "minNumberOfCityStates", params.minNumberOfCityStates);
    params.maxNumberOfCityStates =
        readIntField(j, "maxNumberOfCityStates", params.maxNumberOfCityStates);
    params.numberOfCityStates = readIntField(j, "numberOfCityStates", params.numberOfCityStates);

    params.enableRandomNationsPool =
        readBoolField(j, "enableRandomNationsPool", params.enableRandomNationsPool);
    if (j.contains("randomNationsPool") && j.at("randomNationsPool").is_array()) {
        params.randomNationsPool.clear();
        for (const auto& elem : j.at("randomNationsPool")) {
            if (elem.is_string()) {
                params.randomNationsPool.push_back(elem.get<std::string>());
            }
        }
    }

    params.noCityRazing = readBoolField(j, "noCityRazing", params.noCityRazing);
    params.noBarbarians = readBoolField(j, "noBarbarians", params.noBarbarians);
    params.ragingBarbarians = readBoolField(j, "ragingBarbarians", params.ragingBarbarians);
    params.oneCityChallenge = readBoolField(j, "oneCityChallenge", params.oneCityChallenge);
    params.godMode = readBoolField(j, "godMode", params.godMode);
    params.nuclearWeaponsEnabled =
        readBoolField(j, "nuclearWeaponsEnabled", params.nuclearWeaponsEnabled);
    params.espionageEnabled = readBoolField(j, "espionageEnabled", params.espionageEnabled);
    params.noStartBias = readBoolField(j, "noStartBias", params.noStartBias);
    params.shufflePlayerOrder = readBoolField(j, "shufflePlayerOrder", params.shufflePlayerOrder);
    params.allowDuplicateCivs = readBoolField(j, "allowDuplicateCivs", params.allowDuplicateCivs);

    if (j.contains("victoryTypes") && j.at("victoryTypes").is_array()) {
        params.victoryTypes.clear();
        for (const auto& elem : j.at("victoryTypes")) {
            if (elem.is_string()) {
                params.victoryTypes.push_back(elem.get<std::string>());
            }
        }
    }
    params.startingEra = readStringField(j, "startingEra", params.startingEra);

    // Read deprecated showVictoryStats first so explicit showCivilizationStats overrides it.
    params.showVictoryStats = readBoolField(j, "showVictoryStats", params.showVictoryStats);
    if (j.contains("showCivilizationStats")) {
        const auto& scs = j.at("showCivilizationStats");
        if (scs.is_boolean()) {
            params.setShowCivilizationStats(scs.get<bool>());
        } else if (scs.is_null()) {
            params.setShowCivilizationStats(std::nullopt);
        }
    }
    params.showDemographics = readBoolField(j, "showDemographics", params.showDemographics);
    params.showRankings = readBoolField(j, "showRankings", params.showRankings);
    params.showCharts = readBoolField(j, "showCharts", params.showCharts);
    params.hideOtherCivilizationStats =
        readBoolField(j, "hideOtherCivilizationStats", params.hideOtherCivilizationStats);
    params.showAdditionalRankingTypes =
        readBoolField(j, "showAdditionalRankingTypes", params.showAdditionalRankingTypes);

    params.isOnlineMultiplayer =
        readBoolField(j, "isOnlineMultiplayer", params.isOnlineMultiplayer);
    if (j.contains("multiplayerServerUrl")) {
        const auto& url = j.at("multiplayerServerUrl");
        if (url.is_string()) {
            params.multiplayerServerUrl = url.get<std::string>();
        } else if (url.is_null()) {
            params.multiplayerServerUrl = std::nullopt;
        }
    }
    params.anyoneCanSpectate = readBoolField(j, "anyoneCanSpectate", params.anyoneCanSpectate);
    params.minutesUntilSkipTurn =
        readIntField(j, "minutesUntilSkipTurn", params.minutesUntilSkipTurn);
    params.minutesUntilForceResign =
        readIntField(j, "minutesUntilForceResign", params.minutesUntilForceResign);
    params.minutesRecoveredPerTurn =
        readIntField(j, "minutesRecoveredPerTurn", params.minutesRecoveredPerTurn);

    params.baseRuleset = readStringField(j, "baseRuleset", params.baseRuleset);
    if (j.contains("mods") && j.at("mods").is_array()) {
        params.mods.clear();
        for (const auto& elem : j.at("mods")) {
            if (elem.is_string()) {
                params.mods.add(elem.get<std::string>());
            }
        }
    }

    params.maxTurns = readIntField(j, "maxTurns", params.maxTurns);
    params.acceptedModCheckErrors =
        readStringField(j, "acceptedModCheckErrors", params.acceptedModCheckErrors);

    return params;
}

void to_json(nlohmann::json& j, const GameParameters& params) {
    j = params.toJson();
}

void from_json(const nlohmann::json& j, GameParameters& params) {
    params = GameParameters::fromJson(j);
}

} // namespace unciv::models::metadata
