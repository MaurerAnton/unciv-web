#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/battle/ICombatant.hpp"
#include "unciv/models/UncivSound.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/UnitType.hpp"

#include <cstddef>
#include <functional>
#include <iosfwd>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace unciv::logic::battle {

/**
 * Combatant adapter wrapping a [map::mapunit::MapUnit].
 *
 * Mirrors `com.unciv.logic.battle.MapUnitCombatant` 1:1.
 */
class MapUnitCombatant : public ICombatant {
public:
    map::mapunit::MapUnit* unit = nullptr;

    explicit MapUnitCombatant(map::mapunit::MapUnit& unitRef);
    explicit MapUnitCombatant(map::mapunit::MapUnit* unitPtr);
    explicit MapUnitCombatant(const std::shared_ptr<map::mapunit::MapUnit>& unitPtr);

    MapUnitCombatant(const MapUnitCombatant&);
    MapUnitCombatant& operator=(const MapUnitCombatant&);
    MapUnitCombatant(MapUnitCombatant&&) noexcept;
    MapUnitCombatant& operator=(MapUnitCombatant&&) noexcept;
    ~MapUnitCombatant() override;

    map::mapunit::MapUnit& getUnit() const;

    int getHealth() const override;
    int getMaxHealth() const override;
    civilization::Civilization& getCivInfo() const override;
    map::tile::Tile& getTile() const override;
    std::string getName() const override;
    bool isDefeated() const override;
    bool canAttack() const override;
    bool matchesFilter(std::string_view filter, bool multiFilter = true) const override;
    models::UncivSound getAttackSound() const override;
    bool isVisibleTo(const civilization::Civilization& to) const override;

    std::string getNotificationDisplay(std::string_view leadingText = "") const override;

    void takeDamage(int damage) override;

    int getAttackingStrength(const ICombatant* defender = nullptr) const override;
    int getDefendingStrength(const ICombatant* attacker = nullptr) const override;

    const models::ruleset::unit::UnitType& getUnitType() const override;

    bool isRanged() const override;
    bool isAirUnit() const override;
    bool isWaterUnit() const override;
    bool isLandUnit() const override;
    bool isCity() const override;
    bool isCivilian() const override;

    std::string toString() const override;

    std::vector<const models::ruleset::unique::Unique*> getMatchingUniques(
        models::ruleset::unique::UniqueType uniqueType,
        const models::ruleset::unique::GameContext& gameContext,
        bool checkCivUniques) const;

    std::vector<const models::ruleset::unique::Unique*> getTriggeredUniques(
        models::ruleset::unique::UniqueType trigger,
        const models::ruleset::unique::GameContext& gameContext,
        const std::function<bool(const models::ruleset::unique::Unique&)>& triggerFilter = {})
        const override;

    bool hasUnique(models::ruleset::unique::UniqueType uniqueType,
                   const models::ruleset::unique::GameContext* conditionalState = nullptr) const;
    bool hasUnique(models::ruleset::unique::UniqueType uniqueType,
                   const models::ruleset::unique::GameContext& conditionalState) const;

    std::size_t hashCode() const noexcept override;
    bool equals(const ICombatant& other) const override;

    bool operator==(const MapUnitCombatant& other) const noexcept { return unit == other.unit; }
    bool operator!=(const MapUnitCombatant& other) const noexcept { return unit != other.unit; }

private:
    // Retains ownership while this combatant is live, matching Kotlin/JVM GC semantics
    // when takeDamage()/destroy() removes the unit from its tile mid-Battle::attack.
    std::shared_ptr<map::mapunit::MapUnit> unitGuard_;
};

std::ostream& operator<<(std::ostream& os, const MapUnitCombatant& combatant);

} // namespace unciv::logic::battle

namespace std {

template <>
struct hash<unciv::logic::battle::MapUnitCombatant> {
    std::size_t operator()(const unciv::logic::battle::MapUnitCombatant& combatant) const noexcept {
        return std::hash<const unciv::logic::map::mapunit::MapUnit*>{}(combatant.unit);
    }
};

} // namespace std
