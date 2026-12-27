#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/Counter.hpp"
#include "unciv/models/ruleset/Belief.hpp"

#include <vector>

namespace unciv::logic::automation::civilization {

/**
 * Religious AI automation: spends stored faith on Great Prophets, Great People, religious
 * buildings, missionaries, and inquisitors, scores religious beliefs for tile/city/empire value,
 * and selects pantheon, founding, enhancing, and free beliefs.
 *
 * Mirrors `com.unciv.logic.automation.civilization.ReligionAutomation` 1:1.
 */
class ReligionAutomation {
public:
    ReligionAutomation() = delete;

    // --- Faith spending ---

    static void spendFaithOnReligion(logic::civilization::Civilization& civInfo);

    // --- Belief rating & selection ---

    static float rateBelief(const logic::civilization::Civilization& civInfo,
                            const models::ruleset::Belief& belief);

    static void chooseReligiousBeliefs(logic::civilization::Civilization& civInfo);

private:
    static void tryBuyAnyReligiousBuilding(logic::civilization::Civilization& civInfo);
    static void buyMissionaryInAnyCity(logic::civilization::Civilization& civInfo);
    static void buyGreatProphetInAnyCity(logic::civilization::Civilization& civInfo);
    static void buyInquisitorNear(logic::civilization::Civilization& civInfo,
                                  logic::city::City& city);
    static void buyGreatPerson(logic::civilization::Civilization& civInfo);

    static float beliefBonusForTile(const models::ruleset::Belief& belief,
                                    const map::tile::Tile& tile,
                                    const logic::city::City& city);

    static float beliefBonusForCity(const logic::civilization::Civilization& civInfo,
                                    const models::ruleset::Belief& belief,
                                    const logic::city::City& city);

    static float beliefBonusForPlayer(const logic::civilization::Civilization& civInfo,
                                      const models::ruleset::Belief& belief);

    static void choosePantheon(logic::civilization::Civilization& civInfo);
    static void foundReligion(logic::civilization::Civilization& civInfo);
    static void enhanceReligion(logic::civilization::Civilization& civInfo);
    static void chooseFreeBeliefs(logic::civilization::Civilization& civInfo);

    static std::vector<const models::ruleset::Belief*> chooseBeliefs(
        const logic::civilization::Civilization& civInfo,
        const models::Counter<models::ruleset::BeliefType>& beliefsToChoose);

    static const models::ruleset::Belief* pickBeliefOfType(
        const logic::civilization::Civilization& civInfo,
        models::ruleset::BeliefType beliefType,
        const gdx::OrderedSet<const models::ruleset::Belief*>& additionalBeliefsToExclude = {});
};

} // namespace unciv::logic::automation::civilization
