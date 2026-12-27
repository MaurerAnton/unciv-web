#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/battle/MapUnitCombatant.hpp"
#include "unciv/logic/map/HexMath.hpp"

#include <array>
#include <cstddef>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace unciv::logic::battle {

/**
 * Final disposition of a single participant in an [AttackEvent].
 *
 * Mirrors `com.unciv.logic.battle.AttackParticipantOutcome` 1:1.
 */
enum class AttackParticipantOutcome {
    Survived = 0,
    Destroyed = 1,
    Captured = 2,
    Withdrew = 3
};

inline constexpr std::size_t ATTACK_PARTICIPANT_OUTCOME_COUNT = 4;

/** Companion utilities and JSON serialization helpers for [AttackParticipantOutcome]. */
class AttackParticipantOutcomeUtil {
public:
    static const std::array<AttackParticipantOutcome, ATTACK_PARTICIPANT_OUTCOME_COUNT>& entries();
    static const std::array<AttackParticipantOutcome, ATTACK_PARTICIPANT_OUTCOME_COUNT>& values();
    static const std::string& name(AttackParticipantOutcome outcome);
    static int ordinal(AttackParticipantOutcome outcome);
    static AttackParticipantOutcome valueOf(std::string_view outcomeName);
    static std::optional<AttackParticipantOutcome> safeValueOf(std::string_view outcomeName);
    static bool isValid(std::string_view outcomeName);
    static const gdx::OrderedSet<std::string>& names();
    static nlohmann::json toJson(AttackParticipantOutcome outcome);
    static AttackParticipantOutcome fromJson(const nlohmann::json& j);
};

const std::string& attackParticipantOutcomeName(AttackParticipantOutcome outcome);
int attackParticipantOutcomeOrdinal(AttackParticipantOutcome outcome);
AttackParticipantOutcome attackParticipantOutcomeValueOf(std::string_view outcomeName);
std::optional<AttackParticipantOutcome> attackParticipantOutcomeSafeValueOf(
    std::string_view outcomeName);
std::ostream& operator<<(std::ostream& os, AttackParticipantOutcome outcome);
void to_json(nlohmann::json& j, AttackParticipantOutcome outcome);
void from_json(const nlohmann::json& j, AttackParticipantOutcome& outcome);

/**
 * A participant's identity at attack time, independent of later movement, renaming, or capture.
 *
 * Mirrors `com.unciv.logic.battle.AttackParticipant : IsPartOfGameInfoSerialization` 1:1.
 */
class AttackParticipant {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    std::optional<int> unitID = std::nullopt;
    std::string civID;
    std::string name;
    std::optional<std::string> instanceName = std::nullopt;
    map::HexCoord position = map::HexCoord::Zero;
    int healthBefore = 0;
    std::optional<int> healthAfter = std::nullopt;
    /**
     * Actual HP loss recorded by direct combat effects; indirect effect chains are excluded.
     * Destruction or capture without HP loss is represented by [outcome].
     */
    int damageReceived = 0;
    std::optional<AttackParticipantOutcome> outcome = std::nullopt;
    /**
     * Civilizations that identified this particular participant when the attack happened.
     * A combat report may disclose its unit type without identifying the unit, owner, or origin.
     */
    gdx::OrderedSet<std::string> civIdsThatKnowMe;

    AttackParticipant() = default;
    explicit AttackParticipant(const MapUnitCombatant& combatant);

    AttackParticipant(const AttackParticipant&) = default;
    AttackParticipant& operator=(const AttackParticipant&) = default;
    AttackParticipant(AttackParticipant&&) noexcept = default;
    AttackParticipant& operator=(AttackParticipant&&) noexcept = default;
    ~AttackParticipant() = default;

    AttackParticipant clone() const;

    bool equals(const AttackParticipant& other) const;
    bool operator==(const AttackParticipant& other) const { return equals(other); }
    bool operator!=(const AttackParticipant& other) const { return !equals(other); }

    nlohmann::json toJson() const;
    void loadFromJson(const nlohmann::json& j);
    static AttackParticipant fromJson(const nlohmann::json& j);
};

// nlohmann::json ADL serialization hooks.
void to_json(nlohmann::json& j, const AttackParticipant& participant);
void from_json(const nlohmann::json& j, AttackParticipant& participant);

} // namespace unciv::logic::battle
