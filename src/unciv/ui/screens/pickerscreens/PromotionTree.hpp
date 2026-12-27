#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/UnitPromotions.hpp"
#include "unciv/models/ruleset/unit/Promotion.hpp"
#include "unciv/view/MapUnitView.hpp"

#include <functional>
#include <limits>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

namespace unciv::ui::screens::pickerscreens {

/**
 * Dependency graph and shortest-path calculator for a unit's available promotions.
 *
 * Mirrors `com.unciv.ui.screens.pickerscreens.PromotionTree` 1:1.
 */
class PromotionTree {
public:
    /** Node in the unit's promotion dependency DAG. Mirrors `PromotionTree.PromotionNode`. */
    class PromotionNode {
    public:
        const models::ruleset::unit::Promotion& promotion;
        const bool isAdopted;

        /** How many prerequisite steps are needed to reach a root promotion. */
        int depth = (std::numeric_limits<int>::min)();
        /** How many unit-promoting steps are needed to reach this node. */
        int distanceToAdopted = (std::numeric_limits<int>::max)();

        /**
         * The nodes for direct prerequisites of this one (unordered).
         * Note this does not necessarily cover all prerequisites of the node's promotion - see `unreachable`.
         */
        std::unordered_set<PromotionNode*> parents;
        /** Follow this to get an unambiguous path to a root. */
        PromotionNode* preferredParent = nullptr;
        /** All nodes having this one as direct prerequisite - must preserve order as UI uses it. */
        gdx::OrderedSet<PromotionNode*> children;

        /** Off if there is only one "best" path of equal cost to adopt this node's promotion. */
        bool pathIsAmbiguous = false;
        /**
         * On for promotions having unavailable prerequisites (missing in ruleset, or not allowed
         * for the unit's UnitType, and not already adopted either); or currently disabled by a
         * `UniqueType::OnlyAvailable` unique. (Should never be on with a vanilla ruleset.)
         */
        bool unreachable = false;

        /** Name of this node's promotion with `level` suffixes removed, and `[]` brackets removed. */
        std::string baseName;
        /** "Level" of this node's promotion (e.g. Drill I: 1, Drill III: 3 - 0 without suffix). */
        int level = 0;
        /** How many levels of this promotion there are below (including this), minimum 1. */
        int levels = 1;

        PromotionNode(const models::ruleset::unit::Promotion& promo, bool adopted);
        ~PromotionNode() = default;

        /** `true` if this node's promotion has no prerequisites. */
        bool isRoot() const noexcept { return parents.empty(); }

        std::string toString() const { return promotion.name; }
    };

    /** Ordered set of Promotions to show - by Json column/row and translated name. */
    gdx::OrderedSet<const models::ruleset::unit::Promotion*> possiblePromotions;

    PromotionTree(std::vector<logic::map::mapunit::AvailablePromotion> availablePromotions,
                  std::function<bool(int)> canAffordPromotions);

    explicit PromotionTree(const logic::map::mapunit::MapUnit& unit);
    explicit PromotionTree(const view::MapUnitView& unit);

    ~PromotionTree() = default;

    void update();

    std::vector<std::shared_ptr<PromotionNode>> allNodes() const;
    std::vector<std::shared_ptr<PromotionNode>> allRoots() const;

    PromotionNode* getNode(const models::ruleset::unit::Promotion& promotion) const;

    bool canBuyUpTo(const models::ruleset::unit::Promotion& promotion) const;

    std::vector<const models::ruleset::unit::Promotion*> getPathTo(
        const models::ruleset::unit::Promotion& promotion) const;

    // These exist to allow future optimization - safe upper bounds on table dimensions.
    int getMaxRows() const;
    int getMaxColumns() const;

private:
    bool detectLoop(PromotionNode& node) const;
    PromotionNode* getReachableNode(const models::ruleset::unit::Promotion& promotion) const;

    std::vector<logic::map::mapunit::AvailablePromotion> availablePromotions_;
    /** Whether the unit has enough XP to buy the next `count` non-free promotions - queried live. */
    std::function<bool(int)> canAffordPromotions_;
    /** Ordered map, key is the Promotion name, same order as `possiblePromotions`. */
    gdx::OrderedMap<std::string, std::shared_ptr<PromotionNode>> nodes_;
};

} // namespace unciv::ui::screens::pickerscreens
