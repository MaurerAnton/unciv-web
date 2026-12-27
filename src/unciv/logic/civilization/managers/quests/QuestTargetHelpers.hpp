#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"

#include <optional>
#include <string>

namespace unciv::logic::civilization::managers::quests {

/**
 * Deterministic target-selection helpers for City-State quests.
 *
 * Mirrors `internal object QuestTargetHelpers` in
 * `com.unciv.logic.civilization.managers.quests.QuestTargetHelpers` 1:1.
 */
class QuestTargetHelpers {
public:
    QuestTargetHelpers() = delete;

    /**
     * Deterministic RNG seeded by [civ]'s game state (`state.stateBasedRandom("QuestManager")`).
     * By turn so the same civ does not give the same quests always, and by civID so on the same
     * turn different civs give different quests.
     */
    static gdx::Random getRandom(const Civilization& civ);

    /**
     * Deterministic RNG seeded by the diplomacy state between [civ] and [challenger] when known,
     * falling back to `getRandom(civ)`.
     */
    static gdx::Random getRandom(const Civilization& civ, const Civilization* challenger);

    /** Convenience overload accepting a non-null [challenger] reference. */
    static gdx::Random getRandom(const Civilization& civ, const Civilization& challenger);

    /**
     * Returns a random [map::tile::Tile] containing a Barbarian encampment within 8 tiles of
     * [civ]'s capital to be destroyed, or `nullptr` if none exists.
     */
    static map::tile::Tile* getBarbarianEncampmentForQuest(
        const Civilization& civ,
        const Civilization* challenger = nullptr);

    /** Convenience overload accepting a non-null [challenger] reference. */
    static map::tile::Tile* getBarbarianEncampmentForQuest(
        const Civilization& civ,
        const Civilization& challenger);

    /**
     * Returns a random [models::ruleset::tile::TileResource] to be connected to [challenger]'s
     * trade network as a quest. The resource must be a Luxury or Strategic resource, must not be
     * owned by [civ] or [challenger], and must be viewable by [challenger]; returns `nullptr` if
     * none exists.
     */
    static const models::ruleset::tile::TileResource* getResourceForQuest(
        const Civilization& civ,
        const Civilization& challenger);

    /**
     * Returns a random buildable, non-unique World Wonder researched by [challenger], available
     * by settings, and neither built nor more than 25% complete in any city; returns `nullptr` if
     * none exists.
     */
    static const models::ruleset::Building* getWonderToBuildForQuest(
        const Civilization& civ,
        const Civilization& challenger);

    /**
     * Returns a random Natural Wonder name not yet discovered by [challenger] or [civ],
     * or `std::nullopt` if none exists.
     */
    static std::optional<std::string> getNaturalWonderToFindForQuest(
        const Civilization& civ,
        const Civilization& challenger);

    /**
     * Returns a Great Person [models::ruleset::unit::BaseUnit] (normalized via `getReplacedUnit`)
     * not owned by either [challenger] or [civ] and available by settings, or `nullptr` if none exists.
     */
    static const models::ruleset::unit::BaseUnit* getGreatPersonForQuest(
        const Civilization& civ,
        const Civilization& challenger);

    /**
     * Returns a random alive major [Civilization] that [challenger] has met, but whose territory
     * [challenger] has not yet explored; returns `nullptr` if none exists.
     */
    static Civilization* getCivilizationToFindForQuest(
        const Civilization& civ,
        const Civilization& challenger);

    /**
     * Returns a nearby City-State [Civilization] that [civ] wants to target for hostile quests
     * (BullyCityState / ConquerCityState), or `nullptr` if none is close enough.
     */
    static Civilization* getCityStateTarget(
        const Civilization& civ,
        const Civilization& challenger);

    /**
     * Returns the civID of the civilization that most recently bullied [civ]
     * (highest remaining `DiplomacyFlags::Bullied` countdown), or `std::nullopt` if none.
     * Note: forgets after 20 turns have passed.
     */
    static std::optional<std::string> getMostRecentBully(const Civilization& civ);
};

} // namespace unciv::logic::civilization::managers::quests
