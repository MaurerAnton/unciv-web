#include "unciv/logic/battle/AttackRecorder.hpp"

#include "unciv/logic/battle/ICombatant.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"

#include <stdexcept>
#include <string>
#include <utility>

namespace unciv::logic::battle {

namespace {

using city::City;
using civilization::Civilization;
using map::TileMap;
using map::mapunit::MapUnit;
using map::tile::Tile;
using models::ruleset::unique::GameContext;

GameInfo* resolveCivGameInfo(const BattleRuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.getCivGameInfo) {
        return hooks.getCivGameInfo(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivGameInfo) {
        return unitHooks.getCivGameInfo(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivGameInfo) {
        return tileHooks.getCivGameInfo(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivGameInfo) {
        return cityHooks.getCivGameInfo(civ);
    }
    if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getCivGameInfo) {
        return ctxHooks.getCivGameInfo(&civ);
    }
    return nullptr;
}

GameInfo* resolveTileMapGameInfo(const TileMap& tileMap) {
    if (tileMap.gameInfo != nullptr) {
        return tileMap.gameInfo;
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getTileMapGameInfo) {
        return tileHooks.getTileMapGameInfo(tileMap);
    }
    return nullptr;
}

std::string resolveCivId(const BattleRuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.getCivId) {
        return hooks.getCivId(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivId) {
        return unitHooks.getCivId(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivId) {
        return tileHooks.getCivId(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivId) {
        return cityHooks.getCivId(civ);
    }
    if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getCivId) {
        if (auto id = ctxHooks.getCivId(&civ); id.has_value()) {
            return *id;
        }
    }
    return {};
}

MapUnit* resolveCivUnitById(const BattleRuntimeHooks& hooks,
                            const Civilization& civ,
                            int unitId) {
    if (hooks.getCivUnitById) {
        return hooks.getCivUnitById(civ, unitId);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivUnits) {
        for (MapUnit* candidate : tileHooks.getCivUnits(civ)) {
            if (candidate != nullptr && candidate->id == unitId) {
                return candidate;
            }
        }
    }
    return nullptr;
}

} // namespace

AttackRecorder::AttackRecorder(const MapUnitCombatant& attacker, const Tile& targetTile) {
    const BattleRuntimeHooks hooks = getBattleRuntimeHooks();
    gameInfo_ = resolveCivGameInfo(hooks, attacker.getCivInfo());

    const GameInfo* targetGameInfo =
        targetTile.tileMap != nullptr ? resolveTileMapGameInfo(*targetTile.tileMap) : nullptr;
    if (targetTile.tileMap == nullptr || targetGameInfo != gameInfo_) {
        gameInfo_ = nullptr;
        throw std::invalid_argument("An attack cannot target another game instance");
    }

    AttackEvent attack(attacker, targetTile);
    event_ = std::move(attack);

    MapUnit& attackerUnit = attacker.getUnit();
    ParticipantState attackerState;
    attackerState.unit = &attackerUnit;
    attackerState.unitKeepAlive = attackerUnit.weak_from_this().lock();
    attackerState.isAttacker = true;
    attackerState.targetIndex = 0;
    participants_.insertOrAssign(attackerUnit.id, std::move(attackerState));
}

AttackEvent& AttackRecorder::validate(const GameInfo* unitGameInfo) {
    AttackEvent& attack = currentEvent();
    if (gameInfo_ != unitGameInfo) {
        throw std::invalid_argument(
            "An attack cannot record effects from another game instance");
    }
    return attack;
}

void AttackRecorder::snapshotTarget(const MapUnitCombatant& combatant) {
    const BattleRuntimeHooks hooks = getBattleRuntimeHooks();
    AttackEvent& attack = validate(resolveCivGameInfo(hooks, combatant.getCivInfo()));
    getOrCreateParticipantState(combatant.getUnit(), attack);
}

void AttackRecorder::markUnitAffected(MapUnit& unit) {
    const BattleRuntimeHooks hooks = getBattleRuntimeHooks();
    AttackEvent& attack = validate(resolveCivGameInfo(hooks, unit.getCiv()));
    getOrCreateParticipantState(unit, attack);
}

void AttackRecorder::recordOutcome(const MapUnitCombatant& combatant,
                                   std::optional<AttackParticipantOutcome> outcome) {
    const BattleRuntimeHooks hooks = getBattleRuntimeHooks();
    AttackEvent& attack = validate(resolveCivGameInfo(hooks, combatant.getCivInfo()));
    if (!outcome.has_value() ||
        (*outcome != AttackParticipantOutcome::Captured &&
         *outcome != AttackParticipantOutcome::Withdrew)) {
        throw std::invalid_argument("Explicit outcome must be Captured or Withdrew");
    }
    getOrCreateParticipantState(combatant.getUnit(), attack).explicitOutcome = outcome;
}

void AttackRecorder::recordDestruction(MapUnit& unit) {
    markUnitAffected(unit);
}

void AttackRecorder::recordDamage(MapUnit& unit, int actualDamage) {
    const BattleRuntimeHooks hooks = getBattleRuntimeHooks();
    AttackEvent& attack = validate(resolveCivGameInfo(hooks, unit.getCiv()));
    if (actualDamage <= 0) {
        return;
    }
    ParticipantState& state = getOrCreateParticipantState(unit, attack);
    resolveRecord(state, attack).damageReceived += actualDamage;
}

AttackRecorder::ParticipantState& AttackRecorder::getOrCreateParticipantState(
    MapUnit& unit,
    AttackEvent& attack) {
    if (ParticipantState* existing = participants_.getPtr(unit.id)) {
        existing->unit = &unit;
        existing->unitKeepAlive = unit.weak_from_this().lock();
        return *existing;
    }

    AttackParticipant record{MapUnitCombatant(unit)};
    attack.targets.push_back(std::move(record));

    ParticipantState created;
    created.unit = &unit;
    created.unitKeepAlive = unit.weak_from_this().lock();
    created.isAttacker = false;
    created.targetIndex = attack.targets.size() - 1U;
    participants_.insertOrAssign(unit.id, std::move(created));
    return participants_.at(unit.id);
}

AttackParticipant& AttackRecorder::resolveRecord(const ParticipantState& state,
                                                 AttackEvent& attack) {
    if (state.isAttacker) {
        if (!attack.attacker.has_value()) {
            throw std::logic_error("AttackEvent::attacker is missing");
        }
        return *attack.attacker;
    }
    return attack.targets.at(state.targetIndex);
}

AttackEvent& AttackRecorder::currentEvent() {
    if (!event_.has_value()) {
        throw std::logic_error("This attack has already finished");
    }
    return *event_;
}

AttackEvent AttackRecorder::finish(std::optional<AttackResolution> resolution) {
    if (!resolution.has_value()) {
        throw std::invalid_argument("Use finishIncomplete for a failed attack");
    }
    return finishRecording(resolution);
}

AttackEvent AttackRecorder::finishIncomplete() {
    return finishRecording(std::nullopt);
}

AttackEvent AttackRecorder::finishRecording(std::optional<AttackResolution> resolution) {
    AttackEvent& attack = currentEvent();
    struct CleanupGuard {
        AttackRecorder* self;
        ~CleanupGuard() {
            self->participants_.clear();
            self->event_.reset();
            self->gameInfo_ = nullptr;
        }
    } guard{this};

    for (auto& [unitId, state] : participants_) {
        (void)unitId;
        finishParticipant(state, attack);
    }
    attack.resolution = resolution;
    AttackEvent result = std::move(attack);
    return result;
}

void AttackRecorder::finishParticipant(const ParticipantState& state, AttackEvent& attack) {
    MapUnit* unit = state.unit;
    if (unit == nullptr) {
        return;
    }
    AttackParticipant& record = resolveRecord(state, attack);
    const BattleRuntimeHooks hooks = getBattleRuntimeHooks();

    const MapUnit* survivingUnit = nullptr;
    if (record.unitID.has_value() && unit->hasCiv()) {
        survivingUnit = resolveCivUnitById(hooks, unit->getCiv(), *record.unitID);
    }

    std::string currentCivId =
        unit->hasCiv() ? resolveCivId(hooks, unit->getCiv()) : std::string{};
    if (currentCivId.empty()) {
        currentCivId = unit->owner;
    }
    const bool captured = currentCivId != record.civID && survivingUnit != nullptr;

    if (state.explicitOutcome.has_value()) {
        record.outcome = state.explicitOutcome;
    } else if (captured) {
        record.outcome = AttackParticipantOutcome::Captured;
    } else if (survivingUnit == nullptr) {
        record.outcome = AttackParticipantOutcome::Destroyed;
    } else {
        record.outcome = AttackParticipantOutcome::Survived;
    }

    record.healthAfter = survivingUnit != nullptr ? survivingUnit->health : unit->health;
}

} // namespace unciv::logic::battle
