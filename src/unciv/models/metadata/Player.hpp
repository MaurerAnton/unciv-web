#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include <nlohmann/json.hpp>

#include "unciv/ForwardDecls.hpp"

namespace unciv::models::metadata {

// Mirrors com.unciv.logic.civilization.PlayerType without introducing cross-layer
// header dependencies or ODR conflicts with future logic::civilization headers.
enum class PlayerType {
    AI,
    Human
};

const std::string& playerTypeName(PlayerType type);
std::optional<PlayerType> playerTypeFromName(std::string_view name);

void to_json(nlohmann::json& j, PlayerType type);
void from_json(const nlohmann::json& j, PlayerType& type);

class Player {
public:
    static constexpr const char* kDefaultChosenCiv = "Random";

    std::string chosenCiv = kDefaultChosenCiv;
    PlayerType playerType = PlayerType::AI;
    std::string playerId;

    // Transient reference resolved via setNationTransient(ruleset); not serialized.
    std::shared_ptr<ruleset::nation::Nation> chosenNation;

    Player();
    Player(std::string chosenCiv,
           PlayerType playerType = PlayerType::AI,
           std::string playerId = "");
    Player(std::shared_ptr<ruleset::nation::Nation> nation,
           std::string nationName,
           PlayerType playerType = PlayerType::AI,
           std::string playerId = "");

    // Mirrors Kotlin's `constructor(chosenNation: Nation, playerType, playerId)`.
    // Available once `unciv::models::ruleset::nation::Nation` is complete.
    template <typename NationT,
              std::enable_if_t<std::is_same_v<NationT, ruleset::nation::Nation>, int> = 0>
    explicit Player(std::shared_ptr<NationT> nation,
                    PlayerType type = PlayerType::AI,
                    std::string id = "")
        : chosenCiv(nation ? nation->name : std::string(kDefaultChosenCiv)),
          playerType(type),
          playerId(std::move(id)),
          chosenNation(std::move(nation)) {}

    Player(const Player& other);
    Player& operator=(const Player& other);
    Player(Player&& other) noexcept;
    Player& operator=(Player&& other) noexcept;
    ~Player();

    void setNationTransient(std::shared_ptr<ruleset::nation::Nation> nation);
    void setNationTransient(
        const std::function<std::shared_ptr<ruleset::nation::Nation>(const std::string&)>& resolver);

    // Mirrors Kotlin's `fun setNationTransient(ruleset: Ruleset)` (`ruleset.nations[chosenCiv]!!`).
    // Available once `unciv::models::ruleset::Ruleset` is complete.
    template <typename RulesetT>
    void setNationTransient(const RulesetT& ruleset) {
        auto it = ruleset.nations.find(chosenCiv);
        if (it == ruleset.nations.end() || !it->second) {
            throw std::out_of_range("Nation not found in ruleset: " + chosenCiv);
        }
        chosenNation = it->second;
    }

    Player clone() const;

    bool operator==(const Player& other) const;
    bool operator!=(const Player& other) const { return !(*this == other); }

    nlohmann::json toJson() const;
    static Player fromJson(const nlohmann::json& j);
};

void to_json(nlohmann::json& j, const Player& player);
void from_json(const nlohmann::json& j, Player& player);

} // namespace unciv::models::metadata
