#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/battle/AttackParticipant.hpp"
#include "unciv/logic/battle/MapUnitCombatant.hpp"
#include "unciv/logic/map/HexMath.hpp"

#include <array>
#include <cstddef>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::logic::battle {

/**
 * Overall resolution state of an [AttackEvent].
 *
 * Mirrors `com.unciv.logic.battle.AttackResolution` 1:1.
 */
enum class AttackResolution {
    Completed = 0,
    Withdrawn = 1
};

inline constexpr std::size_t ATTACK_RESOLUTION_COUNT = 2;

/** Companion utilities and JSON serialization helpers for [AttackResolution]. */
class AttackResolutionUtil {
public:
    static const std::array<AttackResolution, ATTACK_RESOLUTION_COUNT>& entries();
    static const std::array<AttackResolution, ATTACK_RESOLUTION_COUNT>& values();
    static const std::string& name(AttackResolution resolution);
    static int ordinal(AttackResolution resolution);
    static AttackResolution valueOf(std::string_view resolutionName);
    static std::optional<AttackResolution> safeValueOf(std::string_view resolutionName);
    static bool isValid(std::string_view resolutionName);
    static const gdx::OrderedSet<std::string>& names();
    static nlohmann::json toJson(AttackResolution resolution);
    static AttackResolution fromJson(const nlohmann::json& j);
};

const std::string& attackResolutionName(AttackResolution resolution);
int attackResolutionOrdinal(AttackResolution resolution);
AttackResolution attackResolutionValueOf(std::string_view resolutionName);
std::optional<AttackResolution> attackResolutionSafeValueOf(std::string_view resolutionName);
std::ostream& operator<<(std::ostream& os, AttackResolution resolution);
void to_json(nlohmann::json& j, AttackResolution resolution);
void from_json(const nlohmann::json& j, AttackResolution& resolution);

/**
 * One unit attack and the endpoints each civilization observed when it happened.
 * Knowledge is captured during the attack and never expanded by later exploration.
 *
 * Mirrors `com.unciv.logic.battle.AttackEvent : IsPartOfGameInfoSerialization` 1:1.
 */
class AttackEvent {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    int turn = 0;
    map::HexCoord sourceTile = map::HexCoord::Zero;
    map::HexCoord targetTile = map::HexCoord::Zero;
    gdx::OrderedSet<std::string> civIdsKnowingAttackSource;
    gdx::OrderedSet<std::string> civIdsKnowingAttackTarget;
    std::optional<AttackResolution> resolution = std::nullopt;
    std::optional<AttackParticipant> attacker = std::nullopt;
    /** The intended target and units affected by direct combat effects. */
    std::vector<AttackParticipant> targets;

    AttackEvent() = default;
    AttackEvent(const MapUnitCombatant& attackerCombatant, const map::tile::Tile& targetTileRef);

    AttackEvent(const AttackEvent&) = default;
    AttackEvent& operator=(const AttackEvent&) = default;
    AttackEvent(AttackEvent&&) noexcept = default;
    AttackEvent& operator=(AttackEvent&&) noexcept = default;
    ~AttackEvent() = default;

    AttackEvent clone() const;

    bool equals(const AttackEvent& other) const;
    bool operator==(const AttackEvent& other) const { return equals(other); }
    bool operator!=(const AttackEvent& other) const { return !equals(other); }

    nlohmann::json toJson() const;
    void loadFromJson(const nlohmann::json& j);
    static AttackEvent fromJson(const nlohmann::json& j);
};

// nlohmann::json ADL serialization hooks.
void to_json(nlohmann::json& j, const AttackEvent& event);
void from_json(const nlohmann::json& j, AttackEvent& event);

} // namespace unciv::logic::battle
