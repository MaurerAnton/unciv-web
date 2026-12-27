#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/models/skins/SkinStrings.hpp"
#include "unciv/models/translations/CompletionPercentage.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace unciv::ui::components::widgets {

/**
 * Represents a row in the Language picker, used both in `OptionsPopup` and in
 * `LanguagePickerScreen`.
 *
 * Also exposes the companion extension helpers `addLanguageTables` and
 * `addLanguageKeyShortcuts`.
 *
 * Mirrors `com.unciv.ui.components.widgets.LanguageTable` 1:1.
 */
class LanguageTable : public gdx::Table {
public:
    /**
     * Function remapping diacritic character combinations into private-use glyphs
     * (mirrors `DiacriticSupport(enabled = true, CharRange.EMPTY, "", "", "").remapDiacritics`).
     */
    using DiacriticRemapper = std::function<std::string(const std::string&)>;

    /**
     * Runtime hooks decoupling `LanguageTable` from higher-layer UI types (`BaseScreen`,
     * `ImageGetter`, `Fonts`, `DiacriticSupport`, `MarkupRenderer`, `KeyShortcutDispatcher`).
     * Built-in native fallbacks allow standalone execution.
     */
    struct RuntimeHooks {
        /** Mirrors `BaseScreen.skinStrings`. */
        std::function<const models::skins::SkinStrings*()> getSkinStrings;

        /** Mirrors `ImageGetter.imageExists(path)`. */
        std::function<bool(const std::string& path)> imageExists;

        /** Mirrors `ImageGetter.getImage(path)`. */
        std::function<std::shared_ptr<gdx::Image>(const std::string& path)> getImage;

        /** Mirrors `Fonts.getDescenderHeight(fontSize)`. */
        std::function<float(int fontSize)> getDescenderHeight;

        /** Mirrors `DiacriticSupport(enabled = true, CharRange.EMPTY, "", "", "")::remapDiacritics`. */
        std::function<DiacriticRemapper()> createDiacriticRemapper;

        /**
         * Mirrors `MarkupRenderer.render(listOf(FormattedLine(text, link, size = 15)), expectedWidth)`.
         */
        std::function<std::shared_ptr<gdx::Table>(
            const std::string& text, const std::string& link, int size, float expectedWidth)>
            renderDisclaimer;

        /** Mirrors `text.toLabel(color)`. */
        std::function<std::shared_ptr<gdx::Label>(const std::string& text, const gdx::Color& color)>
            createLabel;

        /**
         * Mirrors `actor.keyShortcuts.add(KeyShortcut(KeyboardBinding.None, KeyCharAndCode(letter), 0), action)`.
         */
        std::function<void(gdx::Actor& actor, char letter, std::function<void()> action)>
            addLetterKeyShortcut;
    };

    std::string language;
    models::translations::CompletionPercentage percentComplete;

    ~LanguageTable() override = default;

    /** Updates the row background tint according to whether this language is currently chosen. */
    void update(const std::string& chosenLanguage);

    /**
     * Extension to add the Language disclaimer and sorted `LanguageTable` rows to `targetTable`,
     * used both in `OptionsPopup` and `LanguagePickerScreen`.
     *
     * Mirrors `LanguageTable.Companion.addLanguageTables`.
     */
    static std::vector<std::shared_ptr<LanguageTable>> addLanguageTables(
        gdx::Table& targetTable, float expectedWidth);

    /**
     * Create round-robin letter key handling on `actor` such that repeatedly pressing e.g. 'R'
     * cycles through all languages whose English exonym starts with 'R'.
     *
     * Mirrors `LanguageTable.Companion.addLanguageKeyShortcuts`.
     */
    static void addLanguageKeyShortcuts(
        gdx::Actor& actor,
        const std::vector<std::shared_ptr<LanguageTable>>& languageTables,
        std::function<std::string()> getSelection,
        std::function<void(const std::string&)> action);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    LanguageTable(std::string languageName,
                  models::translations::CompletionPercentage percentCompleteValue,
                  const DiacriticRemapper& diacriticRemapper);

    static const models::skins::SkinStrings& resolveSkinStrings();
    static std::shared_ptr<gdx::Label> makeLabel(const std::string& text,
                                                 const gdx::Color& color = gdx::Color::WHITE);
    static gdx::Color darkenColor(const gdx::Color& color, float amount);

    gdx::Color baseColor_;
    gdx::Color darkBaseColor_;
};

} // namespace unciv::ui::components::widgets
