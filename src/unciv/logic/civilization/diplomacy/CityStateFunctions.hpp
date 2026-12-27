#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/nation/CityStateType.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/ruleset/tile/ResourceSupplyList.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/stats/Stat.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace unciv::logic::civilization::diplomacy {

/**
 * Class containing city-state-specific functions: initialization, elections,
 * patron gifts (Great People and military units), gold gifts, protection pledges,
 * alliance updates, diplomatic marriage / hostile takeover, tribute willingness and
 * extortion, border intrusion, free techs, barbarian threats, attack/destruction
 * repercussions, resource sharing, and city-state bonus unique queries.
 *
 * Mirrors `com.unciv.logic.civilization.diplomacy.CityStateFunctions` 1:1.
 */
class CityStateFunctions {
public:
    /** Owning civilization (`val civInfo: Civilization`). */
    Civilization* civInfo = nullptr;

    CityStateFunctions() = default;
    explicit CityStateFunctions(Civilization& civInfoRef) noexcept : civInfo(&civInfoRef) {}
    explicit CityStateFunctions(Civilization* civInfoPtr) noexcept : civInfo(civInfoPtr) {}
    CityStateFunctions(const CityStateFunctions&) = default;
    CityStateFunctions& operator=(const CityStateFunctions&) = default;
    CityStateFunctions(CityStateFunctions&&) noexcept = default;
    CityStateFunctions& operator=(CityStateFunctions&&) noexcept = default;
    ~CityStateFunctions() = default;

    void setCivInfo(Civilization& civInfoRef) noexcept { civInfo = &civInfoRef; }
    void setCivInfo(Civilization* civInfoPtr) noexcept { civInfo = civInfoPtr; }

    bool isCivInfoInitialized() const noexcept { return civInfo != nullptr; }
    Civilization& getCivInfo();
    const Civilization& getCivInfo() const;

    /**
     * Attempts to initialize the city-state (personality, mercantile luxury,
     * militaristic unique unit), returning `true` if successful.
     */
    bool initCityState(const models::ruleset::Ruleset& ruleset,
                       const std::string& startingEra,
                       const std::vector<const models::ruleset::nation::Nation*>& usedMajorCivs,
                       gdx::Random& rng);

    /** Convenience overload accepting [usedMajorCivs] by value container. */
    bool initCityState(const models::ruleset::Ruleset& ruleset,
                       const std::string& startingEra,
                       const std::vector<models::ruleset::nation::Nation>& usedMajorCivs,
                       gdx::Random& rng);

    /** Runs scheduled city-state spy elections and updates influence/notifications. */
    void holdElections();

    /** Returns speed-scaled random turn interval for city-state Great Person gifts. */
    int turnsForGreatPersonFromCityState() const;

    /** Grants a random giftable Great Person from this city-state to [receivingCiv]. */
    void giveGreatPersonToPatron(Civilization& receivingCiv);

    /** Grants a unique (for allies) or random constructable military unit to [receivingCiv]. */
    void giveMilitaryUnitToPatron(Civilization& receivingCiv);

    /** Computes influence gained by [donorCiv] when gifting [giftAmount] gold. */
    int influenceGainedByGift(const Civilization& donorCiv, int giftAmount) const;

    /** Processes a gold gift of [giftAmount] from [donorCiv], updating gold, influence, and quests. */
    void receiveGoldGift(Civilization& donorCiv, int giftAmount);

    /** Returns all non-defeated civilizations that currently pledge protection to this city-state. */
    std::vector<Civilization*> getProtectorCivs() const;

    /** Pledges protection by [otherCiv] if permitted. */
    void addProtectorCiv(Civilization& otherCiv);

    /** Withdraws protection by [otherCiv], optionally bypassing cooldown when [forced] is true. */
    void removeProtectorCiv(Civilization& otherCiv, bool forced = false);

    bool otherCivCanPledgeProtection(const Civilization& otherCiv) const;

    bool otherCivCanWithdrawProtection(const Civilization& otherCiv) const;

    /** Recomputes this city-state's ally, updating caches, wars, notifications, and grievances. */
    void updateAllyCivForCityState();

    /**
     * Returns notification actions pointing to the city-state's capital on the map (if any),
     * followed by opening diplomacy with this city-state.
     */
    std::vector<std::shared_ptr<NotificationAction>> getNotificationActions() const;

    /** Computes the gold cost for Diplomatic Marriage (base scaled by speed + unit disband gold). */
    int getDiplomaticMarriageCost() const;

    /** Returns `true` if [otherCiv] satisfies all conditions for Diplomatic Marriage. */
    bool canBeMarriedBy(const Civilization& otherCiv) const;

    /** Executes Diplomatic Marriage, transferring units and cities to [otherCiv] and destroying this CS. */
    void diplomaticMarriage(Civilization& otherCiv);

    /** Executes a Merchant-of-Venice-style hostile takeover, transferring units and cities to [otherCiv]. */
    void hostileTakeover(Civilization& otherCiv);

    /** Returns aggregate tribute willingness score for [demandingCiv]. */
    int getTributeWillingness(const Civilization& demandingCiv,
                              bool demandingWorker = false) const;

    /**
     * Computes the ordered breakdown of tribute willingness modifiers for [demandingCiv].
     * Mirrors `HashMap<String, Int>` backed by `LinkedHashMap` in upstream Kotlin.
     */
    gdx::OrderedMap<std::string, int> getTributeModifiers(const Civilization& demandingCiv,
                                                          bool demandingWorker = false,
                                                          bool requireWholeList = false) const;

    /** Returns the amount of gold yielded by demanding tribute at the current turn and game speed. */
    int goldGainedByTribute() const;

    /** Demands gold tribute for [demandingCiv], reducing influence and notifying protectors/CSs. */
    void tributeGold(Civilization& demandingCiv);

    /** Demands a worker-like civilian unit for [demandingCiv], reducing influence and notifying protectors/CSs. */
    void tributeWorker(Civilization& demandingCiv);

    /** Returns `true` if this city-state's Ally bonuses provide a positive amount of [statType]. */
    bool canProvideStat(models::stats::Stat statType) const;

    /** Applies border intrusion influence penalties and alerts for non-friendly major civs. */
    void updateDiplomaticRelationshipForCityState();

    /** Automatically grants technologies known by strictly more than half of alive major civs. */
    void getFreeTechForCityState();

    /** Counts Barbarian units currently threatening this city-state. */
    int getNumThreateningBarbarians() const;

    /** Rewards [otherCiv] with influence and anger-free intrusion turns for killing a threatening Barbarian. */
    void threateningBarbarianKilledBy(Civilization& otherCiv);

    /** Handles wariness, protector/ally grievances, and attack quests when attacked by [attacker]. */
    void cityStateAttacked(Civilization& attacker);

    /** Records lasting negative influence and notifies protectors and other CSs when destroyed by [attacker]. */
    void cityStateDestroyed(Civilization& attacker);

    /** Asks met major civilizations not yet at war with [attacker] to gift military units. */
    void askForUnitGifts(const Civilization& attacker);

    /** Aggregates positive resources generated by this city-state's cities for its ally. */
    models::ruleset::tile::ResourceSupplyList getCityStateResourcesForAlly() const;

    /**
     * Returns all matching uniques of [uniqueType] provided to this major civ by its city-state friends/allies.
     * Prefer [forEachUniqueProvidedByCityStates] on hot paths.
     */
    std::vector<const models::ruleset::unique::Unique*> getUniquesProvidedByCityStates(
        models::ruleset::unique::UniqueType uniqueType,
        const models::ruleset::unique::GameContext& gameContext) const;

    /** Iterates all matching uniques of [uniqueType] provided to this major civ by its city-state friends/allies. */
    void forEachUniqueProvidedByCityStates(
        models::ruleset::unique::UniqueType uniqueType,
        const models::ruleset::unique::GameContext& gameContext,
        const std::function<void(const models::ruleset::unique::Unique&)>& op) const;

    // --- Static companion helpers ---

    /**
     * Returns bonus uniques granted by [cityStateType] at [relationshipLevel] (Friend or Ally),
     * optionally filtered to [uniqueType].
     */
    static std::vector<const models::ruleset::unique::Unique*> getCityStateBonuses(
        const models::ruleset::nation::CityStateType& cityStateType,
        RelationshipLevel relationshipLevel,
        std::optional<models::ruleset::unique::UniqueType> uniqueType = std::nullopt);

    /** Returns all military unit gift uniques provided by [cityStateType] at [relationshipLevel]. */
    static std::vector<const models::ruleset::unique::Unique*> getMilitaryUnitBonuses(
        const models::ruleset::nation::CityStateType& cityStateType,
        RelationshipLevel relationshipLevel);

    /** Returns the `BaseUnitFilter` string for a city-state unit gift unique. */
    static std::string giftedUnitFilter(const models::ruleset::unique::Unique& unique);

    /** Returns the turn interval between unit gifts for a city-state unit gift unique. */
    static int giftedUnitTurns(const models::ruleset::unique::Unique& unique);

private:
    /** Handles protector grievances, bullying flag, and CS quest notifications when bullied. */
    void cityStateBullied(Civilization& bully);

    void makeOtherCityStatesWaryOfAttacker(Civilization& attacker);
    void triggerProtectorCivs(Civilization& attacker);
    void triggerAllyCivs(Civilization& attacker);
};

} // namespace unciv::logic::civilization::diplomacy
