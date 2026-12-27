#pragma once

#include "gdx/FilesAndNet.hpp"
#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/RulesetName.hpp"
#include "unciv/models/ruleset/RulesetObject.hpp"
#include "unciv/models/ruleset/validation/RulesetErrorList.hpp"
#include "unciv/models/ruleset/validation/UniqueValidator.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset::validation {

/**
 * Class managing ruleset validation.
 *
 * - This base class manages code flow and checks that do not require the ruleset to be complete
 *   (it works on standalone extension mods).
 * - The [BaseRulesetValidator] subclass adds detailed checks that require the Ruleset to be
 *   complete (all references to other objects must resolve).
 * - Instantiation should occur via the [create] factory, which chooses the appropriate subclass.
 * - Individual methods per [RulesetObject] type are virtual, and [BaseRulesetValidator] adds
 *   ruleset-specific checks by overriding them.
 *
 * Mirrors `com.unciv.models.ruleset.validation.RulesetValidator` 1:1.
 */
class RulesetValidator {
public:
    /**
     * Optional runtime callbacks decoupling `RulesetValidator` from higher-layer UI/file
     * singletons (`UncivGame.Current.files`, `ImageGetter`, `FormattedLine`).
     * Built-in faithful implementations run automatically whenever hooks are unset.
     */
    struct RuntimeHooks {
        /** Mirrors `UncivGame.Current.files.getModFolder(modName)`. */
        std::function<std::optional<gdx::FileHandle>(std::string_view modName)> getModFolder;

        /** Mirrors `ImageGetter.imageExists(imageName)`. */
        std::function<bool(std::string_view imageName)> imageExists;

        /** Mirrors `ImageGetter.findExternalImage(imageName) != null`. */
        std::function<bool(std::string_view imageName)> findExternalImage;

        /**
         * Optional override mirroring `FormattedLine.unsupportedReasons(validator)`.
         * When unset, `RulesetValidator` runs a full 1:1 implementation over the JSON entry.
         */
        std::function<std::vector<std::string>(const nlohmann::json& line,
                                               const RulesetValidator& validator)>
            formattedLineUnsupportedReasons;
    };

    /**
     * Factory creating either a [BaseRulesetValidator] (when `ruleset.modOptions.isBaseRuleset`)
     * or a base [RulesetValidator] for extension mods.
     * Mirrors `RulesetValidator.Companion.create`.
     */
    static std::unique_ptr<RulesetValidator> create(const Ruleset& ruleset,
                                                    bool tryFixUnknownUniques = false);

    /**
     * Wires `RulesetValidator` into `Suppression::RuntimeHooks::validateRuleset` and registers
     * `UniqueValidator` hooks while preserving all other registered hooks.
     */
    static void registerRuntimeHooks();

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

    virtual ~RulesetValidator();

    /**
     * Runs all applicable validation passes and returns the collected [RulesetErrorList].
     * Mirrors `RulesetValidator.getErrorList()`.
     */
    RulesetErrorList getErrorList() const;

    /**
     * Checks whether an image name exists in the ruleset's atlas preview cache.
     * Public because `FormattedLine` validation calls this directly.
     * Mirrors `RulesetValidator.uncachedImageExists(name)`.
     */
    bool uncachedImageExists(std::string_view name) const;

    const Ruleset& getRuleset() const noexcept { return ruleset; }

protected:
    explicit RulesetValidator(const Ruleset& ruleset, bool tryFixUnknownUniques = false);

    /** Returns true for [BaseRulesetValidator] instances (`this is BaseRulesetValidator`). */
    virtual bool isBaseRulesetValidator() const noexcept { return false; }

    // RulesetObject-specific virtual handlers
    virtual void addBeliefErrors(RulesetErrorList& lines) const;
    virtual void addBuildingErrors(RulesetErrorList& lines) const;
    virtual void checkBuilding(const Building& building, RulesetErrorList& lines) const;
    virtual void addCityStateTypeErrors(RulesetErrorList& lines) const;
    virtual void addDifficultyErrors(RulesetErrorList& lines) const;
    virtual void addEraErrors(RulesetErrorList& lines) const;
    virtual void addEventErrors(RulesetErrorList& lines) const;
    virtual void addGlobalUniqueErrors(RulesetErrorList& lines) const;
    virtual void addImprovementErrors(RulesetErrorList& lines) const;
    virtual void addModOptionsErrors(RulesetErrorList& lines) const;
    virtual void addNationErrors(RulesetErrorList& lines) const;
    virtual void checkNation(const nation::Nation& nation, RulesetErrorList& lines) const;
    virtual void addPersonalityErrors(RulesetErrorList& lines) const;
    virtual void addPolicyErrors(RulesetErrorList& lines) const;
    virtual void addPromotionErrors(RulesetErrorList& lines) const;
    virtual void checkPromotion(const unit::Promotion& promotion, RulesetErrorList& lines) const;
    virtual void addResourceErrors(RulesetErrorList& lines) const;
    virtual void addRuinsErrors(RulesetErrorList& lines) const;
    virtual void addSpecialistErrors(RulesetErrorList& lines) const;
    virtual void addSpeedErrors(RulesetErrorList& lines) const;
    virtual void addTechErrors(RulesetErrorList& lines) const;
    virtual void addTechColumnErrors(RulesetErrorList& lines) const;
    virtual void addTerrainErrors(RulesetErrorList& lines) const;
    virtual void addUnitErrors(RulesetErrorList& lines) const;
    virtual void checkUnit(const unit::BaseUnit& unit, RulesetErrorList& lines) const;
    virtual void addUnitTypeErrors(RulesetErrorList& lines) const;
    virtual void addUnitNameGroupsErrors(RulesetErrorList& lines) const;
    virtual void addVictoryTypeErrors(RulesetErrorList& lines) const;

    /** General helper filtering [possibleMisspellings] by `uniqueMisspellingThreshold`. */
    std::vector<std::string> getPossibleMisspellings(
        std::string_view originalText,
        const std::vector<std::string>& possibleMisspellings) const;

    const Ruleset& ruleset;
    UniqueValidator uniqueValidator;

private:
    struct SuggestedColors {
        gdx::Color innerColor;
        gdx::Color outerColor;
    };

    struct AtlasPreviewCache {
        gdx::OrderedSet<std::string> regionNames;

        bool imageExists(std::string_view name) const {
            return regionNames.contains(std::string(name));
        }
    };

    RulesetErrorList getErrorListInternal() const;

    void addTranslationNameCollisionWarnings(RulesetErrorList& lines) const;
    bool shouldReportTranslationNameCollision(
        const std::vector<RulesetName>& names,
        const std::unordered_set<std::string>& builtInRulesetNames,
        const std::vector<std::set<std::string>>& knownBenignSourceCollisions) const;
    bool isCollisionWithinSingleBuiltInRuleset(
        const std::vector<std::string>& origins,
        const std::unordered_set<std::string>& builtInRulesetNames) const;
    bool isKnownBenignBuiltInSourceCollision(
        const std::set<std::string>& sourceTypes,
        const std::vector<std::string>& origins,
        const std::unordered_set<std::string>& builtInRulesetNames,
        const std::vector<std::set<std::string>>& knownBenignSourceCollisions) const;

    void addEmptyNamesErrors(RulesetErrorList& lines) const;

    static double getRelativeLuminance(const gdx::Color& color);
    static double getContrastRatio(const gdx::Color& color1, const gdx::Color& color2);

    void checkContrasts(const gdx::Color& innerColor,
                        const gdx::Color& outerColor,
                        const RulesetObject& obj,
                        RulesetErrorList& lines) const;
    SuggestedColors getSuggestedColors(const gdx::Color& innerColor,
                                       const gdx::Color& outerColor) const;

    void initTextureNamesCache(RulesetErrorList& lines) const;
    void loadAtlasPreviewSingleRuleset(const Ruleset& targetRuleset,
                                       RulesetErrorList& lines,
                                       AtlasPreviewCache& out) const;
    void loadAtlasPreviewComplexRuleset(const Ruleset& targetRuleset,
                                        RulesetErrorList& lines,
                                        AtlasPreviewCache& out) const;
    void logMissingAtlas(const std::string& atlasName,
                         const Ruleset& targetRuleset,
                         RulesetErrorList& lines) const;

    void checkFileNames(RulesetErrorList& lines) const;
    void checkMisspelledFolders(const gdx::FileHandle& folder, RulesetErrorList& lines) const;
    void checkMisplacedJsonFiles(const gdx::FileHandle& folder, RulesetErrorList& lines) const;
    void checkImagesFolders(const gdx::FileHandle& folder, RulesetErrorList& lines) const;
    void checkUnknownJsonFilenames(const gdx::FileHandle& folder, RulesetErrorList& lines) const;
    void warnSplitAtlasesPerformanceDegradation(const gdx::FileHandle& folder,
                                                RulesetErrorList& lines) const;

    void checkTilesetSanity(RulesetErrorList& lines) const;
    gdx::OrderedSet<std::string> getTilesetNamesFromAtlases() const;

    void checkCivilopediaText(RulesetErrorList& lines) const;
    std::vector<std::string> getFormattedLineUnsupportedReasons(const nlohmann::json& line) const;
    void checkFreeBuildingPossibleRecursions(RulesetErrorList& lines) const;

    bool tryFixUnknownUniques_ = false;
    bool reportRulesetSpecificErrors_ = false;
    mutable std::optional<AtlasPreviewCache> textureNamesCache_;
};

} // namespace unciv::models::ruleset::validation
