#include "unciv/ui/screens/civilopediascreen/CivilopediaCategories.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/models/metadata/GameParameters.hpp"
#include "unciv/models/ruleset/Belief.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/GlobalUniques.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/Speed.hpp"
#include "unciv/models/ruleset/Tutorial.hpp"
#include "unciv/models/ruleset/Victory.hpp"
#include "unciv/models/ruleset/nation/Difficulty.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/ruleset/nation/Personality.hpp"
#include "unciv/models/ruleset/tech/Era.hpp"
#include "unciv/models/ruleset/tech/Technology.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/ruleset/unit/Promotion.hpp"
#include "unciv/models/ruleset/unit/UnitNameGroup.hpp"
#include "unciv/models/ruleset/unit/UnitType.hpp"
#include "unciv/ui/screens/civilopediascreen/CivilopediaImageGetters.hpp"
#include "unciv/ui/screens/civilopediascreen/ICivilopediaText.hpp"

#include <algorithm>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <utility>

namespace unciv::ui::screens::civilopediascreen {

namespace {

using TextPtr = std::shared_ptr<ICivilopediaText>;

/** Wraps a ruleset-owned model object without taking ownership. */
TextPtr wrap(const models::ruleset::IRulesetObject& object) {
    return std::make_shared<RulesetObjectCivilopediaText>(object);
}

/** Wraps a synthesized model object, taking ownership. */
template <typename T>
TextPtr wrapOwned(T object) {
    return std::make_shared<RulesetObjectCivilopediaText>(
        std::make_shared<const T>(std::move(object)));
}

/** Wraps a synthesized `UnitType` (which does not derive from `IRulesetObject`). */
TextPtr wrapUnitType(models::ruleset::unit::UnitType unitType) {
    return std::make_shared<UnitTypeCivilopediaText>(
        std::make_shared<const models::ruleset::unit::UnitType>(std::move(unitType)));
}

// --- Per-category iterators, mirroring each enum entry's lambda verbatim ---

std::vector<TextPtr> buildingIterator(const models::ruleset::Ruleset& ruleset,
                                      const logic::GameInfo*) {
    // { ruleset, _ -> ruleset.buildings.values.filter { it.type == BuildingType.Building } }
    std::vector<TextPtr> result;
    for (const auto& entry : ruleset.buildings) {
        if (entry.second.type() == models::ruleset::Building::BuildingType::Building) {
            result.push_back(wrap(entry.second));
        }
    }
    return result;
}

std::vector<TextPtr> wonderIterator(const models::ruleset::Ruleset& ruleset,
                                    const logic::GameInfo*) {
    // { ruleset, _ -> ruleset.buildings.values.filter { it.type != BuildingType.Building } }
    std::vector<TextPtr> result;
    for (const auto& entry : ruleset.buildings) {
        if (entry.second.type() != models::ruleset::Building::BuildingType::Building) {
            result.push_back(wrap(entry.second));
        }
    }
    return result;
}

std::vector<TextPtr> resourceIterator(const models::ruleset::Ruleset& ruleset,
                                      const logic::GameInfo*) {
    std::vector<TextPtr> result;
    for (const auto& entry : ruleset.tileResources) {
        result.push_back(wrap(entry.second));
    }
    return result;
}

std::vector<TextPtr> terrainIterator(const models::ruleset::Ruleset& ruleset,
                                     const logic::GameInfo*) {
    std::vector<TextPtr> result;
    for (const auto& entry : ruleset.terrains) {
        result.push_back(wrap(entry.second));
    }
    return result;
}

std::vector<TextPtr> improvementIterator(const models::ruleset::Ruleset& ruleset,
                                         const logic::GameInfo*) {
    std::vector<TextPtr> result;
    for (const auto& entry : ruleset.tileImprovements) {
        result.push_back(wrap(entry.second));
    }
    return result;
}

std::vector<TextPtr> unitIterator(const models::ruleset::Ruleset& ruleset,
                                  const logic::GameInfo*) {
    std::vector<TextPtr> result;
    for (const auto& entry : ruleset.units) {
        result.push_back(wrap(entry.second));
    }
    return result;
}

std::vector<TextPtr> unitTypeIterator(const models::ruleset::Ruleset& ruleset,
                                      const logic::GameInfo*) {
    // { ruleset, _ -> BaseUnitType.getCivilopediaIterator(ruleset) }
    std::vector<TextPtr> result;
    std::vector<models::ruleset::unit::UnitType> unitTypes =
        models::ruleset::unit::UnitType::getCivilopediaIterator(ruleset);
    result.reserve(unitTypes.size());
    for (models::ruleset::unit::UnitType& unitType : unitTypes) {
        result.push_back(wrapUnitType(std::move(unitType)));
    }
    return result;
}

std::vector<TextPtr> nationIterator(const models::ruleset::Ruleset& ruleset,
                                    const logic::GameInfo*) {
    // { ruleset, _ -> ruleset.nations.values.filter { !it.isSpectator } }
    std::vector<TextPtr> result;
    for (const auto& entry : ruleset.nations) {
        if (!entry.second.isSpectator()) {
            result.push_back(wrap(entry.second));
        }
    }
    return result;
}

std::vector<TextPtr> personalityIterator(const models::ruleset::Ruleset& ruleset,
                                         const logic::GameInfo*) {
    // The Personalities file contains unused chaff: keep personalities referenced by a nation.
    std::vector<TextPtr> result;
    for (const auto& entry : ruleset.personalities) {
        const auto& personality = entry.second;
        const bool used = std::any_of(
            ruleset.nations.begin(), ruleset.nations.end(), [&personality](const auto& nationEntry) {
                return nationEntry.second.personality.has_value() &&
                       *nationEntry.second.personality == personality.name;
            });
        if (used) {
            result.push_back(wrap(personality));
        }
    }
    return result;
}

std::vector<TextPtr> technologyIterator(const models::ruleset::Ruleset& ruleset,
                                        const logic::GameInfo*) {
    std::vector<TextPtr> result;
    for (const auto& entry : ruleset.technologies) {
        if (entry.second != nullptr) {
            result.push_back(wrap(*entry.second));
        }
    }
    return result;
}

std::vector<TextPtr> promotionIterator(const models::ruleset::Ruleset& ruleset,
                                       const logic::GameInfo*) {
    std::vector<TextPtr> result;
    for (const auto& entry : ruleset.unitPromotions) {
        result.push_back(wrap(entry.second));
    }
    return result;
}

std::vector<TextPtr> policyIterator(const models::ruleset::Ruleset& ruleset,
                                    const logic::GameInfo*) {
    std::vector<TextPtr> result;
    for (const auto& entry : ruleset.policies) {
        if (entry.second != nullptr) {
            result.push_back(wrap(*entry.second));
        }
    }
    return result;
}

std::vector<TextPtr> beliefIterator(const models::ruleset::Ruleset& ruleset,
                                    const logic::GameInfo*) {
    // (ruleset.beliefs.values.asSequence() + getCivilopediaBeliefsEntry(ruleset) +
    //  getCivilopediaReligionEntry(ruleset)).toList()
    std::vector<TextPtr> result;
    for (const auto& entry : ruleset.beliefs) {
        result.push_back(wrap(entry.second));
    }
    result.push_back(wrapOwned(models::ruleset::Belief::getCivilopediaBeliefsEntry(ruleset)));
    result.push_back(wrapOwned(models::ruleset::Belief::getCivilopediaReligionEntry(ruleset)));
    return result;
}

std::vector<TextPtr> tutorialIterator(const models::ruleset::Ruleset& ruleset,
                                      const logic::GameInfo*) {
    return CivilopediaCategoriesUtil::getCivilopediaTutorials(ruleset);
}

std::vector<TextPtr> victoryIterator(const models::ruleset::Ruleset& ruleset,
                                     const logic::GameInfo* gameInfo) {
    // ruleset.victories.values.filter { gameInfo?.gameParameters?.victoryTypes?.contains(it.name) ?: true }
    std::vector<TextPtr> result;
    for (const auto& entry : ruleset.victories) {
        bool active = true;
        if (gameInfo != nullptr) {
            const std::vector<std::string>& victoryTypes = gameInfo->gameParameters.victoryTypes;
            active = std::find(victoryTypes.begin(), victoryTypes.end(), entry.second.name) !=
                     victoryTypes.end();
        }
        if (active) {
            result.push_back(wrap(entry.second));
        }
    }
    return result;
}

std::vector<TextPtr> unitNameGroupIterator(const models::ruleset::Ruleset& ruleset,
                                           const logic::GameInfo*) {
    // ruleset.unitNameGroups.values.filter { it.unitNames.isNotEmpty() && it.getUnits(ruleset).isNotEmpty() }
    std::vector<TextPtr> result;
    for (const auto& entry : ruleset.unitNameGroups) {
        const auto& group = entry.second;
        if (!group.unitNames.empty() && !group.getUnits(ruleset).empty()) {
            result.push_back(wrap(group));
        }
    }
    return result;
}

std::vector<TextPtr> difficultyIterator(const models::ruleset::Ruleset& ruleset,
                                        const logic::GameInfo*) {
    std::vector<TextPtr> result;
    for (const auto& entry : ruleset.difficulties) {
        result.push_back(wrap(entry.second));
    }
    return result;
}

std::vector<TextPtr> eraIterator(const models::ruleset::Ruleset& ruleset,
                                 const logic::GameInfo*) {
    std::vector<TextPtr> result;
    for (const auto& entry : ruleset.eras) {
        result.push_back(wrap(entry.second));
    }
    return result;
}

std::vector<TextPtr> speedIterator(const models::ruleset::Ruleset& ruleset,
                                   const logic::GameInfo*) {
    std::vector<TextPtr> result;
    for (const auto& entry : ruleset.speeds) {
        result.push_back(wrap(entry.second));
    }
    return result;
}

/** Compile-time table mirroring the Kotlin enum entry declarations in order. */
struct CategoryTableEntry {
    CivilopediaCategories category;
    const char* name;
    const char* label;
    bool hasImage;
    components::input::KeyboardBinding binding;
    const char* headerIcon;
    CivilopediaCategoryIterator iterator;
};

const std::array<CategoryTableEntry, CIVILOPEDIA_CATEGORIES_COUNT>& categoryTable() {
    using components::input::KeyboardBinding;
    static const std::array<CategoryTableEntry, CIVILOPEDIA_CATEGORIES_COUNT> table = {{
        {CivilopediaCategories::Building, "Building", "Buildings", true,
         KeyboardBinding::PediaBuildings, "OtherIcons/Cities", &buildingIterator},
        {CivilopediaCategories::Wonder, "Wonder", "Wonders", true,
         KeyboardBinding::PediaWonders, "OtherIcons/Wonders", &wonderIterator},
        {CivilopediaCategories::Resource, "Resource", "Resources", true,
         KeyboardBinding::PediaResources, "OtherIcons/Resources", &resourceIterator},
        {CivilopediaCategories::Terrain, "Terrain", "Terrains", true,
         KeyboardBinding::PediaTerrains, "OtherIcons/Terrains", &terrainIterator},
        {CivilopediaCategories::Improvement, "Improvement", "Tile Improvements", true,
         KeyboardBinding::PediaImprovements, "OtherIcons/Improvements", &improvementIterator},
        {CivilopediaCategories::Unit, "Unit", "Units", true, KeyboardBinding::PediaUnits,
         "OtherIcons/Shield", &unitIterator},
        {CivilopediaCategories::UnitType, "UnitType", "Unit types", true,
         KeyboardBinding::PediaUnitTypes, "UnitTypeIcons/UnitTypes", &unitTypeIterator},
        {CivilopediaCategories::Nation, "Nation", "Nations", true,
         KeyboardBinding::PediaNations, "OtherIcons/Nations", &nationIterator},
        {CivilopediaCategories::Personality, "Personality", "Personalities", false,
         KeyboardBinding::None, "OtherIcons/Personality", &personalityIterator},
        {CivilopediaCategories::Technology, "Technology", "Technologies", true,
         KeyboardBinding::PediaTechnologies, "TechIcons/Philosophy", &technologyIterator},
        {CivilopediaCategories::Promotion, "Promotion", "Promotions", true,
         KeyboardBinding::PediaPromotions, "UnitPromotionIcons/Mobility", &promotionIterator},
        {CivilopediaCategories::Policy, "Policy", "Policies", true,
         KeyboardBinding::PediaPolicies, "PolicyIcons/Constitution", &policyIterator},
        {CivilopediaCategories::Belief, "Belief", "Religions and Beliefs", true,
         KeyboardBinding::PediaBeliefs, "ReligionIcons/Religion", &beliefIterator},
        {CivilopediaCategories::Tutorial, "Tutorial", "Tutorials", false,
         KeyboardBinding::PediaTutorials, "OtherIcons/ExclamationMark", &tutorialIterator},
        {CivilopediaCategories::Victory, "Victory", "Victory Types", true,
         KeyboardBinding::PediaVictoryTypes, "OtherIcons/Score", &victoryIterator},
        {CivilopediaCategories::UnitNameGroup, "UnitNameGroup", "Unit Names", true,
         KeyboardBinding::PediaUnitNameGroups, "OtherIcons/UnitNameGroups",
         &unitNameGroupIterator},
        {CivilopediaCategories::Difficulty, "Difficulty", "Difficulty levels", false,
         KeyboardBinding::PediaDifficulties, "OtherIcons/Quickstart", &difficultyIterator},
        {CivilopediaCategories::Era, "Era", "Eras", false, KeyboardBinding::PediaEras,
         "OtherIcons/Tyrannosaurus", &eraIterator},
        {CivilopediaCategories::Speed, "Speed", "Speeds", false, KeyboardBinding::PediaSpeeds,
         "OtherIcons/Timer", &speedIterator},
    }};
    return table;
}

const std::array<CivilopediaCategoriesMetadata, CIVILOPEDIA_CATEGORIES_COUNT>&
metadataTable() {
    static const std::array<CivilopediaCategoriesMetadata, CIVILOPEDIA_CATEGORIES_COUNT> cache = [] {
        std::array<CivilopediaCategoriesMetadata, CIVILOPEDIA_CATEGORIES_COUNT> result{};
        const auto& table = categoryTable();
        for (std::size_t i = 0; i < table.size(); ++i) {
            const CategoryTableEntry& entry = table[i];
            CivilopediaCategoriesMetadata meta;
            meta.category = entry.category;
            meta.name = entry.name;
            meta.label = entry.label;
            if (entry.hasImage) {
                meta.getImage = CivilopediaImageGetters::forCategory(entry.category);
            }
            meta.binding = entry.binding;
            meta.headerIcon = entry.headerIcon;
            meta.getCategoryIterator = entry.iterator;
            result[i] = std::move(meta);
        }
        return result;
    }();
    return cache;
}

} // namespace

// --- CivilopediaCategoriesUtil ---

const std::array<CivilopediaCategories, CIVILOPEDIA_CATEGORIES_COUNT>&
CivilopediaCategoriesUtil::entries() {
    static const std::array<CivilopediaCategories, CIVILOPEDIA_CATEGORIES_COUNT> all = {{
        CivilopediaCategories::Building,    CivilopediaCategories::Wonder,
        CivilopediaCategories::Resource,    CivilopediaCategories::Terrain,
        CivilopediaCategories::Improvement, CivilopediaCategories::Unit,
        CivilopediaCategories::UnitType,    CivilopediaCategories::Nation,
        CivilopediaCategories::Personality, CivilopediaCategories::Technology,
        CivilopediaCategories::Promotion,   CivilopediaCategories::Policy,
        CivilopediaCategories::Belief,      CivilopediaCategories::Tutorial,
        CivilopediaCategories::Victory,     CivilopediaCategories::UnitNameGroup,
        CivilopediaCategories::Difficulty,  CivilopediaCategories::Era,
        CivilopediaCategories::Speed,
    }};
    return all;
}

const std::array<CivilopediaCategories, CIVILOPEDIA_CATEGORIES_COUNT>&
CivilopediaCategoriesUtil::values() {
    return entries();
}

const CivilopediaCategoriesMetadata& CivilopediaCategoriesUtil::metadata(
    CivilopediaCategories category) {
    const auto& cache = metadataTable();
    for (const CivilopediaCategoriesMetadata& meta : cache) {
        if (meta.category == category) return meta;
    }
    return cache.front();
}

const std::string& CivilopediaCategoriesUtil::name(CivilopediaCategories category) {
    return metadata(category).name;
}

const std::string& CivilopediaCategoriesUtil::label(CivilopediaCategories category) {
    return metadata(category).label;
}

const CivilopediaImageGetter& CivilopediaCategoriesUtil::getImage(CivilopediaCategories category) {
    return metadata(category).getImage;
}

components::input::KeyboardBinding CivilopediaCategoriesUtil::binding(
    CivilopediaCategories category) {
    return metadata(category).binding;
}

const std::string& CivilopediaCategoriesUtil::headerIcon(CivilopediaCategories category) {
    return metadata(category).headerIcon;
}

const CivilopediaCategoryIterator& CivilopediaCategoriesUtil::getCategoryIterator(
    CivilopediaCategories category) {
    return metadata(category).getCategoryIterator;
}

int CivilopediaCategoriesUtil::ordinal(CivilopediaCategories category) {
    const auto& all = entries();
    for (std::size_t i = 0; i < all.size(); ++i) {
        if (all[i] == category) return static_cast<int>(i);
    }
    return -1;
}

CivilopediaCategories CivilopediaCategoriesUtil::valueOf(const std::string& categoryName) {
    if (const auto found = safeValueOf(categoryName); found.has_value()) return *found;
    throw std::invalid_argument("Unknown CivilopediaCategories: " + categoryName);
}

std::optional<CivilopediaCategories> CivilopediaCategoriesUtil::safeValueOf(
    const std::string& categoryName) {
    for (const CivilopediaCategoriesMetadata& meta : metadataTable()) {
        if (meta.name == categoryName) return meta.category;
    }
    return std::nullopt;
}

bool CivilopediaCategoriesUtil::isValid(const std::string& categoryName) {
    return safeValueOf(categoryName).has_value();
}

std::optional<CivilopediaCategories> CivilopediaCategoriesUtil::fromLink(
    const std::string& linkName) {
    // entries.firstOrNull { it.name == name } ?: entries.firstOrNull { it.label == name }
    for (const CivilopediaCategoriesMetadata& meta : metadataTable()) {
        if (meta.name == linkName) return meta.category;
    }
    for (const CivilopediaCategoriesMetadata& meta : metadataTable()) {
        if (meta.label == linkName) return meta.category;
    }
    return std::nullopt;
}

std::vector<std::shared_ptr<ICivilopediaText>> CivilopediaCategoriesUtil::getCivilopediaTutorials(
    const models::ruleset::Ruleset& ruleset) {
    // tutorials.values + listOfNotNull(globalUniques.takeIf { it.hasUniques() })
    std::vector<std::shared_ptr<ICivilopediaText>> result;
    for (const auto& entry : ruleset.tutorials) {
        result.push_back(wrap(entry.second));
    }
    if (ruleset.globalUniques.hasUniques()) {
        result.push_back(wrap(ruleset.globalUniques));
    }
    return result;
}

// --- Free helpers ---

const CivilopediaCategoriesMetadata& civilopediaCategoriesMetadata(
    CivilopediaCategories category) {
    return CivilopediaCategoriesUtil::metadata(category);
}

std::optional<CivilopediaCategories> civilopediaCategoriesFromLink(const std::string& linkName) {
    return CivilopediaCategoriesUtil::fromLink(linkName);
}

} // namespace unciv::ui::screens::civilopediascreen
