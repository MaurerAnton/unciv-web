#pragma once

#include "gdx/FilesAndNet.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/models/translations/CompletionPercentage.hpp"
#include "unciv/models/translations/TranslationEntry.hpp"

#include <cstddef>
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::translations {

/**
 * This collection holds all translations for the game.
 *
 * The collection may be instantiated loading any number of languages, but normally it contains
 * either one (player-selected) language or all of them for the translation file writer.
 *
 * Translatables have two forms: normal or containing placeholders (delimited by square brackets).
 * Translation requests can have a third form: containing {subsentences} - these are split into
 * their components and passed individually back into the translator, therefore they need no entry
 * in this collection.
 *
 * - keys: The key is a copy of the translatable string in the normal case. For the placeholder
 *         case, the key is modified with placeholders reduced to empty [] pairs.
 * - values: Each a TranslationEntry containing the original translatable and 0..n translations.
 * - percentCompleteOfLanguages: Completion percentage for each language, read from
 *         "completionPercentages.properties".
 *
 * Mirrors com.unciv.models.translations.Translations 1:1.
 */
class Translations : public gdx::OrderedMap<std::string, TranslationEntry> {
public:
    using Base = gdx::OrderedMap<std::string, TranslationEntry>;
    using ModFoldersProvider = std::function<std::vector<gdx::FileHandle>()>;

    /** Optional integration hooks for UI DiacriticSupport (default built-in fallback is provided). */
    struct DiacriticHooks {
        using RemapFn = std::function<std::string(const std::string&)>;
        std::function<void()> reset;
        std::function<RemapFn(const gdx::OrderedMap<std::string, std::string>&)> createRemapper;
        std::function<void()> freeTranslationData;
    };

    static constexpr std::string_view ENGLISH = "English";
    static constexpr std::string_view conditionalOrderingKey = "ConditionalsOrder";
    static constexpr std::string_view defaultConditionalOrderingString =
        "<with a garrison> <for [mapUnitFilter] units> <when above [amount] HP> "
        "<when below [amount] HP> <vs cities> <vs [mapUnitFilter] units> "
        "<when fighting in [tileFilter] tiles> <when attacking> <when defending> "
        "<when at war> <when not at war> <while the empire is happy> <during a Golden Age> "
        "<during the [era]> <starting from the [era]> <before the [era]> "
        "<with [techOrPolicy]> <without [techOrPolicy]>";
    static constexpr std::string_view conditionalPlacementKey = "ConditionalsPlacement";
    static constexpr std::string_view shouldCapitalizeKey = "StartWithCapitalLetter";
    static constexpr std::string_view effectBeforeCauseKey = "EffectBeforeCause";

    /**
     * Completion percentage for each language.
     * Pre-populated with English = COMPLETE so the language screen works even if loading fails.
     */
    std::unordered_map<std::string, CompletionPercentage> percentCompleteOfLanguages;

    /** Per-mod translation tables keyed by mod folder name. */
    std::unordered_map<std::string, std::shared_ptr<Translations>> modsWithTranslations;

    /** Used by tr() whenever GameInfo is not initialized (allowing NewGameScreen to use mod translations). */
    gdx::OrderedSet<std::string> translationActiveMods;

    Translations();
    Translations(const Translations& other);
    Translations& operator=(const Translations& other);
    Translations(Translations&& other) noexcept = default;
    Translations& operator=(Translations&& other) noexcept = default;
    ~Translations() = default;

    /** Active global Translations instance (mirrors UncivGame.Current.translations). */
    static Translations& current();
    static void setCurrent(Translations* instance);

    /** Integration hooks for mod folder discovery (e.g., RulesetCache) and DiacriticSupport. */
    static void setModFoldersProvider(ModFoldersProvider provider);
    static void setDiacriticHooks(DiacriticHooks hooks);
    static void clearDiacriticHooks();

    bool containsKey(const std::string& key) const { return contains(key); }
    bool isEmpty() const { return empty(); }
    bool isNotEmpty() const { return !empty(); }

    /** Direct map entry lookup by translation hash key. */
    TranslationEntry* get(const std::string& key) { return getPtr(key); }
    const TranslationEntry* get(const std::string& key) const { return getPtr(key); }

    /**
     * Searches for the translation entry of `text` for `language`, checking active mods first
     * and falling back to this base translation table.
     *
     * @return pointer to the matching TranslationEntry, or nullptr when unavailable.
     */
    const TranslationEntry* get(const std::string& text,
                                const std::string& language,
                                const std::unordered_set<std::string>& activeMods = {}) const;

    template <typename ModSet>
        requires(std::is_same_v<std::decay_t<ModSet>, gdx::OrderedSet<std::string>> ||
                 std::is_same_v<std::decay_t<ModSet>, std::set<std::string>> ||
                 std::is_same_v<std::decay_t<ModSet>, const gdx::OrderedSet<std::string>*> ||
                 std::is_same_v<std::decay_t<ModSet>, gdx::OrderedSet<std::string>*> ||
                 std::is_same_v<std::decay_t<ModSet>, const std::unordered_set<std::string>*> ||
                 std::is_same_v<std::decay_t<ModSet>, std::unordered_set<std::string>*> ||
                 std::is_same_v<std::decay_t<ModSet>, std::nullptr_t>)
    const TranslationEntry* get(const std::string& text,
                                const std::string& language,
                                const ModSet& activeMods) const {
        using Decayed = std::decay_t<ModSet>;
        if constexpr (std::is_same_v<Decayed, std::nullptr_t>) {
            return getPtr(text);
        } else if constexpr (std::is_pointer_v<Decayed>) {
            if (activeMods != nullptr) {
                for (const std::string& activeMod : *activeMods) {
                    if (const TranslationEntry* modEntry = findInMod(activeMod, text, language)) {
                        return modEntry;
                    }
                }
            }
            return getPtr(text);
        } else {
            for (const std::string& activeMod : activeMods) {
                if (const TranslationEntry* modEntry = findInMod(activeMod, text, language)) {
                    return modEntry;
                }
            }
            return getPtr(text);
        }
    }

    /**
     * Returns a specific translation, or the original `text` if no translation for `language` exists.
     */
    std::string getText(const std::string& text,
                        const std::string& language,
                        const std::unordered_set<std::string>& activeMods = {}) const;

    template <typename ModSet>
        requires(std::is_same_v<std::decay_t<ModSet>, gdx::OrderedSet<std::string>> ||
                 std::is_same_v<std::decay_t<ModSet>, std::set<std::string>> ||
                 std::is_same_v<std::decay_t<ModSet>, const gdx::OrderedSet<std::string>*> ||
                 std::is_same_v<std::decay_t<ModSet>, gdx::OrderedSet<std::string>*> ||
                 std::is_same_v<std::decay_t<ModSet>, const std::unordered_set<std::string>*> ||
                 std::is_same_v<std::decay_t<ModSet>, std::unordered_set<std::string>*> ||
                 std::is_same_v<std::decay_t<ModSet>, std::nullptr_t>)
    std::string getText(const std::string& text,
                        const std::string& language,
                        const ModSet& activeMods) const {
        return getText(text, language, activeMods, text);
    }

    /**
     * Returns a specific translation, or `defaultValue` if no translation for `language` exists.
     */
    std::string getText(const std::string& text,
                        const std::string& language,
                        const std::unordered_set<std::string>& activeMods,
                        const std::string& defaultValue) const;

    template <typename ModSet>
        requires(std::is_same_v<std::decay_t<ModSet>, gdx::OrderedSet<std::string>> ||
                 std::is_same_v<std::decay_t<ModSet>, std::set<std::string>> ||
                 std::is_same_v<std::decay_t<ModSet>, const gdx::OrderedSet<std::string>*> ||
                 std::is_same_v<std::decay_t<ModSet>, gdx::OrderedSet<std::string>*> ||
                 std::is_same_v<std::decay_t<ModSet>, const std::unordered_set<std::string>*> ||
                 std::is_same_v<std::decay_t<ModSet>, std::unordered_set<std::string>*> ||
                 std::is_same_v<std::decay_t<ModSet>, std::nullptr_t>)
    std::string getText(const std::string& text,
                        const std::string& language,
                        const ModSet& activeMods,
                        const std::string& defaultValue) const {
        const TranslationEntry* entry = get(text, language, activeMods);
        if (entry != nullptr) {
            if (const std::string* translated = entry->getPtr(language)) {
                return *translated;
            }
        }
        return defaultValue;
    }

    /**
     * Returns all distinct languages present in this translation table.
     * Note: No guaranteed locale ordering; remap to LocaleCode order if needed.
     */
    std::vector<std::string> getLanguages() const;

    /** Convenience set view of all distinct languages present in this table. */
    std::unordered_set<std::string> getLanguageSet() const;

    /**
     * Populates entries for `language` from a map of raw translatable key -> translated value.
     * Reduces placeholder keys containing '[' (and without '<') via getPlaceholderText().
     */
    void createTranslations(const std::string& language,
                            const gdx::OrderedMap<std::string, std::string>& languageTranslations,
                            bool noDiacritics = false);

    void createTranslations(const std::string& language,
                            const std::unordered_map<std::string, std::string>& languageTranslations,
                            bool noDiacritics = false);

    /** Reads translations for the currently configured language (including all installed mods). */
    void tryReadTranslationForCurrentLanguage();

    /**
     * Reads all translations for a specific language, including all installed mods.
     * Vanilla translations go into this instance, mod translations into `modsWithTranslations`.
     */
    void tryReadTranslationForLanguage(const std::string& language, bool noDiacritics = false);

    /**
     * Ensures all supported languages with existing translation files are loaded with
     * `noDiacritics = true`. Used by TranslationFileWriter and tests.
     */
    void readAllLanguagesTranslation();

    /** Loads completionPercentages.properties into `percentCompleteOfLanguages`. */
    void loadPercentageCompleteOfLanguages();

    std::string getConditionalOrder(const std::string& language) const;
    bool placeConditionalsAfterUnique(const std::string& language) const;

    /**
     * Returns the equivalent of a space in the given language.
     * Defaults to a single space `" "` if no translation is provided.
     */
    std::string getSpaceEquivalent(const std::string& language) const;

    bool shouldCapitalize(const std::string& language) const;
    bool triggerNotificationEffectBeforeCause(const std::string& language) const;

    nlohmann::json toJson() const;
    static Translations fromJson(const nlohmann::json& j);

private:
    const TranslationEntry* findInMod(const std::string& modName,
                                      const std::string& text,
                                      const std::string& language) const;
    std::vector<std::string> getLanguagesWithTranslationFile() const;
    static std::vector<gdx::FileHandle> getModFolders();
};

void to_json(nlohmann::json& j, const Translations& translations);
void from_json(const nlohmann::json& j, Translations& translations);

} // namespace unciv::models::translations
