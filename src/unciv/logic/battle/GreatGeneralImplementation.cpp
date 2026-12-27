#include "unciv/logic/battle/GreatGeneralImplementation.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/battle/Battle.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"
#include "unciv/logic/civilization/managers/UnitManager.hpp"
#include "unciv/logic/civilization/managers/quests/QuestManager.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"

#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace unciv::logic::battle {

namespace {

using civilization::Civilization;
using civilization::diplomacy::DiplomacyManager;
using civilization::managers::UnitManager;
using civilization::managers::quests::QuestManager;
using map::mapunit::MapUnit;
using map::tile::Tile;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueTriggerActivation;
using models::ruleset::unique::UniqueType;

/** Mirrors `private data class GeneralBonusData(val general: MapUnit, val radius: Int, val filter: String, val bonus: Int)`. */
struct GeneralBonusData {
    MapUnit* general = nullptr;
    int radius = 0;
    std::string filter;
    int bonus = 0;

    GeneralBonusData(MapUnit* generalPtr, int radiusVal, std::string filterVal, int bonusVal)
        : general(generalPtr),
          radius(radiusVal),
          filter(std::move(filterVal)),
          bonus(bonusVal) {}

    GeneralBonusData(MapUnit* generalPtr, const Unique& unique)
        : general(generalPtr),
          radius(unique.params.size() > 2U
                     ? gdx::str::toIntOrNull(unique.params[2]).value_or(0)
                     : 0),
          filter(unique.params.size() > 1U ? unique.params[1] : std::string{}),
          bonus(unique.params.size() > 0U
                    ? gdx::str::toIntOrNull(unique.params[0]).value_or(0)
                    : 0) {}
};

std::vector<MapUnit*> resolveCivUnits(Civilization& civ) {
    const auto battleHooks = Battle::getRuntimeHooks();
    if (battleHooks.getCivUnits) {
        return battleHooks.getCivUnits(civ);
    }
    if (battleHooks.getCivUnitManager) {
        if (UnitManager* unitManager = battleHooks.getCivUnitManager(civ)) {
            return unitManager->getCivUnits();
        }
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks(); diploHooks.getCivUnits) {
        return diploHooks.getCivUnits(civ);
    } else if (diploHooks.getCivUnitManager) {
        if (UnitManager* unitManager = diploHooks.getCivUnitManager(civ)) {
            return unitManager->getCivUnits();
        }
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivUnits) {
        return tileHooks.getCivUnits(civ);
    }
    if (const auto questHooks = QuestManager::getRuntimeHooks(); questHooks.getCivUnits) {
        return questHooks.getCivUnits(civ);
    } else if (questHooks.getCivUnitManager) {
        if (const UnitManager* unitManager = questHooks.getCivUnitManager(civ)) {
            return unitManager->getCivUnits();
        }
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivUnits) {
        return triggerHooks.getCivUnits(&civ);
    }
    return {};
}

} // namespace

std::pair<std::string, int> GreatGeneralImplementation::getGreatGeneralBonus(
    const MapUnitCombatant& ourUnitCombatant,
    const ICombatant& enemy,
    CombatAction combatAction) {
    MapUnit& unit = ourUnitCombatant.getUnit();
    Civilization& civInfo = unit.getCiv();

    std::vector<MapUnit*> allGenerals;
    for (MapUnit* candidate : resolveCivUnits(civInfo)) {
        if (candidate != nullptr && candidate->cache.hasStrengthBonusInRadiusUnique) {
            allGenerals.push_back(candidate);
        }
    }
    if (allGenerals.empty()) {
        return {"", 0};
    }

    const GameContext context(GameContext::Params{
        .civInfo = &civInfo,
        .ourCombatant = const_cast<MapUnitCombatant*>(&ourUnitCombatant),
        .theirCombatant = const_cast<ICombatant*>(&enemy),
        .combatAction = combatAction
    });

    std::optional<GeneralBonusData> greatGeneralModifier;
    for (MapUnit* general : allGenerals) {
        for (const Unique* unique :
             general->getMatchingUniques(UniqueType::StrengthBonusInRadius, context)) {
            if (unique == nullptr) {
                continue;
            }
            GeneralBonusData data(general, *unique);
            // Support the border case when a mod unit has several
            // GreatGeneralAura uniques (e.g. +50% at radius 1, +25% at radius 2, +5% at radius 3).
            // The "Military" test is also supported deep down in unit.matchesFilter, a small
            // optimization for the most common case, as this function is only called for MapUnitCombatants.
            if (data.general->getTile().aerialDistanceTo(unit.getTile()) <= data.radius &&
                (data.filter == "Military" ||
                 unit.matchesFilter(data.filter, true, data.general->cache.state))) {
                if (!greatGeneralModifier.has_value() ||
                    data.bonus > greatGeneralModifier->bonus) {
                    greatGeneralModifier = std::move(data);
                }
            }
        }
    }

    if (!greatGeneralModifier.has_value()) {
        return {"", 0};
    }

    if (unit.hasUnique(UniqueType::GreatGeneralProvidesDoubleCombatBonus, true) &&
        greatGeneralModifier->general->isGreatPersonOfType("War")) { // apply only on "true" generals
        return {greatGeneralModifier->general->name, greatGeneralModifier->bonus * 2};
    }
    return {greatGeneralModifier->general->name, greatGeneralModifier->bonus};
}

} // namespace unciv::logic::battle
