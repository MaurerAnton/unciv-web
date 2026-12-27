#include "unciv/ui/screens/civilopediascreen/CivilopediaSubCategory.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/models/ruleset/Belief.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/IConstruction.hpp"
#include "unciv/models/ruleset/Policy.hpp"
#include "unciv/models/ruleset/PolicyBranch.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/ruleset/tech/Era.hpp"
#include "unciv/models/ruleset/tech/Technology.hpp"
#include "unciv/models/ruleset/tile/ResourceType.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/tile/TerrainType.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/ruleset/unit/UnitNameGroup.hpp"
#include "unciv/models/ruleset/unit/UnitType.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"

#include <algorithm>
#include <cstddef>
#include <string>

namespace unciv::ui::screens::civilopediascreen {

namespace {

/** Abbreviation for the translation helper so the ported code stays close to the Kotlin source. */
std::string tr(const std::string& text) {
    return models::translations::tr(text);
}

} // namespace

// --- Companion constants ---

CivilopediaSubCategory CivilopediaSubCategory::tutorials() { return of(-1, "Tutorials"); }

CivilopediaSubCategory CivilopediaSubCategory::greatPeople() { return of(1000, "Great People"); }

CivilopediaSubCategory CivilopediaSubCategory::religious() { return of(1001, "Religious"); }

CivilopediaSubCategory CivilopediaSubCategory::other() { return of(2000, "Other"); }

CivilopediaSubCategory CivilopediaSubCategory::civilizations() { return of(0, "Civilizations"); }

CivilopediaSubCategory CivilopediaSubCategory::cityStates() { return of(1, "City-States"); }

const CivilopediaSubCategory& CivilopediaSubCategory::internationalProject() {
    static const CivilopediaSubCategory instance =
        of(999,
           models::ruleset::Building::buildingTypeText(
               models::ruleset::Building::BuildingType::InternationalProject));
    return instance;
}

CivilopediaSubCategory CivilopediaSubCategory::normalImprovements() {
    return of(0, "Tile Improvements");
}

CivilopediaSubCategory CivilopediaSubCategory::greatImprovements() {
    return of(1, "Great Improvement");
}

CivilopediaSubCategory CivilopediaSubCategory::actionImprovements() { return of(2, "Action"); }

// --- Companion factories ---

CivilopediaSubCategory CivilopediaSubCategory::byBeliefType(models::ruleset::BeliefType type) {
    // private class BeliefSubCategory(val type: BeliefType) : CivilopediaSubCategory
    //   override val sortGroup get() = type.ordinal
    //   override val label get() = type.name.takeUnless { type == BeliefType.None || type == BeliefType.Any }
    const bool noLabel =
        type == models::ruleset::BeliefType::None || type == models::ruleset::BeliefType::Any;
    return ofOptional(models::ruleset::BeliefTypeUtil::ordinal(type),
                      noLabel ? std::nullopt
                              : std::optional<std::string>(
                                    models::ruleset::BeliefTypeUtil::name(type)));
}

CivilopediaSubCategory CivilopediaSubCategory::byConstructionEra(
    const models::ruleset::Ruleset& ruleset,
    const models::ruleset::INonPerpetualConstruction& construction) {
    using models::ruleset::unique::GameContext;
    using models::ruleset::unique::UniqueType;

    // val era = ruleset.technologies[construction.requiredTech]?.era(ruleset)
    const models::ruleset::tech::Era* eraPtr = nullptr;
    if (construction.getRequiredTech().has_value()) {
        const auto& techName = *construction.getRequiredTech();
        const auto* tech = ruleset.technologies.getPtr(techName);
        if (tech != nullptr && *tech != nullptr) {
            eraPtr = (*tech)->era(ruleset);
        }
    }

    auto isReligiousBuilding = [&construction]() {
        const auto matching = construction.getMatchingUniques(
            UniqueType::OnlyAvailable, GameContext::ignoreConditionalsContext());
        return !matching.empty() && matching.front() != nullptr &&
               matching.front()->hasModifier(UniqueType::ConditionalReligionEnabled);
    };
    auto isLimitedByOtherThanTech = [&construction]() {
        return construction.hasUnique(UniqueType::Unavailable,
                                      GameContext::ignoreConditionalsContext()) ||
               construction.hasUnique(UniqueType::OnlyAvailable,
                                      GameContext::ignoreConditionalsContext());
    };

    if (eraPtr != nullptr) {
        // EraSubCategory(era)
        return of(eraPtr->eraNumber, eraPtr->name);
    }
    if (construction.hasUnique(UniqueType::ReligiousUnit)) {
        return religious();
    }
    if (isReligiousBuilding()) {
        return religious();
    }
    const auto* baseUnit = dynamic_cast<const models::ruleset::unit::BaseUnit*>(&construction);
    if (baseUnit != nullptr && baseUnit->isGreatPerson()) {
        return greatPeople();
    }
    if (isLimitedByOtherThanTech()) {
        return other();
    }
    if (construction.hasUnique(UniqueType::IndicatesCapital)) {
        return other();
    }
    if (!ruleset.eras.empty()) {
        const auto& firstEra = ruleset.eras.begin()->second;
        return of(firstEra.eraNumber, firstEra.name);
    }
    return other();
}

CivilopediaSubCategory CivilopediaSubCategory::byEra(const models::ruleset::tech::Era* era) {
    if (era == nullptr) return other();
    return of(era->eraNumber, era->name);
}

CivilopediaSubCategory CivilopediaSubCategory::byImprovementType(
    const models::ruleset::tile::TileImprovement& improvement) {
    if (improvement.isGreatImprovement()) return greatImprovements();
    if (gdx::str::startsWith(improvement.name, "Cancel ")) return actionImprovements();
    if (gdx::str::startsWith(improvement.name, "Remove ")) return actionImprovements();
    if (improvement.name == "Repair") return actionImprovements();
    return normalImprovements();
}

CivilopediaSubCategory CivilopediaSubCategory::byNationType(
    const models::ruleset::nation::Nation& nation) {
    if (nation.isCityState()) return cityStates();
    if (nation.isBarbarian()) return other();
    return civilizations();
}

CivilopediaSubCategory CivilopediaSubCategory::byPolicyBranch(
    const models::ruleset::Ruleset& ruleset,
    const models::ruleset::Policy& policy) {
    // val eraNumber = ruleset.eras[policy.branch.era]?.eraNumber ?: 0
    int eraNumber = 0;
    std::string branchName;
    if (policy.branch != nullptr) {
        branchName = policy.branch->name;
        if (const auto* era = ruleset.eras.getPtr(policy.branch->era); era != nullptr) {
            eraNumber = era->eraNumber;
        }
    }
    const models::ruleset::Policy::PolicyBranchType branchType = policy.policyBranchType();

    // val index = ruleset.policyBranches.keys.indexOf(policy.branch.name)
    int index = -1;
    {
        int position = 0;
        for (const auto& key : ruleset.policyBranches.keys()) {
            if (key == branchName) {
                index = position;
                break;
            }
            ++position;
        }
    }
    const int sort = eraNumber * 10000 + index * 100 +
                     models::ruleset::Policy::policyBranchTypeOrdinal(branchType);
    return of(sort, branchName);
}

CivilopediaSubCategory CivilopediaSubCategory::byResourceType(
    models::ruleset::tile::ResourceType type) {
    const int ordinal = models::ruleset::tile::ResourceTypeUtil::ordinal(type);
    switch (type) {
        case models::ruleset::tile::ResourceType::Luxury:
            return of(ordinal, "Luxury resource");
        case models::ruleset::tile::ResourceType::Strategic:
            return of(ordinal, "Strategic resource");
        case models::ruleset::tile::ResourceType::Bonus:
            return of(ordinal, "Bonus resource");
    }
    return of(ordinal, "Bonus resource");
}

CivilopediaSubCategory CivilopediaSubCategory::byTerrainType(
    models::ruleset::tile::TerrainType type) {
    const int ordinal = models::ruleset::tile::TerrainTypeUtil::ordinal(type);
    switch (type) {
        case models::ruleset::tile::TerrainType::Land:
            return of(ordinal, "Land");
        case models::ruleset::tile::TerrainType::Water:
            return of(ordinal, "Water");
        case models::ruleset::tile::TerrainType::TerrainFeature:
            return of(ordinal, "Features");
        case models::ruleset::tile::TerrainType::NaturalWonder:
            return of(ordinal, "Natural Wonders");
    }
    return of(ordinal, "Land");
}

CivilopediaSubCategory CivilopediaSubCategory::byTutorialCategory(
    const std::optional<std::string>& category) {
    if (!category.has_value()) return tutorials();
    // Build a sort group number based on the first two characters of the category.
    const std::string translated = tr(*category);
    const std::string translatedCategory =
        gdx::str::toLower(translated.substr(0, std::min<std::size_t>(2, translated.size())));
    int sort = 0;
    if (translatedCategory.size() < 2) {
        sort = translatedCategory.empty()
                   ? 0
                   : static_cast<int>(static_cast<unsigned char>(translatedCategory[0]));
    } else {
        sort = (static_cast<int>(static_cast<unsigned char>(translatedCategory[0])) << 16) +
               static_cast<int>(static_cast<unsigned char>(translatedCategory[1]));
    }
    return of(sort, *category);
}

CivilopediaSubCategory CivilopediaSubCategory::byUnitMovementType(
    std::optional<models::ruleset::unit::UnitMovementType> unitMovementType,
    bool isDomain) {
    if (!unitMovementType.has_value()) return other();
    const int sort = models::ruleset::unit::UnitMovementTypeUtil::ordinal(*unitMovementType) * 2 +
                     (isDomain ? 0 : 1);
    return of(sort, models::ruleset::unit::UnitMovementTypeUtil::name(*unitMovementType));
}

CivilopediaSubCategory CivilopediaSubCategory::byUnitTypes(
    const models::ruleset::Ruleset& ruleset,
    const std::vector<std::string>& unitTypes) {
    if (unitTypes.empty()) return other();
    const std::string& unitTypeName = unitTypes.front();
    int index = -1;
    {
        int position = 0;
        for (const auto& key : ruleset.unitTypes.keys()) {
            if (key == unitTypeName) {
                index = position;
                break;
            }
            ++position;
        }
    }
    return of(index, unitTypeName);
}

CivilopediaSubCategory CivilopediaSubCategory::forUnitNameGroup(
    const models::ruleset::Ruleset& ruleset,
    const models::ruleset::unit::UnitNameGroup& group) {
    const auto units = group.getUnits(ruleset);
    if (units.empty() || units.front() == nullptr) return other();
    return byConstructionEra(ruleset, *units.front());
}

} // namespace unciv::ui::screens::civilopediascreen
