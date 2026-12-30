#include "unciv/logic/battle/MapUnitCombatant.hpp"

#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/managers/PolicyManager.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/logic/trade/TradeEvaluation.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tech/Era.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"

#include <functional>
#include <mutex>
#include <optional>
#include <ostream>
#include <stdexcept>
#include <string>

namespace unciv::logic::battle {

namespace {

using map::mapunit::MapUnit;
using map::tile::Tile;
using models::ruleset::Ruleset;
using models::ruleset::tech::Era;
using models::ruleset::unique::Conditionals;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueTriggerActivation;
using models::ruleset::unique::UniqueType;
using models::ruleset::unit::BaseUnit;
using models::ruleset::unit::UnitType;

void ensureBattleHooksRegisteredOnce() {
    static std::once_flag onceFlag;
    std::call_once(onceFlag, []() { ICombatant::registerRuntimeHooks(); });
}

int parseIntStrict(std::string_view text) {
    return std::stoi(std::string(text));
}

GameInfo* resolveCivGameInfo(const BattleRuntimeHooks& hooks,
                             const civilization::Civilization& civ) {
    if (hooks.getCivGameInfo) {
        return hooks.getCivGameInfo(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivGameInfo) {
        return unitHooks.getCivGameInfo(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivGameInfo) {
        return tileHooks.getCivGameInfo(civ);
    }
    if (const auto cityHooks = city::City::getRuntimeHooks(); cityHooks.getCivGameInfo) {
        return cityHooks.getCivGameInfo(civ);
    }
    if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getCivGameInfo) {
        return ctxHooks.getCivGameInfo(&civ);
    }
    return nullptr;
}

const Ruleset* resolveRuleset(const BattleRuntimeHooks& hooks,
                              const civilization::Civilization& civ,
                              const MapUnit& unit) {
    if (const GameInfo* gi = resolveCivGameInfo(hooks, civ)) {
        if (hooks.getGameInfoRuleset) {
            if (const Ruleset* rs = hooks.getGameInfoRuleset(*gi)) {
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
        if (const auto cityHooks = city::City::getRuntimeHooks(); cityHooks.getGameInfoRuleset) {
            if (const Ruleset* rs = cityHooks.getGameInfoRuleset(*gi)) {
                return rs;
            }
        }
        if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.getGameInfoRuleset) {
            if (const Ruleset* rs = condHooks.getGameInfoRuleset(*gi)) {
                return rs;
            }
        }
    }
    if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks(); baseUnitHooks.getCivRuleset) {
        if (const Ruleset* rs = baseUnitHooks.getCivRuleset(civ)) {
            return rs;
        }
    }
    return unit.getRulesetOrNull();
}

std::string resolveCivId(const BattleRuntimeHooks& hooks,
                         const civilization::Civilization& civ,
                         const MapUnit& unit) {
    if (hooks.getCivId) {
        return hooks.getCivId(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivId) {
        return unitHooks.getCivId(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivId) {
        return tileHooks.getCivId(civ);
    }
    if (const auto cityHooks = city::City::getRuntimeHooks(); cityHooks.getCivId) {
        return cityHooks.getCivId(civ);
    }
    if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getCivId) {
        if (auto id = ctxHooks.getCivId(&civ); id.has_value()) {
            return *id;
        }
    }
    return unit.owner;
}

int resolveCivEmbarkDefense(const MapUnit& unit) {
    const civilization::Civilization& civ = unit.getCiv();
    const BattleRuntimeHooks hooks = getBattleRuntimeHooks();
    if (hooks.getCivEra) {
        if (const Era* era = hooks.getCivEra(civ)) {
            return era->embarkDefense;
        }
    }

    if (const Ruleset* ruleset = resolveRuleset(hooks, civ, unit)) {
        if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
            triggerHooks.getCivEraName) {
            const std::string eraName = triggerHooks.getCivEraName(&civ);
            if (!eraName.empty()) {
                if (const Era* era = ruleset->eras.getPtr(eraName)) {
                    return era->embarkDefense;
                }
            }
        }

        std::optional<int> eraNumber;
        if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.getCivEraNumber) {
            eraNumber = condHooks.getCivEraNumber(civ);
        } else if (const auto policyHooks =
                       civilization::managers::PolicyManager::getRuntimeHooks();
                   policyHooks.getCivEraNumber) {
            eraNumber = policyHooks.getCivEraNumber(civ);
        } else if (const auto tradeHooks = trade::TradeEvaluation::getRuntimeHooks();
                   tradeHooks.getCivEraNumber) {
            eraNumber = tradeHooks.getCivEraNumber(civ);
        }

        if (eraNumber.has_value()) {
            for (const auto& [eraKey, eraObj] : ruleset->eras) {
                (void)eraKey;
                if (eraObj.eraNumber == *eraNumber) {
                    return eraObj.embarkDefense;
                }
            }
        }
    }

    return Era{}.embarkDefense;
}

} // namespace

MapUnitCombatant::MapUnitCombatant(MapUnit& unitRef)
    : unit(&unitRef), unitGuard_(unitRef.weak_from_this().lock()) {
    ensureBattleHooksRegisteredOnce();
}

MapUnitCombatant::MapUnitCombatant(MapUnit* unitPtr)
    : unit(unitPtr), unitGuard_(unitPtr != nullptr ? unitPtr->weak_from_this().lock() : nullptr) {
    ensureBattleHooksRegisteredOnce();
}

MapUnitCombatant::MapUnitCombatant(const std::shared_ptr<MapUnit>& unitPtr)
    : unit(unitPtr.get()), unitGuard_(unitPtr) {
    ensureBattleHooksRegisteredOnce();
}

MapUnitCombatant::MapUnitCombatant(const MapUnitCombatant&) = default;
MapUnitCombatant& MapUnitCombatant::operator=(const MapUnitCombatant&) = default;
MapUnitCombatant::MapUnitCombatant(MapUnitCombatant&&) noexcept = default;
MapUnitCombatant& MapUnitCombatant::operator=(MapUnitCombatant&&) noexcept = default;
MapUnitCombatant::~MapUnitCombatant() = default;

MapUnit& MapUnitCombatant::getUnit() const {
    if (unit == nullptr) {
        throw std::logic_error("MapUnitCombatant::unit is null");
    }
    return *unit;
}

int MapUnitCombatant::getHealth() const {
    return getUnit().health;
}

int MapUnitCombatant::getMaxHealth() const {
    return 100;
}

civilization::Civilization& MapUnitCombatant::getCivInfo() const {
    return getUnit().getCiv();
}

Tile& MapUnitCombatant::getTile() const {
    return getUnit().getTile();
}

std::string MapUnitCombatant::getName() const {
    return getUnit().name;
}

bool MapUnitCombatant::isDefeated() const {
    return getUnit().health <= 0;
}

bool MapUnitCombatant::canAttack() const {
    return getUnit().canAttack();
}

bool MapUnitCombatant::matchesFilter(std::string_view filter, bool multiFilter) const {
    return getUnit().matchesFilter(filter, multiFilter);
}

models::UncivSound MapUnitCombatant::getAttackSound() const {
    const auto& soundName = getUnit().getBaseUnit().attackSound;
    if (!soundName.has_value()) {
        return models::UncivSound::Click;
    }
    return models::UncivSound(*soundName);
}

bool MapUnitCombatant::isVisibleTo(const civilization::Civilization& to) const {
    return getUnit().isVisibleTo(to);
}

std::string MapUnitCombatant::getNotificationDisplay(std::string_view leadingText) const {
    const MapUnit& u = getUnit();
    const bool isUnitUnnamed = !u.instanceName.has_value() || u.instanceName->empty();
    if (isUnitUnnamed) {
        return std::string(leadingText) + "[" + u.name + "]";
    }
    return "[" + *u.instanceName + "]";
}

void MapUnitCombatant::takeDamage(int damage) {
    getUnit().takeDamage(damage);
}

int MapUnitCombatant::getAttackingStrength(const ICombatant* defender) const {
    const MapUnit& u = getUnit();
    const GameContext state(
        const_cast<MapUnitCombatant*>(this),
        const_cast<ICombatant*>(defender),
        &getTile(),
        CombatAction::Attack);
    int extraStrength = 0;
    u.forEachMatchingUnique(
        UniqueType::StrengthAmount,
        state,
        true,
        [&extraStrength](const Unique& unique) {
            if (!unique.params.empty()) {
                extraStrength += parseIntStrict(unique.params[0]);
            }
        });
    if (isRanged()) {
        return u.getBaseUnit().rangedStrength + extraStrength;
    }
    return u.getBaseUnit().strength + extraStrength;
}

int MapUnitCombatant::getDefendingStrength(const ICombatant* attacker) const {
    const MapUnit& u = getUnit();
    const bool attackedByRanged = attacker != nullptr && attacker->isRanged();
    const GameContext state(
        const_cast<MapUnitCombatant*>(this),
        const_cast<ICombatant*>(attacker),
        &getTile(),
        CombatAction::Defend);
    int extraStrength = 0;
    u.forEachMatchingUnique(
        UniqueType::StrengthAmount,
        state,
        true,
        [&extraStrength](const Unique& unique) {
            if (!unique.params.empty()) {
                extraStrength += parseIntStrict(unique.params[0]);
            }
        });
    if (u.isEmbarked() && !isCivilian()) {
        return resolveCivEmbarkDefense(u);
    }
    if (isRanged() && attackedByRanged) {
        return u.getBaseUnit().rangedStrength + extraStrength;
    }
    return u.getBaseUnit().strength + extraStrength;
}

const UnitType& MapUnitCombatant::getUnitType() const {
    return getUnit().type();
}

bool MapUnitCombatant::isRanged() const {
    return getUnit().getBaseUnit().isRanged();
}

bool MapUnitCombatant::isAirUnit() const {
    return getUnit().getBaseUnit().isAirUnit();
}

bool MapUnitCombatant::isWaterUnit() const {
    return getUnit().getBaseUnit().isWaterUnit();
}

bool MapUnitCombatant::isLandUnit() const {
    return getUnit().getBaseUnit().isLandUnit();
}

bool MapUnitCombatant::isCity() const {
    return false;
}

bool MapUnitCombatant::isCivilian() const {
    return getUnit().isCivilian();
}

std::string MapUnitCombatant::toString() const {
    const MapUnit& u = getUnit();
    const BattleRuntimeHooks hooks = getBattleRuntimeHooks();
    const std::string civId =
        u.hasCiv() ? resolveCivId(hooks, u.getCiv(), u) : u.owner;
    return u.name + " of " + civId;
}

std::vector<const Unique*> MapUnitCombatant::getMatchingUniques(
    UniqueType uniqueType,
    const GameContext& gameContext,
    bool checkCivUniques) const {
    return getUnit().getMatchingUniques(uniqueType, gameContext, checkCivUniques);
}

std::vector<const Unique*> MapUnitCombatant::getTriggeredUniques(
    UniqueType trigger,
    const GameContext& gameContext,
    const std::function<bool(const Unique&)>& triggerFilter) const {
    return getUnit().getTriggeredUniques(trigger, gameContext, triggerFilter);
}

bool MapUnitCombatant::hasUnique(UniqueType uniqueType,
                                 const GameContext* conditionalState) const {
    if (conditionalState == nullptr) {
        return getUnit().hasUnique(uniqueType);
    }
    return getUnit().hasUnique(uniqueType, *conditionalState);
}

bool MapUnitCombatant::hasUnique(UniqueType uniqueType,
                                 const GameContext& conditionalState) const {
    return getUnit().hasUnique(uniqueType, conditionalState);
}

std::size_t MapUnitCombatant::hashCode() const noexcept {
    return std::hash<const MapUnit*>{}(unit);
}

bool MapUnitCombatant::equals(const ICombatant& other) const {
    const auto* otherUnitCombatant = dynamic_cast<const MapUnitCombatant*>(&other);
    return otherUnitCombatant != nullptr && otherUnitCombatant->unit == unit;
}

std::ostream& operator<<(std::ostream& os, const MapUnitCombatant& combatant) {
    return os << combatant.toString();
}

} // namespace unciv::logic::battle
