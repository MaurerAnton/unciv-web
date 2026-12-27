#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/RulesetObject.hpp"
#include "unciv/models/ruleset/tech/Technology.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/ui/objectdescriptions/FormattedLineListBuilder.hpp"

#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace unciv::ui::objectdescriptions {

/**
 * Generates TechPickerScreen descriptions, TechButton icon lists (with optional O(1) index),
 * and Civilopedia markup for [models::ruleset::tech::Technology].
 *
 * Mirrors `com.unciv.ui.objectdescriptions.TechnologyDescriptions` 1:1.
 */
class TechnologyDescriptions {
public:
    /**
     * Optional runtime callbacks decoupling `TechnologyDescriptions::getTechEnabledIcons` from
     * not-yet-translated portrait / image builders (`ImageGetter`,
     * `PortraitUnavailableWonderForTechTree`).
     */
    struct RuntimeHooks {
        /** Mirrors `ImageGetter.getConstructionPortrait(name, size)`. */
        std::function<std::shared_ptr<gdx::Group>(const std::string& name, float size)>
            getConstructionPortrait;

        /** Mirrors `ImageGetter.getResourcePortrait(name, size)`. */
        std::function<std::shared_ptr<gdx::Group>(const std::string& name, float size)>
            getResourcePortrait;

        /** Mirrors `ImageGetter.getImprovementPortrait(name, size)`. */
        std::function<std::shared_ptr<gdx::Group>(const std::string& name, float size)>
            getImprovementPortrait;

        /** Mirrors `ImageGetter.getUniquePortrait(name, size)`. */
        std::function<std::shared_ptr<gdx::Group>(const std::string& name, float size)>
            getUniquePortrait;

        /** Mirrors `PortraitUnavailableWonderForTechTree(buildingName, size)`. */
        std::function<std::shared_ptr<gdx::Group>(const std::string& name, float size)>
            createUnavailableWonderPortrait;

        /** Mirrors `ImageGetter.getRedCross(size, alpha)`. */
        std::function<std::shared_ptr<gdx::Actor>(float size, float alpha)> getRedCross;
    };

    /**
     * Precomputed per-tech lookup index constructed by [buildTechIconsIndex] for O(1) icon lookup
     * in [getTechEnabledIcons].
     *
     * Mirrors `TechnologyDescriptions.TechIconsIndex` 1:1.
     */
    class TechIconsIndex {
    public:
        std::unordered_map<std::string, std::vector<const models::ruleset::unit::BaseUnit*>>
            enabledUnitsByTech;
        std::unordered_map<std::string, std::vector<const models::ruleset::Building*>>
            enabledBuildingsByTech;
        std::unordered_map<std::string, std::vector<const models::ruleset::RulesetStatsObject*>>
            obsoletedObjectsByTech;
        std::unordered_map<std::string, std::vector<const models::ruleset::tile::TileResource*>>
            resourcesByRevealedTech;
        std::unordered_map<std::string, std::vector<const models::ruleset::tile::TileImprovement*>>
            improvementsByTechRequired;
        std::unordered_map<std::string, std::vector<const models::ruleset::tile::TileImprovement*>>
            improvementsByUniqueTechParam;

        TechIconsIndex() = default;
        TechIconsIndex(
            std::unordered_map<std::string, std::vector<const models::ruleset::unit::BaseUnit*>>
                enabledUnits,
            std::unordered_map<std::string, std::vector<const models::ruleset::Building*>>
                enabledBuildings,
            std::unordered_map<std::string, std::vector<const models::ruleset::RulesetStatsObject*>>
                obsoletedObjects,
            std::unordered_map<std::string, std::vector<const models::ruleset::tile::TileResource*>>
                resourcesByRevealed,
            std::unordered_map<std::string,
                               std::vector<const models::ruleset::tile::TileImprovement*>>
                improvementsByTechReq,
            std::unordered_map<std::string,
                               std::vector<const models::ruleset::tile::TileImprovement*>>
                improvementsByUniqueParam);
    };

    /**
     * Textual description used in TechPickerScreen and `AlertPopup(AlertType.TechResearched)` -
     * Civilization always known and description tailored to [viewingCiv].
     */
    static std::string getDescription(const models::ruleset::tech::Technology& technology,
                                      const logic::civilization::Civilization& viewingCiv);

    /**
     * Gets icons to display on a `TechButton` - all should also be described in [getDescription].
     *
     * @param iconsIndex Optional precomputed [TechIconsIndex] (see [buildTechIconsIndex]).
     */
    static std::vector<std::shared_ptr<gdx::Actor>> getTechEnabledIcons(
        const models::ruleset::tech::Technology& tech,
        const logic::civilization::Civilization& viewingCiv,
        float techIconSize,
        const TechIconsIndex* iconsIndex = nullptr);

    /**
     * Precomputes, in one pass over the ruleset, which units/buildings/resources/improvements
     * are unlocked or obsoleted by each tech - grouped by tech name for O(1) lookup in
     * [getTechEnabledIcons].
     */
    static TechIconsIndex buildTechIconsIndex(const models::ruleset::Ruleset& ruleset,
                                              const logic::civilization::Civilization& viewingCiv);

    /** Implementation of `ICivilopediaText.getCivilopediaTextLines`. */
    static std::vector<FormattedLineData> getTechnologyCivilopediaTextLines(
        const models::ruleset::tech::Technology& technology,
        const models::ruleset::Ruleset& ruleset);

    /** Registers `TechnologyDescriptions` callbacks into `Technology::RuntimeHooks`. */
    static void registerModelHooks();

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    struct ImprovementAndUnique {
        const models::ruleset::tile::TileImprovement* improvement = nullptr;
        models::ruleset::unique::Unique unique;

        std::string getText() const;
    };

    static std::vector<const models::ruleset::Building*> getEnabledBuildings(
        const std::string& techName,
        const models::ruleset::Ruleset& ruleset,
        const logic::civilization::Civilization* civInfo);

    static std::vector<const models::ruleset::RulesetStatsObject*> getObsoletedObjects(
        const std::string& techName,
        const models::ruleset::Ruleset& ruleset,
        const logic::civilization::Civilization* civInfo);

    static std::shared_ptr<gdx::Actor> getObsoletedIcon(
        const models::ruleset::RulesetStatsObject& obj,
        float techIconSize,
        const RuntimeHooks& hooks);

    static std::vector<const models::ruleset::Building*> getFilteredBuildings(
        const models::ruleset::Ruleset& ruleset,
        const logic::civilization::Civilization* civInfo,
        const std::function<bool(const models::ruleset::Building&)>& predicate);

    static std::vector<const models::ruleset::unit::BaseUnit*> getEnabledUnits(
        const std::string& techName,
        const models::ruleset::Ruleset& ruleset,
        const logic::civilization::Civilization* civInfo);

    static bool isImprovementStatsEnabledByTech(const models::ruleset::unique::Unique& unique,
                                                const std::string& techName);

    static bool isTechConditional(const models::ruleset::unique::Unique& unique);

    static bool isRelatedToTech(const models::ruleset::unique::Unique& unique,
                                const std::string& techName);

    static std::vector<ImprovementAndUnique> getAffectedImprovements(
        const std::string& techName,
        const models::ruleset::Ruleset& ruleset);

    static std::vector<const models::ruleset::IRulesetObject*> getSeeAlsoObjects(
        const models::ruleset::tech::Technology& technology,
        const models::ruleset::Ruleset& ruleset);
};

} // namespace unciv::ui::objectdescriptions
