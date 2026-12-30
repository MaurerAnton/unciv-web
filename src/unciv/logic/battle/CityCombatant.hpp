#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/battle/ICombatant.hpp"
#include "unciv/models/UncivSound.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/UnitType.hpp"

#include <functional>
#include <iosfwd>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace unciv::logic::battle {

/**
 * Combatant adapter wrapping a [city::City].
 *
 * Mirrors `com.unciv.logic.battle.CityCombatant` 1:1.
 */
class CityCombatant : public ICombatant {
public:
    city::City* city = nullptr;

    explicit CityCombatant(city::City& cityRef);
    explicit CityCombatant(city::City* cityPtr);
    explicit CityCombatant(const std::shared_ptr<city::City>& cityPtr);

    CityCombatant(const CityCombatant&);
    CityCombatant& operator=(const CityCombatant&);
    CityCombatant(CityCombatant&&) noexcept;
    CityCombatant& operator=(CityCombatant&&) noexcept;
    ~CityCombatant() override;

    city::City& getCity() const;

    int getMaxHealth() const override;
    int getHealth() const override;
    civilization::Civilization& getCivInfo() const override;
    map::tile::Tile& getTile() const override;
    std::string getName() const override;
    bool isDefeated() const override;
    bool isVisibleTo(const civilization::Civilization& to) const override;
    bool canAttack() const override;
    bool matchesFilter(std::string_view filter, bool multiFilter = true) const override;
    models::UncivSound getAttackSound() const override;

    void takeDamage(int damage) override;

    const models::ruleset::unit::UnitType& getUnitType() const override;
    int getAttackingStrength(const ICombatant* defender = nullptr) const override;
    int getDefendingStrength(const ICombatant* attacker = nullptr) const override;

    bool isRanged() const override;
    bool isAirUnit() const override;
    bool isWaterUnit() const override;
    bool isLandUnit() const override;
    bool isCity() const override;
    bool isCivilian() const override;

    int getCityStrength(const ICombatant* theirCombatant = nullptr,
                        CombatAction combatAction = CombatAction::Defend) const;

    std::vector<const models::ruleset::unique::Unique*> getTriggeredUniques(
        models::ruleset::unique::UniqueType trigger,
        const models::ruleset::unique::GameContext& gameContext,
        const std::function<bool(const models::ruleset::unique::Unique&)>& triggerFilter = {})
        const override;

    std::string toString() const override;

private:
    // Retains ownership while this combatant is live (e.g. if the city is razed mid-combat).
    std::shared_ptr<city::City> cityGuard_;
};

std::ostream& operator<<(std::ostream& os, const CityCombatant& combatant);

} // namespace unciv::logic::battle
