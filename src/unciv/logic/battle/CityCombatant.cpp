#include "unciv/logic/battle/CityCombatant.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/managers/EspionageManager.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ModConstants.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/ruleset/unit/UnitType.hpp"

#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
#include <mutex>
#include <ostream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace unciv::logic::battle {

namespace {

using city::City;
using map::mapunit::MapUnit;
using map::tile::Tile;
using models::ModConstants;
using models::ruleset::Ruleset;
using models::ruleset::tile::Terrain;
using models::ruleset::unique::Conditionals;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueType;
using models::ruleset::unit::UnitType;

// Canonical string constants mirroring com.unciv.Constants and com.unciv.logic.MultiFilter.
constexpr std::string_view kConstCity = "City";
constexpr std::string_view kConstUppercaseAll = "All";
constexpr std::string_view kConstLowercaseAll = "all";
constexpr std::string_view kAndSeparator = "} {";
constexpr std::string_view kNotPrefix = "non-[";

void ensureBattleHooksRegisteredOnce() {
    static std::once_flag onceFlag;
    std::call_once(onceFlag, []() { ICombatant::registerRuntimeHooks(); });
}

bool isMultiFilterAnd(std::string_view input) noexcept {
    return input.size() >= 5 &&
           input.front() == '{' &&
           input.back() == '}' &&
           input.find(kAndSeparator) != std::string_view::npos;
}

bool isMultiFilterNot(std::string_view input) noexcept {
    return input.size() >= kNotPrefix.size() + 1 &&
           input.back() == ']' &&
           gdx::str::startsWith(input, kNotPrefix);
}

template <typename Predicate>
bool evalMultiFilter(std::string_view input, const Predicate& filterFunction) {
    if (isMultiFilterAnd(input)) {
        const std::string_view inner = input.substr(1, input.size() - 2);
        std::size_t pos = 0;
        while (true) {
            const std::size_t next = inner.find(kAndSeparator, pos);
            if (next == std::string_view::npos) {
                return evalMultiFilter(inner.substr(pos), filterFunction);
            }
            if (!evalMultiFilter(inner.substr(pos, next - pos), filterFunction)) {
                return false;
            }
            pos = next + kAndSeparator.size();
        }
    }
    if (isMultiFilterNot(input)) {
        const std::string_view inner =
            input.substr(kNotPrefix.size(), input.size() - kNotPrefix.size() - 1);
        return !evalMultiFilter(inner, filterFunction);
    }
    return filterFunction(input);
}

int parseIntStrict(std::string_view text) {
    return std::stoi(std::string(text));
}

float parseFloatStrict(std::string_view text) {
    return std::stof(std::string(text));
}

/** Mirrors `Float.toPercent() = 1 + this / 100`. */
constexpr float toPercent(float value) noexcept {
    return 1.0f + value / 100.0f;
}

/** Mirrors Kotlin `Double.roundToInt()` (JVM `Math.round` / floor(x + 0.5)). */
int kotlinRoundToInt(double value) {
    if (std::isnan(value)) {
        throw std::invalid_argument("Cannot round NaN value.");
    }
    if (value >= static_cast<double>(std::numeric_limits<int>::max())) {
        return std::numeric_limits<int>::max();
    }
    if (value <= static_cast<double>(std::numeric_limits<int>::min())) {
        return std::numeric_limits<int>::min();
    }
    return static_cast<int>(std::floor(value + 0.5));
}

GameInfo* resolveCivGameInfo(const BattleRuntimeHooks& hooks,
                             const civilization::Civilization& civ) {
    if (hooks.getCivGameInfo) {
        return hooks.getCivGameInfo(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivGameInfo) {
        return cityHooks.getCivGameInfo(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivGameInfo) {
        return unitHooks.getCivGameInfo(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivGameInfo) {
        return tileHooks.getCivGameInfo(civ);
    }
    if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getCivGameInfo) {
        return ctxHooks.getCivGameInfo(&civ);
    }
    return nullptr;
}

const Ruleset* resolveRuleset(const BattleRuntimeHooks& hooks,
                              const civilization::Civilization& civ,
                              const City& cityRef) {
    if (const GameInfo* gi = resolveCivGameInfo(hooks, civ)) {
        if (hooks.getGameInfoRuleset) {
            if (const Ruleset* rs = hooks.getGameInfoRuleset(*gi)) {
                return rs;
            }
        }
        if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getGameInfoRuleset) {
            if (const Ruleset* rs = cityHooks.getGameInfoRuleset(*gi)) {
                return rs;
            }
        }
        if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getGameInfoRuleset) {
            if (const Ruleset* rs = unitHooks.getGameInfoRuleset(*gi)) {
                return rs;
            }
        }
        if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getGameInfoRuleset) {
            if (const Ruleset* rs = tileHooks.getGameInfoRuleset(*gi)) {
                return rs;
            }
        }
        if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.getGameInfoRuleset) {
            if (const Ruleset* rs = condHooks.getGameInfoRuleset(*gi)) {
                return rs;
            }
        }
    }
    return cityRef.getRulesetOrNull();
}

std::size_t resolveCivTechsResearchedCount(const BattleRuntimeHooks& hooks,
                                           const civilization::Civilization& civ) {
    if (hooks.getCivTechsResearchedCount) {
        return hooks.getCivTechsResearchedCount(civ);
    }
    if (const auto espHooks = civilization::managers::EspionageManager::getRuntimeHooks();
        espHooks.getCivTechsResearched) {
        return espHooks.getCivTechsResearched(civ).size();
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks();
        condHooks.getCivResearchedTechnologies) {
        return condHooks.getCivResearchedTechnologies(civ).size();
    }
    return 0U;
}

void resolveForEachCivMatchingUnique(
    const BattleRuntimeHooks& hooks,
    const civilization::Civilization& civ,
    UniqueType uniqueType,
    const GameContext& gameContext,
    const std::function<void(const Unique&)>& op) {
    if (hooks.forEachCivMatchingUnique) {
        hooks.forEachCivMatchingUnique(civ, uniqueType, gameContext, op);
        return;
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.forEachCivMatchingUnique) {
        cityHooks.forEachCivMatchingUnique(civ, uniqueType, gameContext, op);
        return;
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.forEachCivMatchingUnique) {
        unitHooks.forEachCivMatchingUnique(civ, uniqueType, gameContext, op);
        return;
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.forEachCivMatchingUnique) {
        tileHooks.forEachCivMatchingUnique(civ, uniqueType, gameContext, op);
        return;
    }
}

} // namespace

CityCombatant::CityCombatant(City& cityRef)
    : city(&cityRef), cityGuard_(cityRef.weak_from_this().lock()) {
    ensureBattleHooksRegisteredOnce();
}

CityCombatant::CityCombatant(City* cityPtr)
    : city(cityPtr),
      cityGuard_(cityPtr != nullptr ? cityPtr->weak_from_this().lock() : nullptr) {
    ensureBattleHooksRegisteredOnce();
}

CityCombatant::CityCombatant(const std::shared_ptr<City>& cityPtr)
    : city(cityPtr.get()), cityGuard_(cityPtr) {
    ensureBattleHooksRegisteredOnce();
}

CityCombatant::CityCombatant(const CityCombatant&) = default;
CityCombatant& CityCombatant::operator=(const CityCombatant&) = default;
CityCombatant::CityCombatant(CityCombatant&&) noexcept = default;
CityCombatant& CityCombatant::operator=(CityCombatant&&) noexcept = default;
CityCombatant::~CityCombatant() = default;

City& CityCombatant::getCity() const {
    if (city == nullptr) {
        throw std::logic_error("CityCombatant::city is null");
    }
    return *city;
}

int CityCombatant::getMaxHealth() const {
    return getCity().getMaxHealth();
}

int CityCombatant::getHealth() const {
    return getCity().health;
}

civilization::Civilization& CityCombatant::getCivInfo() const {
    City& c = getCity();
    if (c.civ == nullptr) {
        throw std::logic_error("CityCombatant::city->civ is null");
    }
    return *c.civ;
}

Tile& CityCombatant::getTile() const {
    return getCity().getCenterTile();
}

std::string CityCombatant::getName() const {
    return getCity().name;
}

bool CityCombatant::isDefeated() const {
    return getCity().health == 1;
}

bool CityCombatant::isVisibleTo(const civilization::Civilization& to) const {
    (void)to;
    return true;
}

bool CityCombatant::canAttack() const {
    return getCity().canBombard();
}

bool CityCombatant::matchesFilter(std::string_view filter, bool multiFilter) const {
    const City& c = getCity();
    const auto matchesSingle = [&c](std::string_view single) -> bool {
        return single == kConstCity ||
               single == kConstUppercaseAll ||
               single == kConstLowercaseAll ||
               c.matchesFilter(single, false);
    };
    if (multiFilter) {
        return evalMultiFilter(filter, matchesSingle);
    }
    return matchesSingle(filter);
}

models::UncivSound CityCombatant::getAttackSound() const {
    return models::UncivSound::Bombard;
}

void CityCombatant::takeDamage(int damage) {
    City& c = getCity();
    c.health -= damage;
    if (c.health < 1) {
        c.health = 1; // min health is 1
    }
}

const UnitType& CityCombatant::getUnitType() const {
    return UnitType::city();
}

int CityCombatant::getAttackingStrength(const ICombatant* defender) const {
    return kotlinRoundToInt(
        static_cast<double>(getCityStrength(defender, CombatAction::Attack)) * 0.75);
}

int CityCombatant::getDefendingStrength(const ICombatant* attacker) const {
    if (isDefeated()) {
        return 1;
    }
    return getCityStrength(attacker);
}

bool CityCombatant::isRanged() const {
    return true;
}

bool CityCombatant::isAirUnit() const {
    return false;
}

bool CityCombatant::isWaterUnit() const {
    return false;
}

bool CityCombatant::isLandUnit() const {
    return false;
}

bool CityCombatant::isCity() const {
    return true;
}

bool CityCombatant::isCivilian() const {
    return false;
}

int CityCombatant::getCityStrength(const ICombatant* theirCombatant,
                                   CombatAction combatAction) const {
    // Civ fanatics forum, from a modder who went through the original code
    City& c = getCity();
    civilization::Civilization& civInfo = getCivInfo();
    const BattleRuntimeHooks hooks = getBattleRuntimeHooks();
    const Ruleset* ruleset = resolveRuleset(hooks, civInfo, c);
    const ModConstants& modConstants =
        ruleset != nullptr ? ruleset->modOptions.constants : ModConstants::defaults;

    double strength = modConstants.cityStrengthBase;
    // Each 5 pop gives 2 defence
    strength += static_cast<double>(c.population.population) * modConstants.cityStrengthPerPop;

    const Tile& cityTile = c.getCenterTile();
    for (const Terrain* terrain : cityTile.allTerrains) {
        if (terrain == nullptr) {
            continue;
        }
        terrain->forEachMatchingUnique(
            UniqueType::GrantsCityStrength,
            GameContext::emptyState(),
            [&strength](const Unique& unique) {
                if (!unique.params.empty()) {
                    strength += static_cast<double>(parseIntStrict(unique.params[0]));
                }
            });
    }

    // As tech progresses so does city strength
    const std::size_t techCount = ruleset != nullptr ? ruleset->technologies.size() : 0U;
    // For mods with no tech, default techsPercentKnown to 0.5f
    const float techsPercentKnown =
        techCount > 0U
            ? static_cast<float>(resolveCivTechsResearchedCount(hooks, civInfo)) /
                  static_cast<float>(techCount)
            : 0.5f;
    strength += std::pow(static_cast<double>(techsPercentKnown) *
                             modConstants.cityStrengthFromTechsMultiplier,
                         modConstants.cityStrengthFromTechsExponent) *
                modConstants.cityStrengthFromTechsFullMultiplier;

    // The way all of this adds up...
    // All ancient techs - 0.5 extra, Classical - 2.7, Medieval - 8, Renaissance - 17.5,
    // Industrial - 32.4, Modern - 51, Atomic - 72.5, All - 118.3

    // Garrisoned unit gives up to 20% of strength to city, health-dependant
    if (cityTile.militaryUnit != nullptr) {
        const float garrisonStrength =
            static_cast<float>(cityTile.militaryUnit->getBaseUnit().strength) *
            (static_cast<float>(cityTile.militaryUnit->health) / 100.0f);
        strength += static_cast<double>(garrisonStrength) * modConstants.cityStrengthFromGarrison;
    }

    float buildingsStrength = c.getStrength();
    const GameContext gameContext(GameContext::Params{
        .civInfo = &civInfo,
        .city = &c,
        .ourCombatant = const_cast<CityCombatant*>(this),
        .theirCombatant = const_cast<ICombatant*>(theirCombatant),
        .combatAction = combatAction
    });

    resolveForEachCivMatchingUnique(
        hooks,
        civInfo,
        UniqueType::BetterDefensiveBuildings,
        gameContext,
        [&buildingsStrength](const Unique& unique) {
            if (!unique.params.empty()) {
                buildingsStrength *= toPercent(parseFloatStrict(unique.params[0]));
            }
        });
    strength += static_cast<double>(buildingsStrength);

    int extraStrength = 0;
    c.forEachMatchingUnique(
        UniqueType::StrengthAmount,
        gameContext,
        [&extraStrength](const Unique& unique) {
            if (!unique.params.empty()) {
                extraStrength += parseIntStrict(unique.params[0]);
            }
        });
    strength += static_cast<double>(extraStrength);

    return kotlinRoundToInt(strength);
}

std::vector<const Unique*> CityCombatant::getTriggeredUniques(
    UniqueType trigger,
    const GameContext& gameContext,
    const std::function<bool(const Unique&)>& triggerFilter) const {
    return getCity().getTriggeredUniques(trigger, gameContext, triggerFilter);
}

std::string CityCombatant::toString() const {
    return getCity().name; // for debug
}

std::ostream& operator<<(std::ostream& os, const CityCombatant& combatant) {
    return os << combatant.toString();
}

} // namespace unciv::logic::battle
