#include "unciv/logic/battle/BattleConstants.hpp"

namespace unciv::logic::battle {

static_assert(BattleConstants::LANDING_MALUS == -50);
static_assert(BattleConstants::BOARDING_MALUS == -50);
static_assert(BattleConstants::ATTACKING_ACROSS_RIVER_MALUS == -20);
static_assert(BattleConstants::BASE_FLANKING_BONUS == 10.0f);
static_assert(BattleConstants::MISSING_RESOURCES_MALUS == -25);
static_assert(BattleConstants::EMBARKED_DEFENCE_BONUS == 100);
static_assert(BattleConstants::FORTIFICATION_BONUS == 20);
static_assert(BattleConstants::DAMAGE_REDUCTION_WOUNDED_UNIT_RATIO_PERCENTAGE == 300.0f);
static_assert(BattleConstants::DAMAGE_TO_CIVILIAN_UNIT == 40);

} // namespace unciv::logic::battle
