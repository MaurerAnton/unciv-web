#include "unciv/logic/map/mapunit/UnitPromotions.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/ruleset/unit/Promotion.hpp"
#include "unciv/models/ruleset/unit/UnitType.hpp"

#include <algorithm>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace unciv::logic::map::mapunit {

namespace {

constexpr float toPercentMultiplier(float percentValue) noexcept {
    return 1.0f + percentValue / 100.0f;
}

} // namespace

// ============================================================================
// AvailablePromotion
// ============================================================================

const models::ruleset::unit::Promotion& AvailablePromotion::getPromotion() const {
    if (promotion == nullptr) {
        throw std::logic_error("AvailablePromotion::getPromotion: promotion pointer is null");
    }
    return *promotion;
}

bool AvailablePromotion::operator==(const AvailablePromotion& other) const {
    const bool promoEqual =
        promotion == other.promotion ||
        (promotion != nullptr && other.promotion != nullptr && *promotion == *other.promotion);
    return promoEqual &&
           isAdopted == other.isAdopted &&
           isBlockedByUniques == other.isBlockedByUniques &&
           isAvailable == other.isAvailable &&
           aiWeight == other.aiWeight;
}

// ============================================================================
// UnitPromotions
// ============================================================================

std::vector<const models::ruleset::unit::Promotion*> UnitPromotions::getPromotions(
    bool sorted) const {
    std::vector<const models::ruleset::unit::Promotion*> result;
    if (promotions.empty() || unit_ == nullptr) {
        return result;
    }
    const models::ruleset::Ruleset* ruleset = unit_->getRulesetOrNull();
    if (ruleset == nullptr) {
        return result;
    }
    const auto& unitPromotions = ruleset->unitPromotions;
    result.reserve(promotions.size());
    if (sorted && promotions.size() > 1) {
        for (const auto& [promoName, promotion] : unitPromotions) {
            (void)promoName;
            if (promotions.contains(promotion.name)) {
                result.push_back(&promotion);
            }
        }
    } else {
        for (const std::string& name : promotions) {
            if (const auto* promotion = unitPromotions.getPtr(name)) {
                result.push_back(promotion);
            }
        }
    }
    return result;
}

int UnitPromotions::xpForNextPromotion() const {
    return xpCostForPromotionNumber(numberOfPromotions + 1);
}

int UnitPromotions::xpForNextNPromotions(int count) const {
    int total = 0;
    for (int i = 1; i <= count; ++i) {
        total += xpCostForPromotionNumber(numberOfPromotions + i);
    }
    return total;
}

int UnitPromotions::xpCostForPromotionNumber(int promotionNumber) const {
    const int baseXpForPromotion = promotionNumber * 10;
    return static_cast<int>(static_cast<float>(baseXpForPromotion) * promotionCostModifier());
}

float UnitPromotions::promotionCostModifier() const {
    float totalPromotionCostModifier = 1.0f;
    if (unit_ != nullptr) {
        unit_->forEachCivMatchingUnique(
            models::ruleset::unique::UniqueType::XPForPromotionModifier,
            [&](const models::ruleset::unique::Unique& unique) {
                if (!unique.params.empty()) {
                    if (const auto pct = gdx::str::toFloatOrNull(unique.params[0])) {
                        totalPromotionCostModifier *= toPercentMultiplier(*pct);
                    }
                }
            });
    }
    // Base case if there is no unique modifying promotion cost
    return totalPromotionCostModifier;
}

int UnitPromotions::totalXpProduced() const noexcept {
    return XP + (numberOfPromotions * (numberOfPromotions + 1)) * 5;
}

float UnitPromotions::valueOfPromotionsAndXp() const {
    int effectiveNumberOfPromotions = numberOfPromotions;
    int remainingFreeXp = XP;
    while (true) {
        const int nextPromotionCost = xpCostForPromotionNumber(effectiveNumberOfPromotions + 1);
        if (nextPromotionCost <= 0 || remainingFreeXp < nextPromotionCost) {
            break;
        }
        effectiveNumberOfPromotions++;
        remainingFreeXp -= nextPromotionCost;
    }
    const int nextCost = xpCostForPromotionNumber(effectiveNumberOfPromotions + 1);
    const float progressToNextPromotion =
        nextCost > 0 ? static_cast<float>(remainingFreeXp) / static_cast<float>(nextCost) : 0.0f;
    const int numberOfFreePromotions = static_cast<int>(promotions.size()) - numberOfPromotions;
    return static_cast<float>(effectiveNumberOfPromotions + numberOfFreePromotions) +
           progressToNextPromotion;
}

bool UnitPromotions::canBePromoted() const {
    const auto available = getAvailablePromotions();
    if (available.empty()) {
        return false;
    }
    if (XP >= xpForNextPromotion()) {
        return true;
    }
    return std::any_of(
        available.begin(),
        available.end(),
        [](const models::ruleset::unit::Promotion* promo) {
            return promo != nullptr &&
                   promo->hasUnique(models::ruleset::unique::UniqueType::FreePromotion);
        });
}

void UnitPromotions::addPromotion(const std::string& promotionName, bool isFree) {
    if (promotions.contains(promotionName) || unit_ == nullptr) {
        return;
    }
    const models::ruleset::Ruleset* ruleset = unit_->getRulesetOrNull();
    if (ruleset == nullptr) {
        return;
    }
    const models::ruleset::unit::Promotion* promotion =
        ruleset->unitPromotions.getPtr(promotionName);
    if (promotion == nullptr) {
        return;
    }

    using models::ruleset::unique::Unique;
    using models::ruleset::unique::UniqueTriggerActivation;
    using models::ruleset::unique::UniqueType;

    if (!isFree) {
        if (!promotion->hasUnique(UniqueType::FreePromotion)) {
            XP -= xpForNextPromotion();
            numberOfPromotions++;
        }

        for (const Unique* unique : unit_->getTriggeredUniques(UniqueType::TriggerUponPromotion)) {
            if (unique != nullptr) {
                UniqueTriggerActivation::triggerUnique(*unique, *unit_);
            }
        }
    }

    for (const Unique* unique : unit_->getTriggeredUniques(
             UniqueType::TriggerUponPromotionGain,
             unit_->cache.state,
             [&](const Unique& u) {
                 return !u.params.empty() && u.params[0] == promotionName;
             })) {
        if (unique != nullptr) {
            UniqueTriggerActivation::triggerUnique(*unique, *unit_);
        }
    }

    if (!promotion->hasUnique(UniqueType::SkipPromotion)) {
        promotions.add(promotionName);
    }

    // If we upgrade this unit to its new version, we already need to have this promotion added,
    // so direct promotion effects run after `promotions.add(promotionName)`.
    doDirectPromotionEffects(*promotion);

    unit_->updateUniques();

    // Some units receive promotions upon construction before being placed on a tile;
    // guard tile presence before updating visible tiles.
    if (unit_->hasTile()) {
        unit_->updateVisibleTiles(); // Some promotions/uniques give the unit bonus sight
    }
}

void UnitPromotions::removePromotion(const std::string& promotionName) {
    if (unit_ == nullptr) {
        throw std::logic_error("UnitPromotions::removePromotion: owning MapUnit is not set");
    }
    const models::ruleset::Ruleset* ruleset = unit_->getRulesetOrNull();
    if (ruleset == nullptr) {
        throw std::logic_error("UnitPromotions::removePromotion: ruleset is not initialized");
    }
    const models::ruleset::unit::Promotion* promotion =
        ruleset->unitPromotions.getPtr(promotionName);
    if (promotion == nullptr) {
        throw std::out_of_range("Promotion not found in ruleset: " + promotionName);
    }

    const auto currentPromotions = getPromotions();
    if (std::find(currentPromotions.begin(), currentPromotions.end(), promotion) !=
        currentPromotions.end()) {
        promotions.erase(promotionName);
        unit_->updateUniques();
        if (unit_->hasTile()) {
            unit_->updateVisibleTiles();
        }

        using models::ruleset::unique::Unique;
        using models::ruleset::unique::UniqueTriggerActivation;
        using models::ruleset::unique::UniqueType;

        for (const Unique* unique : unit_->getTriggeredUniques(
                 UniqueType::TriggerUponPromotionLoss,
                 unit_->cache.state,
                 [&](const Unique& u) {
                     return !u.params.empty() && u.params[0] == promotionName;
                 })) {
            if (unique != nullptr) {
                UniqueTriggerActivation::triggerUnique(*unique, *unit_);
            }
        }
    }
}

void UnitPromotions::doDirectPromotionEffects(const models::ruleset::unit::Promotion& promotion) {
    if (unit_ == nullptr) {
        return;
    }
    using models::ruleset::unique::Unique;
    using models::ruleset::unique::UniqueTriggerActivation;

    const std::string triggerNotificationText =
        "due to our [" + unit_->name + "] being promoted";
    for (const Unique& unique : promotion.uniqueObjects()) {
        if (!unique.conditionalsApply(unit_->cache.state) || unique.hasTriggerConditional()) {
            continue;
        }
        const int multiplier = unique.getUniqueMultiplier(unit_->cache.state);
        for (int i = 0; i < multiplier; ++i) {
            UniqueTriggerActivation::triggerUnique(
                unique, *unit_, std::nullopt, triggerNotificationText);
        }
    }
}

std::vector<const models::ruleset::unit::Promotion*> UnitPromotions::getAvailablePromotions()
    const {
    std::vector<const models::ruleset::unit::Promotion*> result;
    if (unit_ == nullptr) {
        return result;
    }
    const models::ruleset::Ruleset* ruleset = unit_->getRulesetOrNull();
    if (ruleset == nullptr) {
        return result;
    }
    for (const auto& [promoName, promotion] : ruleset->unitPromotions) {
        (void)promoName;
        if (isAvailable(promotion)) {
            result.push_back(&promotion);
        }
    }
    return result;
}

std::vector<AvailablePromotion> UnitPromotions::getPromotionTreeCandidates() const {
    std::vector<AvailablePromotion> result;
    if (unit_ == nullptr || !unit_->hasBaseUnit()) {
        return result;
    }
    const models::ruleset::Ruleset* ruleset = unit_->getRulesetOrNull();
    if (ruleset == nullptr) {
        return result;
    }

    using models::ruleset::unique::GameContext;
    using models::ruleset::unique::Unique;
    using models::ruleset::unique::UniqueType;

    const GameContext& state = unit_->cache.state;
    const std::string& unitTypeName = unit_->getBaseUnit().unitType;

    for (const auto& [promoName, promotion] : ruleset->unitPromotions) {
        (void)promoName;
        const bool adopted = promotions.contains(promotion.name);
        if (!adopted && !gdx::contains(promotion.unitTypes, unitTypeName)) {
            continue;
        }

        bool blocked = promotion.hasUnique(UniqueType::Unavailable, state);
        if (!blocked) {
            const auto onlyAvailableUniques = promotion.getMatchingUniques(
                UniqueType::OnlyAvailable, GameContext::ignoreConditionalsContext());
            blocked = std::any_of(
                onlyAvailableUniques.begin(),
                onlyAvailableUniques.end(),
                [&](const Unique* unique) {
                    return unique != nullptr && !unique->conditionalsApply(state);
                });
        }

        result.emplace_back(
            promotion,
            adopted,
            blocked,
            isAvailable(promotion),
            promotion.getWeightForAiDecision(state));
    }
    return result;
}

bool UnitPromotions::canAffordPromotions(int count) const {
    return XP >= xpForNextNPromotions(count);
}

bool UnitPromotions::isAvailable(const models::ruleset::unit::Promotion& promotion) const {
    if (unit_ == nullptr || !unit_->hasBaseUnit()) {
        return false;
    }
    if (promotions.contains(promotion.name)) {
        return false;
    }
    if (!gdx::contains(promotion.unitTypes, unit_->type().name)) {
        return false;
    }
    if (!promotion.prerequisites.empty()) {
        const bool hasAnyPrerequisite = std::any_of(
            promotion.prerequisites.begin(),
            promotion.prerequisites.end(),
            [&](const std::string& prereq) { return promotions.contains(prereq); });
        if (!hasAnyPrerequisite) {
            return false;
        }
    }

    using models::ruleset::unique::GameContext;
    using models::ruleset::unique::Unique;
    using models::ruleset::unique::UniqueType;

    const GameContext& stateForConditionals = unit_->cache.state;
    if (promotion.hasUnique(UniqueType::Unavailable, stateForConditionals)) {
        return false;
    }
    const auto onlyAvailableUniques = promotion.getMatchingUniques(
        UniqueType::OnlyAvailable, GameContext::ignoreConditionalsContext());
    for (const Unique* unique : onlyAvailableUniques) {
        if (unique != nullptr && !unique->conditionalsApply(stateForConditionals)) {
            return false;
        }
    }
    return true;
}

UnitPromotions UnitPromotions::clone() const {
    UnitPromotions toReturn;
    toReturn.XP = XP;
    toReturn.promotions = promotions;
    toReturn.numberOfPromotions = numberOfPromotions;
    return toReturn;
}

UnitPromotions UnitPromotions::clone(MapUnit& unit) const {
    UnitPromotions toReturn = clone();
    toReturn.unit_ = &unit;
    return toReturn;
}

UnitPromotions UnitPromotions::clone(MapUnit* unit) const {
    UnitPromotions toReturn = clone();
    toReturn.unit_ = unit;
    return toReturn;
}

bool UnitPromotions::equals(const UnitPromotions& other) const {
    return XP == other.XP &&
           promotions == other.promotions &&
           numberOfPromotions == other.numberOfPromotions;
}

nlohmann::json UnitPromotions::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    if (XP != 0) {
        j["XP"] = XP;
    }
    if (!promotions.empty()) {
        nlohmann::json arr = nlohmann::json::array();
        for (const std::string& promo : promotions) {
            arr.push_back(promo);
        }
        j["promotions"] = std::move(arr);
    }
    if (numberOfPromotions != 0) {
        j["numberOfPromotions"] = numberOfPromotions;
    }
    return j;
}

void UnitPromotions::loadFromJson(const nlohmann::json& j) {
    XP = 0;
    promotions.clear();
    numberOfPromotions = 0;

    if (!j.is_object()) {
        return;
    }

    if (const auto it = j.find("XP"); it != j.end() && !it->is_null()) {
        const nlohmann::json& val = unciv::json::detail::unwrapGdxValue(*it);
        if (val.is_number_integer()) {
            XP = val.get<int>();
        } else if (val.is_number()) {
            XP = static_cast<int>(val.get<double>());
        } else if (val.is_string()) {
            if (const auto parsed = gdx::str::toIntOrNull(val.get_ref<const std::string&>())) {
                XP = *parsed;
            }
        }
    }

    if (const auto it = j.find("promotions"); it != j.end() && !it->is_null()) {
        const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(*it);
        const nlohmann::json* arrayPtr = nullptr;
        if (unwrapped.is_array()) {
            arrayPtr = &unwrapped;
        } else if (unwrapped.is_object()) {
            if (const auto itemsIt = unwrapped.find("items");
                itemsIt != unwrapped.end() && itemsIt->is_array()) {
                arrayPtr = &(*itemsIt);
            }
        }
        if (arrayPtr != nullptr) {
            for (const auto& elem : *arrayPtr) {
                const nlohmann::json& elemVal = unciv::json::detail::unwrapGdxValue(elem);
                if (elemVal.is_string()) {
                    promotions.add(elemVal.get<std::string>());
                }
            }
        }
    }

    if (const auto it = j.find("numberOfPromotions"); it != j.end() && !it->is_null()) {
        const nlohmann::json& val = unciv::json::detail::unwrapGdxValue(*it);
        if (val.is_number_integer()) {
            numberOfPromotions = val.get<int>();
        } else if (val.is_number()) {
            numberOfPromotions = static_cast<int>(val.get<double>());
        } else if (val.is_string()) {
            if (const auto parsed = gdx::str::toIntOrNull(val.get_ref<const std::string&>())) {
                numberOfPromotions = *parsed;
            }
        }
    }
}

UnitPromotions UnitPromotions::fromJson(const nlohmann::json& j) {
    UnitPromotions result;
    result.loadFromJson(j);
    return result;
}

void to_json(nlohmann::json& j, const UnitPromotions& promotions) {
    j = promotions.toJson();
}

void from_json(const nlohmann::json& j, UnitPromotions& promotions) {
    promotions.loadFromJson(j);
}

} // namespace unciv::logic::map::mapunit
