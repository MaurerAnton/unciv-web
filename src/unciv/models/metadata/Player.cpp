#include "unciv/models/metadata/Player.hpp"

#include <utility>

#include "gdx/KotlinCompat.hpp"

namespace unciv::models::metadata {

const std::string& playerTypeName(PlayerType type) {
    static const std::string kAI = "AI";
    static const std::string kHuman = "Human";
    switch (type) {
        case PlayerType::AI:
            return kAI;
        case PlayerType::Human:
            return kHuman;
    }
    return kAI;
}

std::optional<PlayerType> playerTypeFromName(std::string_view name) {
    if (name == "AI" || gdx::str::equalsIgnoreCase(name, "AI")) {
        return PlayerType::AI;
    }
    if (name == "Human" || gdx::str::equalsIgnoreCase(name, "Human")) {
        return PlayerType::Human;
    }
    return std::nullopt;
}

void to_json(nlohmann::json& j, PlayerType type) {
    j = playerTypeName(type);
}

void from_json(const nlohmann::json& j, PlayerType& type) {
    if (j.is_string()) {
        if (auto parsed = playerTypeFromName(j.get<std::string>())) {
            type = *parsed;
            return;
        }
    }
    type = PlayerType::AI;
}

Player::Player()
    : chosenCiv(kDefaultChosenCiv),
      playerType(PlayerType::AI),
      playerId() {}

Player::Player(std::string chosenCivValue, PlayerType playerTypeValue, std::string playerIdValue)
    : chosenCiv(std::move(chosenCivValue)),
      playerType(playerTypeValue),
      playerId(std::move(playerIdValue)) {}

Player::Player(std::shared_ptr<ruleset::nation::Nation> nation,
               std::string nationName,
               PlayerType playerTypeValue,
               std::string playerIdValue)
    : chosenCiv(std::move(nationName)),
      playerType(playerTypeValue),
      playerId(std::move(playerIdValue)),
      chosenNation(std::move(nation)) {}

Player::Player(const Player& other) = default;
Player& Player::operator=(const Player& other) = default;
Player::Player(Player&& other) noexcept = default;
Player& Player::operator=(Player&& other) noexcept = default;
Player::~Player() = default;

void Player::setNationTransient(std::shared_ptr<ruleset::nation::Nation> nation) {
    if (!nation) {
        throw std::out_of_range("Nation not found in ruleset: " + chosenCiv);
    }
    chosenNation = std::move(nation);
}

void Player::setNationTransient(
    const std::function<std::shared_ptr<ruleset::nation::Nation>(const std::string&)>& resolver) {
    if (!resolver) {
        throw std::invalid_argument("Nation resolver callback must not be null");
    }
    auto resolved = resolver(chosenCiv);
    if (!resolved) {
        throw std::out_of_range("Nation not found in ruleset: " + chosenCiv);
    }
    chosenNation = std::move(resolved);
}

Player Player::clone() const {
    Player copy(chosenCiv, playerType, playerId);
    copy.chosenNation = chosenNation;
    return copy;
}

bool Player::operator==(const Player& other) const {
    return chosenCiv == other.chosenCiv &&
           playerType == other.playerType &&
           playerId == other.playerId;
}

nlohmann::json Player::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    j["chosenCiv"] = chosenCiv;
    j["playerType"] = playerTypeName(playerType);
    j["playerId"] = playerId;
    return j;
}

Player Player::fromJson(const nlohmann::json& j) {
    Player player;
    if (!j.is_object()) {
        return player;
    }
    if (j.contains("chosenCiv") && j.at("chosenCiv").is_string()) {
        player.chosenCiv = j.at("chosenCiv").get<std::string>();
    }
    if (j.contains("playerType") && j.at("playerType").is_string()) {
        if (auto parsed = playerTypeFromName(j.at("playerType").get<std::string>())) {
            player.playerType = *parsed;
        }
    }
    if (j.contains("playerId") && j.at("playerId").is_string()) {
        player.playerId = j.at("playerId").get<std::string>();
    }
    return player;
}

void to_json(nlohmann::json& j, const Player& player) {
    j = player.toJson();
}

void from_json(const nlohmann::json& j, Player& player) {
    player = Player::fromJson(j);
}

} // namespace unciv::models::metadata
