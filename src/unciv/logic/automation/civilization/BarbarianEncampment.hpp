#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/map/HexMath.hpp"

#include <cstdint>

#include <nlohmann/json.hpp>

namespace unciv::logic::automation::civilization {

/**
 * Tracks a single barbarian encampment on the map, its spawn countdown, spawned unit count,
 * and ghost cooldown period after destruction (15 turns preventing nearby respawns).
 *
 * Mirrors `com.unciv.logic.automation.civilization.BarbarianEncampment` 1:1.
 */
class BarbarianEncampment : public IsPartOfGameInfoSerialization {
public:
    static constexpr bool isPartOfGameInfoSerialization = true;

    map::HexCoord position = map::HexCoord::Zero;
    int countdown = 0;
    int spawnedUnits = -1;
    /** Destroyed encampments haunt the vicinity for 15 turns preventing new spawns. */
    bool destroyed = false;

    /** Transient back-pointer to the owning [GameInfo] (`@Transient lateinit var gameInfo: GameInfo`). */
    GameInfo* gameInfo = nullptr;

    BarbarianEncampment() = default;
    explicit BarbarianEncampment(map::HexCoord positionVal) noexcept : position(positionVal) {}

    BarbarianEncampment(const BarbarianEncampment&) = default;
    BarbarianEncampment& operator=(const BarbarianEncampment&) = default;
    BarbarianEncampment(BarbarianEncampment&&) noexcept = default;
    BarbarianEncampment& operator=(BarbarianEncampment&&) noexcept = default;
    ~BarbarianEncampment() override = default;

    /** Deep-clones serialized fields (transient `gameInfo` is left null). */
    BarbarianEncampment clone() const;

    /** Advances turn countdown and attempts to spawn a barbarian unit when countdown reaches 0. */
    void update();

    /** Halves remaining spawn countdown when the encampment is attacked. */
    void wasAttacked() noexcept;

    /** Marks encampment destroyed with a 15-turn ghost cooldown. */
    void wasDestroyed() noexcept;

    /** Deterministic 32-bit hash matching serialized state. */
    std::int32_t hashCode() const noexcept;

    bool operator==(const BarbarianEncampment& other) const noexcept {
        return position == other.position && countdown == other.countdown &&
               spawnedUnits == other.spawnedUnits && destroyed == other.destroyed;
    }
    bool operator!=(const BarbarianEncampment& other) const noexcept { return !(*this == other); }

    nlohmann::json toJson() const;
    void loadFromJson(const nlohmann::json& j);
    static BarbarianEncampment fromJson(const nlohmann::json& j);

private:
    /** When a barbarian is spawned, seed the counter for next spawn. */
    void resetCountdown();
};

void to_json(nlohmann::json& j, const BarbarianEncampment& encampment);
void from_json(const nlohmann::json& j, BarbarianEncampment& encampment);

} // namespace unciv::logic::automation::civilization
