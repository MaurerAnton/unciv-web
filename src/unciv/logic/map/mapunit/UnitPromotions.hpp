#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/unit/Promotion.hpp"

#include <stdexcept>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::logic::map::mapunit {

/**
 * A promotion that may appear in a promotion tree for a unit.
 *
 * Mirrors `com.unciv.logic.map.mapunit.AvailablePromotion` 1:1.
 */
class AvailablePromotion {
public:
    const models::ruleset::unit::Promotion* promotion = nullptr;
    /** The unit already has this promotion. */
    bool isAdopted = false;
    /** The promotion's own uniques currently disallow picking it (`Unavailable`, or unmet `OnlyAvailable` conditionals). */
    bool isBlockedByUniques = false;
    /** The unit could pick this promotion right now (not adopted, prerequisites met, not blocked). */
    bool isAvailable = false;
    /** Weight for AI random choice, evaluated in the context of the unit. */
    float aiWeight = 0.0f;

    AvailablePromotion() = default;
    AvailablePromotion(const models::ruleset::unit::Promotion* promoPtr,
                       bool adopted,
                       bool blockedByUniques,
                       bool available,
                       float weight) noexcept
        : promotion(promoPtr),
          isAdopted(adopted),
          isBlockedByUniques(blockedByUniques),
          isAvailable(available),
          aiWeight(weight) {}

    AvailablePromotion(const models::ruleset::unit::Promotion& promoRef,
                       bool adopted,
                       bool blockedByUniques,
                       bool available,
                       float weight) noexcept
        : promotion(&promoRef),
          isAdopted(adopted),
          isBlockedByUniques(blockedByUniques),
          isAvailable(available),
          aiWeight(weight) {}

    /** Dereferences [promotion]; throws `std::logic_error` if null. */
    const models::ruleset::unit::Promotion& getPromotion() const;

    bool operator==(const AvailablePromotion& other) const;
    bool operator!=(const AvailablePromotion& other) const { return !(*this == other); }
};

/**
 * Tracks a [MapUnit]'s accumulated experience, purchased promotion count, and acquired promotions.
 *
 * Mirrors `com.unciv.logic.map.mapunit.UnitPromotions : IsPartOfGameInfoSerialization` 1:1.
 */
class UnitPromotions {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    /** Experience this unit has accumulated on top of the last promotion. */
    int XP = 0;

    /** The _names_ of the promotions this unit has acquired - see [getPromotions] for object access. */
    gdx::OrderedSet<std::string> promotions;

    /**
     * The number of times this unit has been promoted using experience, not counting free promotions
     * (some promotions come from construction in a specific city, wonders, etc.).
     */
    int numberOfPromotions = 0;

    UnitPromotions() = default;
    UnitPromotions(const UnitPromotions&) = default;
    UnitPromotions& operator=(const UnitPromotions&) = default;
    UnitPromotions(UnitPromotions&&) noexcept = default;
    UnitPromotions& operator=(UnitPromotions&&) noexcept = default;
    ~UnitPromotions() = default;

    /**
     * Gets this unit's promotions as objects.
     * @param sorted If `true`, return the promotions in ruleset JSON order for display.
     */
    std::vector<const models::ruleset::unit::Promotion*> getPromotions(bool sorted = false) const;

    /** Binds the transient owning [MapUnit] reference. */
    void setTransients(MapUnit& unit) noexcept { unit_ = &unit; }
    void setTransients(MapUnit* unit) noexcept { unit_ = unit; }

    bool hasUnit() const noexcept { return unit_ != nullptr; }
    MapUnit* getUnitPtr() const noexcept { return unit_; }

    /** @return The XP points needed to "buy" the next promotion (10, 20, 30, ... scaled by modifiers). */
    int xpForNextPromotion() const;

    /** @return The XP points needed to "buy" the next [count] promotions. */
    int xpForNextNPromotions(int count) const;

    /** @return Total XP including that already "spent" on promotions. */
    int totalXpProduced() const noexcept;

    /**
     * @return Combined value of all promotions and XP = number of promotions if all XP is spent +
     *         number of free promotions + progress to next promotion.
     */
    float valueOfPromotionsAndXp() const;

    /** @return `true` if at least one promotion is available and either affordable or free. */
    bool canBePromoted() const;

    /**
     * Adds [promotionName] to this unit, deducting XP (unless [isFree] or `FreePromotion`),
     * triggering promotion hooks, executing direct promotion effects, and updating uniques & visibility.
     */
    void addPromotion(const std::string& promotionName, bool isFree = false);

    /**
     * Removes [promotionName] from this unit, updating uniques & visibility and triggering
     * `UniqueType::TriggerUponPromotionLoss`.
     */
    void removePromotion(const std::string& promotionName);

    /**
     * Gets all promotions this unit could currently "buy" with enough [XP].
     * Checks unit type, already acquired promotions, prerequisites, and incompatibility uniques.
     */
    std::vector<const models::ruleset::unit::Promotion*> getAvailablePromotions() const;

    /** All promotions this unit could have in its promotion tree: those matching its unit type, plus those already adopted. */
    std::vector<AvailablePromotion> getPromotionTreeCandidates() const;

    /** @return `true` if `XP >= xpForNextNPromotions(count)`. */
    bool canAffordPromotions(int count) const;

    UnitPromotions clone() const;
    UnitPromotions clone(MapUnit& unit) const;
    UnitPromotions clone(MapUnit* unit) const;

    // For JSON serialization, to not serialize an empty object.
    bool equals(const UnitPromotions& other) const;
    bool operator==(const UnitPromotions& other) const { return equals(other); }
    bool operator!=(const UnitPromotions& other) const { return !equals(other); }

    nlohmann::json toJson() const;
    void loadFromJson(const nlohmann::json& j);
    static UnitPromotions fromJson(const nlohmann::json& j);

private:
    int xpCostForPromotionNumber(int promotionNumber) const;
    float promotionCostModifier() const;
    void doDirectPromotionEffects(const models::ruleset::unit::Promotion& promotion);
    bool isAvailable(const models::ruleset::unit::Promotion& promotion) const;

    MapUnit* unit_ = nullptr;
};

// nlohmann::json ADL serialization hooks for UnitPromotions.
void to_json(nlohmann::json& j, const UnitPromotions& promotions);
void from_json(const nlohmann::json& j, UnitPromotions& promotions);

} // namespace unciv::logic::map::mapunit
