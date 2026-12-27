#include "unciv/ui/screens/pickerscreens/PromotionTree.hpp"

#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"

#include <algorithm>
#include <cstdint>
#include <utility>

namespace unciv::ui::screens::pickerscreens {

// ============================================================================
// PromotionTree::PromotionNode
// ============================================================================

PromotionTree::PromotionNode::PromotionNode(const models::ruleset::unit::Promotion& promo,
                                            bool adopted)
    : promotion(promo), isAdopted(adopted) {
    const auto splitName = models::ruleset::unit::Promotion::getBaseNameAndLevel(promotion.name);
    level = splitName.level;
    baseName = splitName.basePromotionName;
}

// ============================================================================
// PromotionTree
// ============================================================================

PromotionTree::PromotionTree(
    std::vector<logic::map::mapunit::AvailablePromotion> availablePromotions,
    std::function<bool(int)> canAffordPromotions)
    : availablePromotions_(std::move(availablePromotions)),
      canAffordPromotions_(std::move(canAffordPromotions)) {
    update();
}

PromotionTree::PromotionTree(const logic::map::mapunit::MapUnit& unit)
    : PromotionTree(
          unit.promotions.getPromotionTreeCandidates(),
          [&unit](int count) { return unit.promotions.canAffordPromotions(count); }) {}

PromotionTree::PromotionTree(const view::MapUnitView& unit)
    : PromotionTree(
          unit.getAvailablePromotions(),
          [unit](int count) { return unit.canAffordPromotions(count); }) {}

void PromotionTree::update() {
    const models::metadata::LocaleCollator collator =
        UncivGame::isCurrentInitialized()
            ? GUI::getSettings().getCollatorFromLocale()
            : models::metadata::LocaleCollator();

    // The following sort is mostly redundant with vanilla rulesets.
    // Still, want to make sure processing left to right, top to bottom will be usable.
    std::vector<const models::ruleset::unit::Promotion*> sortedPromotions;
    sortedPromotions.reserve(availablePromotions_.size());
    for (const auto& avail : availablePromotions_) {
        if (avail.promotion != nullptr) {
            sortedPromotions.push_back(avail.promotion);
        }
    }

    auto primarySortKey = [](const models::ruleset::unit::Promotion* p) -> std::int64_t {
        // Remember to make sure row=0/col=0 stays on top while those without explicit pos go to the end.
        // Also remember the names are historical: row means column on our current screen design.
        if (p->row < 0) {
            return static_cast<std::int64_t>((std::numeric_limits<int>::max)());
        }
        if (p->row == 0) {
            return static_cast<std::int64_t>((std::numeric_limits<int>::min)()) +
                   static_cast<std::int64_t>(p->column);
        }
        return static_cast<std::int64_t>(p->column);
    };

    std::stable_sort(
        sortedPromotions.begin(),
        sortedPromotions.end(),
        [&](const models::ruleset::unit::Promotion* a,
            const models::ruleset::unit::Promotion* b) {
            const std::int64_t aPrimary = primarySortKey(a);
            const std::int64_t bPrimary = primarySortKey(b);
            if (aPrimary != bPrimary) {
                return aPrimary < bPrimary;
            }
            if (a->row != b->row) {
                return a->row < b->row;
            }
            return collator.compare(
                       models::translations::tr(a->name, true),
                       models::translations::tr(b->name, true)) < 0;
        });

    possiblePromotions.clear();
    for (const models::ruleset::unit::Promotion* promo : sortedPromotions) {
        possiblePromotions.add(promo);
    }

    std::unordered_set<std::string> adopted;
    std::unordered_set<std::string> blockedByUniques;
    for (const auto& avail : availablePromotions_) {
        if (avail.promotion == nullptr) {
            continue;
        }
        if (avail.isAdopted) {
            adopted.insert(avail.promotion->name);
        }
        if (avail.isBlockedByUniques) {
            blockedByUniques.insert(avail.promotion->name);
        }
    }

    // Create incomplete node objects.
    nodes_.clear();
    for (const models::ruleset::unit::Promotion* promo : possiblePromotions) {
        const bool isAdopted = (adopted.find(promo->name) != adopted.end());
        nodes_.put(promo->name, std::make_shared<PromotionNode>(*promo, isAdopted));
    }

    // Fill parent/child relations, ignoring prerequisites not in possiblePromotions.
    for (const auto& [name, node] : nodes_) {
        (void)name;
        if (!node || detectLoop(*node)) {
            continue;
        }
        for (const std::string& prerequisite : node->promotion.prerequisites) {
            const auto* parentPtr = nodes_.getPtr(prerequisite);
            if (parentPtr == nullptr || !(*parentPtr)) {
                continue;
            }
            PromotionNode* parent = parentPtr->get();
            node->parents.insert(parent);
            parent->children.add(node.get());
            if (node->level > 0 && node->baseName == parent->baseName) {
                ++parent->levels;
            }
        }
    }

    // Determine unreachable / disabled nodes.
    for (const auto& [name, node] : nodes_) {
        (void)name;
        if (!node) {
            continue;
        }
        // Defensive: if a promotion has prerequisites that are all missing, disallow choosing it.
        if (!node->promotion.prerequisites.empty() && node->parents.empty()) {
            node->unreachable = true;
        }
        if (blockedByUniques.find(node->promotion.name) != blockedByUniques.end()) {
            node->unreachable = true;
        }
    }

    // Calculate depth and distanceToAdopted - nonrecursively, shallows first.
    // Also determine preferredParent / pathIsAmbiguous by weighing distanceToAdopted.
    const int intMax = (std::numeric_limits<int>::max)();
    const int intMin = (std::numeric_limits<int>::min)();

    for (const auto& node : allRoots()) {
        node->depth = 0;
        if (node->isAdopted) {
            node->distanceToAdopted = 0;
        } else if (node->unreachable) {
            node->distanceToAdopted = intMax;
        } else {
            node->distanceToAdopted = 1;
        }
    }

    for (int depth = 0; depth <= 99; ++depth) {
        bool complete = true;
        for (const auto& [name, node] : nodes_) {
            (void)name;
            if (!node) {
                continue;
            }
            if (node->depth == intMin) {
                complete = false;
                continue;
            }
            if (node->depth != depth) {
                continue;
            }
            for (PromotionNode* child : node->children) {
                if (child == nullptr) {
                    continue;
                }
                int distance = 0;
                if (child->isAdopted) {
                    distance = 0;
                } else if (node->distanceToAdopted == intMax || child->unreachable) {
                    distance = intMax;
                } else {
                    distance = node->distanceToAdopted + 1;
                }

                if (child->depth != intMin) {
                    if (child->distanceToAdopted < distance) {
                        continue; // Already reached a better way
                    }
                    if (child->distanceToAdopted == distance) {
                        // Already reached same distance
                        child->pathIsAmbiguous = true;
                        child->preferredParent = nullptr;
                        continue;
                    }
                    // else: Already reached, but a worse way - overwrite fully
                }
                child->depth = depth + 1;
                child->distanceToAdopted = distance;
                child->pathIsAmbiguous = node->pathIsAmbiguous;
                child->preferredParent = node->pathIsAmbiguous ? nullptr : node.get();
            }
        }
        if (complete) {
            break;
        }
    }
}

std::vector<std::shared_ptr<PromotionTree::PromotionNode>> PromotionTree::allNodes() const {
    return nodes_.values();
}

std::vector<std::shared_ptr<PromotionTree::PromotionNode>> PromotionTree::allRoots() const {
    std::vector<std::shared_ptr<PromotionNode>> roots;
    for (const auto& [name, node] : nodes_) {
        (void)name;
        if (node && node->isRoot()) {
            roots.push_back(node);
        }
    }
    return roots;
}

bool PromotionTree::detectLoop(PromotionNode& node) const {
    std::unordered_set<const PromotionNode*> loopCheck;
    loopCheck.reserve(nodes_.size());

    auto detectRecursive = [&](auto&& self,
                               const PromotionNode* cur,
                               int level) -> bool {
        if (level > 99) {
            return true;
        }
        if (loopCheck.find(cur) != loopCheck.end()) {
            return true;
        }
        loopCheck.insert(cur);
        for (const PromotionNode* parent : cur->parents) {
            if (parent != nullptr && self(self, parent, level + 1)) {
                return true;
            }
        }
        return false;
    };

    return detectRecursive(detectRecursive, &node, 0);
}

PromotionTree::PromotionNode* PromotionTree::getNode(
    const models::ruleset::unit::Promotion& promotion) const {
    const auto* ptr = nodes_.getPtr(promotion.name);
    return (ptr != nullptr) ? ptr->get() : nullptr;
}

PromotionTree::PromotionNode* PromotionTree::getReachableNode(
    const models::ruleset::unit::Promotion& promotion) const {
    PromotionNode* node = getNode(promotion);
    if (node == nullptr || node->distanceToAdopted == (std::numeric_limits<int>::max)()) {
        return nullptr;
    }
    return node;
}

bool PromotionTree::canBuyUpTo(const models::ruleset::unit::Promotion& promotion) const {
    const PromotionNode* node = getReachableNode(promotion);
    if (node == nullptr || node->isAdopted) {
        return false;
    }
    // Free promotions don't consume XP; only count non-free promotions in the path.
    const auto path = getPathTo(promotion);
    int nonFreeCount = 0;
    for (const models::ruleset::unit::Promotion* step : path) {
        if (step != nullptr &&
            !step->hasUnique(models::ruleset::unique::UniqueType::FreePromotion)) {
            ++nonFreeCount;
        }
    }
    return canAffordPromotions_ ? canAffordPromotions_(nonFreeCount) : false;
}

std::vector<const models::ruleset::unit::Promotion*> PromotionTree::getPathTo(
    const models::ruleset::unit::Promotion& promotion) const {
    const PromotionNode* node = getReachableNode(promotion);
    if (node == nullptr) {
        return {};
    }
    std::vector<const models::ruleset::unit::Promotion*> result;
    result.push_back(&node->promotion);
    while (true) {
        node = node->preferredParent;
        if (node == nullptr || node->isAdopted) {
            break;
        }
        result.push_back(&node->promotion);
    }
    std::reverse(result.begin(), result.end());
    return result;
}

int PromotionTree::getMaxRows() const {
    return static_cast<int>(nodes_.size());
}

int PromotionTree::getMaxColumns() const {
    if (nodes_.empty()) {
        return 0; // nodes can be empty (civilians with statuses)
    }
    int maxCol = (std::numeric_limits<int>::min)();
    for (const auto& [name, node] : nodes_) {
        (void)name;
        if (!node) {
            continue;
        }
        const int col = std::max(node->promotion.row, node->depth) + node->levels;
        if (col > maxCol) {
            maxCol = col;
        }
    }
    return maxCol == (std::numeric_limits<int>::min)() ? 0 : maxCol;
}

} // namespace unciv::ui::screens::pickerscreens
