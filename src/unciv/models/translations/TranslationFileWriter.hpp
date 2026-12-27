#pragma once

#include "gdx/FilesAndNet.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/metadata/BaseRuleset.hpp"
#include "unciv/models/translations/CompletionPercentage.hpp"

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::translations {

/**
 * Generates and updates `.properties` language files, `completionPercentages.properties`,
 * and Android Fastlane store metadata files from template files, gameplay enums, and
 * ruleset JSON definitions.
 *
 * Mirrors `com.unciv.models.translations.TranslationFileWriter` 1:1.
 * Scans ruleset JSONs directly via `unciv::json::json()` / `nlohmann::json` and exposes
 * optional runtime hooks so higher-layer Ruleset/Unique/UI registries can supply live
 * metadata without creating circular dependencies.
 */
class TranslationFileWriter {
public:
    static constexpr std::string_view SPECIAL_NEW_LINE_CODE = "# This is an empty line ";
    static constexpr std::string_view LANGUAGE_FILE_DIR = "jsons/translations/";
    static constexpr std::string_view LANGUAGE_FILE_SUFFIX = ".properties";
    static constexpr std::string_view BACKUP_FILE_SUFFIX = ".properties.bak";
    static constexpr std::string_view SHORT_DESCRIPTION_KEY = "Fastlane_short_description";
    static constexpr std::string_view SHORT_DESCRIPTION_FILE = "short_description.txt";
    static constexpr std::string_view FULL_DESCRIPTION_KEY = "Fastlane_full_description";
    static constexpr std::string_view FULL_DESCRIPTION_FILE = "full_description.txt";
    // Current dir on desktop should be assets, so use two '..' to reach project root.
    static constexpr std::string_view FASTLANE_PATH = "../../fastlane/metadata/android/";

    // Empirical preallocation factors mirrored from upstream TranslationFileWriter.
    /** Ratio of all raw lines (including comments and duplicates) to actual translation keys. */
    static constexpr double EMPIRIC_LINES_TO_KEYS_FACTOR = 1.86;
    /** Ratio of deduplicated parsed lines (including comments) to actual translation keys. */
    static constexpr double EMPIRIC_PARSED_TO_KEYS_FACTOR = 1.29;

    /** Group of static translatable values belonging to one `UniqueParameterType`. */
    struct ParameterTypeGroup {
        std::string displayName;
        std::vector<std::string> strings;
    };

    /** Group of UI translatable texts belonging to one `Demand` enum entry. */
    struct DemandTranslationGroup {
        std::string name;
        std::vector<std::string> uiTexts;
    };

    /**
     * Structured analysis of a single Unique string (optional runtime hook result mirroring
     * `Unique`, `UniqueType`, `DeprecatedUniqueType`, and `UniqueParameterType`).
     */
    struct UniqueAnalysis {
        bool isHiddenToUsers = false;
        bool isComment = false;
        /** When set, the numbered translatable template from `UniqueType` or `DeprecatedUniqueType`. */
        std::optional<std::string> typedTranslatable;
        /** Additional raw parameter values to offer translators (Unknown / Comment param types). */
        std::vector<std::string> extraTranslatableParams;
        /** Guessed parameter names for untyped uniques (one per placeholder in `params`). */
        std::vector<std::string> guessedParameterNames;
        /** Parallel flags indicating which guessed parameters are translatable (`Unknown`/`Comment`). */
        std::vector<bool> guessedParamIsTranslatable;
    };

    using FileFilter = std::function<bool(const gdx::FileHandle&)>;
    using LocalFileProvider = std::function<gdx::FileHandle(const std::string& path)>;
    using ModFolderProvider = std::function<gdx::FileHandle(const std::string& modName)>;
    using UniqueTypesProvider = std::function<std::vector<std::string>()>;
    using UniqueParameterTypesProvider = std::function<std::vector<ParameterTypeGroup>()>;
    using UniqueAnalyzer = std::function<std::optional<UniqueAnalysis>(
        const std::string& uniqueText, const std::string& rulesetName)>;
    using StringListProvider = std::function<std::vector<std::string>()>;
    using DemandsProvider = std::function<std::vector<DemandTranslationGroup>()>;

    /**
     * Scans one folder for known Unciv ruleset JSON files and produces insertion-ordered
     * sections (`filename -> OrderedSet<translatable line>`).
     *
     * Mirrors `TranslationFileWriter.GenerateStringsFromJSONs` 1:1.
     */
    class GenerateStringsFromJSONs : public gdx::OrderedMap<std::string, gdx::OrderedSet<std::string>> {
    public:
        explicit GenerateStringsFromJSONs(metadata::BaseRuleset baseRuleset);
        explicit GenerateStringsFromJSONs(const gdx::FileHandle& jsonsFolder,
                                          FileFilter fileFilter = defaultFileFilter);
        GenerateStringsFromJSONs(std::string rulesetName,
                                 const gdx::FileHandle& jsonsFolder,
                                 FileFilter fileFilter = defaultFileFilter);

        void submitString(std::string_view str);
        void submitPretranslatableString(std::string_view str);
        void submitUnique(std::string_view uniqueText);

        static const std::unordered_set<std::string>& untranslatableFieldSet();
        static const std::unordered_set<std::string>& preTranslatableFieldSet();
        static const std::unordered_set<std::string>& translatableEnumsSet();
        static const std::unordered_set<std::string>& fieldsToProcessParameters();

        /** Returns the canonical element class name for a known Unciv JSON stem, or nullopt if unknown. */
        static std::optional<std::string> getClassNameForJsonFile(std::string_view fileNameWithoutExt);

    private:
        struct JsonRulesetIndex {
            std::unordered_set<std::string> units;
            std::unordered_set<std::string> unitTypes;
            std::unordered_set<std::string> buildings;
            std::unordered_set<std::string> tileImprovements;
            std::unordered_set<std::string> tileResources;
            std::unordered_set<std::string> technologies;
            std::unordered_set<std::string> unitPromotions;
            std::unordered_set<std::string> terrains;
            std::unordered_set<std::string> eras;
            std::unordered_set<std::string> policies;
            std::unordered_set<std::string> nations;
            std::unordered_set<std::string> specialists;
            std::unordered_set<std::string> filteringUniquesBuildings;
            std::unordered_set<std::string> filteringUniquesImprovements;
            std::unordered_set<std::string> filteringUniquesTerrains;
            std::unordered_set<std::string> filteringUniquesResources;
            std::unordered_set<std::string> filteringUniquesUnitTypes;
        };

        void runScan(const gdx::FileHandle& jsonsFolder, const FileFilter& fileFilter);
        void buildRulesetIndex(const gdx::FileHandle& jsonsFolder);
        void addNewLine();
        void serializeElement(const nlohmann::json& element, const std::string& className);
        void submitCollectionItem(const nlohmann::json& item,
                                  const std::string& itemClassName,
                                  bool isPreTranslatable,
                                  bool isParameterized);
        std::string guessParameterTypeName(const std::string& parameter) const;

        static bool isFieldTranslatable(const std::string& className,
                                        const std::string& fieldName,
                                        const nlohmann::json& fieldValue);
        static bool isFieldPreTranslatable(const std::string& className,
                                           const std::string& fieldName);
        static bool isFieldParameterized(const std::string& className,
                                         const std::string& fieldName);
        static bool containsPotentiallyQualifiedName(const std::unordered_set<std::string>& set,
                                                     const std::string& className,
                                                     const std::string& fieldName);
        static std::string childClassNameForField(const std::string& parentClassName,
                                                  const std::string& fieldName);
        static bool isExcludedNonTranslatableJsonField(const std::string& className,
                                                       const std::string& fieldName);

        std::string rulesetName_;
        JsonRulesetIndex rulesetIndex_;
        gdx::OrderedSet<std::string>* currentResultStrings_ = nullptr;
        int uniqueIndexOfNewLine_ = 0;
    };

    /**
     * Generates updated translation files for base rulesets and/or selected mods, writes
     * `completionPercentages.properties`, and updates Fastlane descriptions/changelog.
     *
     * Mirrors `TranslationFileWriter.writeNewTranslationFiles(modSelection, backup)`.
     */
    static std::string writeNewTranslationFiles(const std::string& modSelection, bool backup);

    /**
     * Writes new language files for BaseRuleset or a single Mod — only for each language
     * already present in `translations`.
     *
     * Mirrors `TranslationFileWriter.generateTranslationFiles`.
     */
    static std::unordered_map<std::string, CompletionPercentage> generateTranslationFiles(
        const Translations& translations,
        const std::optional<gdx::FileHandle>& modFolder = std::nullopt,
        const Translations* baseTranslations = nullptr,
        bool backup = false);

    /** Counts total non-empty-marker strings generated from `jsons/Civ V - Vanilla`. */
    static int getGeneratedStringsSize();

    /** Default `.json` (case-insensitive) filter matching `defaultFileFilter`. */
    static bool defaultFileFilter(const gdx::FileHandle& file);

    /**
     * Replaces duplicate placeholder names (e.g. `[amount] [amount]`) with numbered names
     * (`[amount] [amount2]`), mirroring `UniqueType.getTranslatable()` / `DeprecatedUniqueType.getTranslatable()`.
     */
    static std::string makeNumberedTranslatable(std::string_view uniqueText);

    /**
     * Fixes `translationValue` when exactly one placeholder name differs from `translationKey`.
     */
    static std::string autocorrectSingleParamMismatch(const std::string& translationKey,
                                                      const std::string& translationValue);

    /**
     * Writes Fastlane `short_description.txt`, `full_description.txt`, and changelog entry.
     */
    static std::string writeTranslatedFastlaneFiles(const Translations& translations);

    // Optional runtime integration hooks (built-in complete defaults are active when unset).
    static void setLocalFileProvider(LocalFileProvider provider);
    static void setModFolderProvider(ModFolderProvider provider);
    static void setUniqueTypesProvider(UniqueTypesProvider provider);
    static void setUniqueParameterTypesProvider(UniqueParameterTypesProvider provider);
    static void setUniqueAnalyzer(UniqueAnalyzer analyzer);
    static void setCountablesProvider(StringListProvider provider);
    static void setSpyActionsProvider(StringListProvider provider);
    static void setDiplomaticModifiersProvider(StringListProvider provider);
    static void setDemandsProvider(DemandsProvider provider);
    static void setPersonalityValuesProvider(StringListProvider provider);
    static void setKeyboardBindingsProvider(StringListProvider provider);
    static void resetHooks();

private:
    struct ParsedLine {
        std::string raw;
        bool isTranslatable = false;
        std::string translationKey;
        std::string hashMapKey;
        std::string defaultValue;
    };

    struct LineResolution {
        std::string value;
        bool isTranslated = false;
        bool countsTowardTotal = true;
    };

    static std::string jsonFolderName(metadata::BaseRuleset baseRuleset);
    static gdx::FileHandle jsonFolder(metadata::BaseRuleset baseRuleset);
    static gdx::FileHandle getLocalFile(const std::string& fileLocation);
    static gdx::FileHandle getModFolder(const std::string& modName);
    static gdx::FileHandle getFileHandle(const std::optional<gdx::FileHandle>& modFolder,
                                         const std::string& fileLocation);

    static void collectTemplateLines(std::vector<std::string>& linesToTranslate);
    static void collectUniqueSystemLines(std::vector<std::string>& linesToTranslate);
    static void collectGameplayDataLines(std::vector<std::string>& linesToTranslate);
    static gdx::OrderedMap<std::string, gdx::OrderedSet<std::string>> collectBaseGameJsonStrings();
    static void appendGeneratedStringsSections(
        std::vector<std::string>& linesToTranslate,
        const gdx::OrderedMap<std::string, gdx::OrderedSet<std::string>>& fileNameToGeneratedStrings);

    static std::string unEscapeNewLines(std::string_view str);
    static std::string escapeNewLines(std::string_view str);
    static std::string collapseExcessNewlines(std::string_view str);

    static std::vector<ParsedLine> parseLines(const std::vector<std::string>& linesToTranslate);
    static std::optional<LineResolution> resolveLine(const ParsedLine& parsedLine,
                                                     const std::string& language,
                                                     const Translations& translations,
                                                     const Translations* baseTranslations);
    static int countTranslatableLines(const std::vector<ParsedLine>& parsedLines,
                                      const std::string& referenceLanguage,
                                      const Translations& translations,
                                      const Translations* baseTranslations);
    static int writeLanguageFile(const std::string& language,
                                 const std::vector<ParsedLine>& parsedLines,
                                 const Translations& translations,
                                 const Translations* baseTranslations,
                                 const std::optional<gdx::FileHandle>& modFolder,
                                 bool backup);
    static void appendUnusedOldTranslations(std::string& stringBuilder,
                                            const gdx::FileHandle& file,
                                            const std::unordered_set<std::string>& keysToPreserve);
    static void appendTranslation(std::string& stringBuilder,
                                  const std::string& key,
                                  const std::string& value,
                                  bool isTranslated);
    static void writeLanguagePercentages(
        const std::unordered_map<std::string, CompletionPercentage>& percentages,
        const std::optional<gdx::FileHandle>& modFolder = std::nullopt);

    static void addNumberedParameter(std::vector<std::string>& params, const std::string& name);

    static void writeFastlaneFiles(std::string_view fileName,
                                   const TranslationEntry* translationEntry,
                                   bool endWithNewline);
    static void updateFastlaneChangelog();
};

} // namespace unciv::models::translations
