#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/battle/AttackEvent.hpp"
#include "unciv/logic/battle/AttackParticipant.hpp"
#include "unciv/logic/battle/MapUnitCombatant.hpp"

#include <cstddef>
#include <memory>
#include <optional>

namespace unciv::logic::battle {

/**
 * Builds a detached history record for combat between units. The caller explicitly [finish]es
 * the record; recording never stores history or publishes notifications as a side effect.
 * Identity and visibility are captured before effects; final HP and outcomes are written once.
 * Callers report direct effects explicitly. This object does not execute or intercept unit mutations.
 *
 * Never store this temporary object in game state, cached GameContexts, Views or deferred actions.
 * Its operations are engine-only; raw records must not be exposed through user-facing APIs.
 *
 * Mirrors `com.unciv.logic.battle.AttackRecorder` 1:1.
 */
class AttackRecorder {
public:
    AttackRecorder(const MapUnitCombatant& attacker, const map::tile::Tile& targetTile);

    AttackRecorder(const AttackRecorder&) = delete;
    AttackRecorder& operator=(const AttackRecorder&) = delete;
    AttackRecorder(AttackRecorder&&) noexcept = default;
    AttackRecorder& operator=(AttackRecorder&&) noexcept = default;
    ~AttackRecorder() = default;

    /** Preserve the intended target even when the attack deals no damage. */
    void snapshotTarget(const MapUnitCombatant& combatant);

    /** Capture identity and initial health before healing or another direct effect changes a unit. */
    void markUnitAffected(map::mapunit::MapUnit& unit);

    /** Capture and withdrawal must be reported explicitly when ordinary survival cannot describe them. */
    void recordOutcome(const MapUnitCombatant& combatant,
                       std::optional<AttackParticipantOutcome> outcome);

    /** Replacement can destroy an old unit object; survival is resolved by stable ID at finish. */
    void recordDestruction(map::mapunit::MapUnit& unit);

    /** Report clamped HP loss before applying it; healing never subtracts from accumulated damage. */
    void recordDamage(map::mapunit::MapUnit& unit, int actualDamage);

    /** Finalize exactly once. Storage and any later delivery are the caller's responsibility. */
    AttackEvent finish(std::optional<AttackResolution> resolution);

    /** Preserve partial history on an explicit exception path; combat mutations are not rolled back. */
    AttackEvent finishIncomplete();

    /** Diagnostic helpers confirming post-finish live state release. */
    bool isFinished() const noexcept { return !event_.has_value(); }
    bool hasLiveGameInfo() const noexcept { return gameInfo_ != nullptr; }
    std::size_t participantCount() const noexcept { return participants_.size(); }

private:
    struct ParticipantState {
        map::mapunit::MapUnit* unit = nullptr;
        /** Keeps a shared-owned MapUnit alive until finish() if destroyed/replaced mid-attack. */
        std::shared_ptr<map::mapunit::MapUnit> unitKeepAlive;
        bool isAttacker = false;
        std::size_t targetIndex = 0;
        std::optional<AttackParticipantOutcome> explicitOutcome = std::nullopt;
    };

    /** Validate once at the recorder boundary, before a unit mutation can take place. */
    AttackEvent& validate(const GameInfo* unitGameInfo);

    ParticipantState& getOrCreateParticipantState(map::mapunit::MapUnit& unit,
                                                  AttackEvent& attack);

    static AttackParticipant& resolveRecord(const ParticipantState& state, AttackEvent& attack);

    AttackEvent& currentEvent();

    AttackEvent finishRecording(std::optional<AttackResolution> resolution);

    void finishParticipant(const ParticipantState& state, AttackEvent& attack);

    GameInfo* gameInfo_ = nullptr;
    std::optional<AttackEvent> event_;
    gdx::OrderedMap<int, ParticipantState> participants_;
};

} // namespace unciv::logic::battle
