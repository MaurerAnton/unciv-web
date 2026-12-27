#include "unciv/logic/civilization/managers/RuinsManager.hpp"

#include "gdx/KotlinCompat.hpp"
#include "gdx/Math.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::logic::civilization::managers {

namespace {

using map::mapunit::MapUnit;
using map::tile::Tile;
using models::ruleset::RuinReward;
using models::ruleset::Ruleset;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueTriggerActivation;
using models::ruleset::unique::UniqueType;
using models::ruleset::unit::BaseUnit;

std::mutex& ruinsHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

RuinsManager::RuntimeHooks& ruinsHooksSlot() {
    static RuinsManager::RuntimeHooks hooks;
    return hooks;
}

RuinsManager::RuntimeHooks currentHooks() {
    std::lock_guard<std::mutex> lock(ruinsHooksMutex());
    return ruinsHooksSlot();
}

/**
 * Exact LibGDX `Vector2.hashCode()` using IEEE-754 `floatToIntBits` (canonical NaN).
 * Used to seed the tile-based PRNG identically to `tile.position.toVector2().hashCode()`.
 */
std::int32_t gdxVector2HashCode(const gdx::Vector2& vec) noexcept {
    constexpr std::uint32_t prime = 31U;
    std::uint32_t result = 1U;
    const std::uint32_t xBits =
        std::isnan(vec.x) ? 0x7fc00000U : std::bit_cast<std::uint32_t>(vec.x);
    const std::uint32_t yBits =
        std::isnan(vec.y) ? 0x7fc00000U : std::bit_cast<std::uint32_t>(vec.y);
    result = prime * result + xBits;
    result = prime * result + yBits;
    return static_cast<std::int32_t>(result);
}

std::string parseJsonString(const nlohmann::json& j) {
    const nlohmann::json& val = json::detail::unwrapGdxValue(j);
    if (val.is_string()) {
        return val.get<std::string>();
    }
    return {};
}

GameInfo* resolveCivGameInfo(const RuinsManager::RuntimeHooks& hooks,
                             const Civilization& civ) {
    if (hooks.getCivGameInfo) {
        return hooks.getCivGameInfo(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivGameInfo) {
        return tileHooks.getCivGameInfo(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivGameInfo) {
        return unitHooks.getCivGameInfo(civ);
    }
    if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getCivGameInfo) {
        return ctxHooks.getCivGameInfo(&civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivGameInfo) {
        return triggerHooks.getCivGameInfo(&civ);
    }
    return nullptr;
}

const Ruleset* resolveCivRuleset(const RuinsManager::RuntimeHooks& hooks,
                                 const Civilization& civ) {
    if (hooks.getCivRuleset) {
        return hooks.getCivRuleset(civ);
    }
    if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks(); baseUnitHooks.getCivRuleset) {
        return baseUnitHooks.getCivRuleset(civ);
    }
    if (const GameInfo* gameInfo = resolveCivGameInfo(hooks, civ)) {
        if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getGameInfoRuleset) {
            return tileHooks.getGameInfoRuleset(*gameInfo);
        }
        if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getGameInfoRuleset) {
            return unitHooks.getGameInfoRuleset(*gameInfo);
        }
        if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
            triggerHooks.getGameInfoRuleset) {
            return triggerHooks.getGameInfoRuleset(gameInfo);
        }
    }
    return nullptr;
}

bool isDefaultLastChosenRewards(const std::vector<std::string>& rewards) noexcept {
    return rewards.size() == 2 && rewards[0].empty() && rewards[1].empty();
}

} // namespace

RuinsManager::RuinsManager() : lastChosenRewards_{"", ""} {}

RuinsManager::RuinsManager(std::vector<std::string> lastChosenRewards)
    : lastChosenRewards_(std::move(lastChosenRewards)) {}

Civilization& RuinsManager::getCivInfo() {
    if (civInfo == nullptr) {
        throw std::logic_error("RuinsManager.civInfo has not been initialized");
    }
    return *civInfo;
}

const Civilization& RuinsManager::getCivInfo() const {
    if (civInfo == nullptr) {
        throw std::logic_error("RuinsManager.civInfo has not been initialized");
    }
    return *civInfo;
}

RuinsManager RuinsManager::clone() const {
    return RuinsManager(lastChosenRewards_);
}

void RuinsManager::setTransients(Civilization& civ) {
    civInfo = &civ;
    validRewards.clear();
    const RuntimeHooks hooks = currentHooks();
    if (const Ruleset* ruleset = resolveCivRuleset(hooks, civ)) {
        validRewards.reserve(ruleset->ruinRewards.size());
        for (const auto& [name, reward] : ruleset->ruinRewards) {
            (void)name;
            validRewards.push_back(&reward);
        }
    }
}

void RuinsManager::setTransients(Civilization* civ) {
    if (civ == nullptr) {
        civInfo = nullptr;
        validRewards.clear();
        return;
    }
    setTransients(*civ);
}

void RuinsManager::setTransients(Civilization& civ, const Ruleset& ruleset) {
    civInfo = &civ;
    validRewards.clear();
    validRewards.reserve(ruleset.ruinRewards.size());
    for (const auto& [name, reward] : ruleset.ruinRewards) {
        (void)name;
        validRewards.push_back(&reward);
    }
}

void RuinsManager::rememberReward(const std::string& reward) {
    if (lastChosenRewards_.size() < 2) {
        lastChosenRewards_.resize(2);
    }
    lastChosenRewards_[0] = lastChosenRewards_[1];
    lastChosenRewards_[1] = reward;
}

std::vector<const RuinReward*> RuinsManager::getShuffledPossibleRewards(
    const MapUnit& triggeringUnit) const {
    std::vector<const RuinReward*> candidates;
    for (const RuinReward* reward : validRewards) {
        if (reward == nullptr || !isPossibleReward(*reward, triggeringUnit)) {
            continue;
        }
        // Feed (reward.weight) copies of this reward to implement weighted random selection
        // with fallback when an earlier choice's trigger activations report no effect.
        for (int i = 0; i < reward->weight; ++i) {
            candidates.push_back(reward);
        }
    }

    // Shuffle using a tile-based random seed to thwart save-scumming.
    const std::int32_t seed = gdxVector2HashCode(triggeringUnit.getTile().position.toVector2());
    gdx::Random rng(static_cast<std::int64_t>(seed));
    rng.shuffle(candidates);
    return candidates;
}

bool RuinsManager::isPossibleReward(const RuinReward& ruinReward, const MapUnit& unit) const {
    if (std::find(lastChosenRewards_.begin(), lastChosenRewards_.end(), ruinReward.name) !=
        lastChosenRewards_.end()) {
        return false;
    }

    const Civilization& civ = getCivInfo();
    const RuntimeHooks hooks = currentHooks();
    if (const GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);
        gameInfo != nullptr && ruinReward.isUnavailableBySettings(*gameInfo)) {
        return false;
    }

    GameContext::Params ctxParams;
    ctxParams.civInfo = const_cast<Civilization*>(&civ);
    ctxParams.unit = const_cast<MapUnit*>(&unit);
    ctxParams.tile = const_cast<Tile*>(&unit.getTile());
    const GameContext gameContext(ctxParams);

    if (ruinReward.hasUnique(UniqueType::Unavailable, gameContext)) {
        return false;
    }
    for (const Unique* unique : ruinReward.getMatchingUniques(
             UniqueType::OnlyAvailable, GameContext::ignoreConditionalsContext())) {
        if (unique != nullptr && !unique->conditionalsApply(gameContext)) {
            return false;
        }
    }
    return true;
}

void RuinsManager::selectNextRuinsReward(MapUnit& triggeringUnit) {
    for (const RuinReward* possibleReward : getShuffledPossibleRewards(triggeringUnit)) {
        if (possibleReward == nullptr) {
            continue;
        }
        bool atLeastOneUniqueHadEffect = false;
        for (const Unique& unique : possibleReward->uniqueObjects()) {
            if (!unique.conditionalsApply(triggeringUnit.cache.state)) {
                continue;
            }
            bool uniqueTriggered = false;
            const int multiplier = unique.getUniqueMultiplier(triggeringUnit.cache.state);
            for (int i = 0; i < multiplier; ++i) {
                const bool triggered = UniqueTriggerActivation::triggerUnique(
                    unique,
                    triggeringUnit,
                    possibleReward->notification,
                    std::string("from the ruins"));
                uniqueTriggered = triggered || uniqueTriggered;
            }
            atLeastOneUniqueHadEffect = atLeastOneUniqueHadEffect || uniqueTriggered;
        }
        if (atLeastOneUniqueHadEffect) {
            rememberReward(possibleReward->name);
            break;
        }
    }
}

nlohmann::json RuinsManager::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    if (!isDefaultLastChosenRewards(lastChosenRewards_)) {
        nlohmann::json arr = nlohmann::json::array();
        for (const std::string& reward : lastChosenRewards_) {
            arr.push_back(reward);
        }
        j["lastChosenRewards"] = std::move(arr);
    }
    return j;
}

void RuinsManager::loadFromJson(const nlohmann::json& j) {
    lastChosenRewards_ = {"", ""};
    if (!j.is_object()) {
        return;
    }
    if (const auto it = j.find("lastChosenRewards"); it != j.end() && !it->is_null()) {
        const nlohmann::json& rawList = json::detail::unwrapGdxValue(*it);
        const nlohmann::json* itemsArray = nullptr;
        if (rawList.is_array()) {
            itemsArray = &rawList;
        } else if (rawList.is_object() && rawList.contains("items") &&
                   rawList.at("items").is_array()) {
            itemsArray = &rawList.at("items");
        }
        if (itemsArray != nullptr) {
            lastChosenRewards_.clear();
            lastChosenRewards_.reserve(itemsArray->size());
            for (const nlohmann::json& elem : *itemsArray) {
                lastChosenRewards_.push_back(parseJsonString(elem));
            }
        }
    }
}

RuinsManager RuinsManager::fromJson(const nlohmann::json& j) {
    RuinsManager result;
    result.loadFromJson(j);
    return result;
}

void RuinsManager::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(ruinsHooksMutex());
    ruinsHooksSlot() = std::move(hooks);
}

RuinsManager::RuntimeHooks RuinsManager::getRuntimeHooks() {
    return currentHooks();
}

void RuinsManager::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(ruinsHooksMutex());
    ruinsHooksSlot() = RuntimeHooks{};
}

void to_json(nlohmann::json& j, const RuinsManager& manager) {
    j = manager.toJson();
}

void from_json(const nlohmann::json& j, RuinsManager& manager) {
    manager.loadFromJson(j);
}

} // namespace unciv::logic::civilization::managers
