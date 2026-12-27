#pragma once

#include "gdx/Gdx.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/ui/components/widgets/ExpanderTab.hpp"
#include "unciv/ui/components/widgets/UncivTextField.hpp"
#include "unciv/ui/popups/Popup.hpp"
#include "unciv/ui/popups/ToastPopup.hpp"
#include "unciv/ui/screens/civilopediascreen/CivilopediaCategories.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <atomic>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace unciv::models::ruleset {
class Ruleset;
} // namespace unciv::models::ruleset

namespace unciv::ui::screens::civilopediascreen {

class CivilopediaScreen;
class ICivilopediaText;

/**
 * Searches the Civilopedia for a text fragment, showing matching entries grouped under an
 * expandable "Results" header.
 *
 * Mirrors `com.unciv.ui.screens.civilopediascreen.CivilopediaSearchPopup` 1:1, including
 * diacritic-insensitive matching and the asynchronous search over a worker job.
 */
class CivilopediaSearchPopup : public popups::Popup {
public:
    /** One entry of the "Mod filter" select box. Mirrors `ModSelectEntry`. */
    class ModSelectEntry {
    public:
        std::string key;
        bool translate = false;

        ModSelectEntry() = default;
        explicit ModSelectEntry(std::string keyValue, bool translateValue = false)
            : key(std::move(keyValue)), translate(translateValue) {}

        bool operator==(const ModSelectEntry& other) const {
            return key == other.key && translate == other.translate;
        }
        bool operator!=(const ModSelectEntry& other) const { return !(*this == other); }

        /** Mirrors `override fun toString() = if (translate) key.tr() else key`. */
        std::string toString() const;
    };

    /**
     * @param pediaScreen The owning Civilopedia screen.
     * @param linkAction  Delegate invoked with the `category/entry` link of a chosen result.
     */
    CivilopediaSearchPopup(CivilopediaScreen& pediaScreen,
                           std::function<void(const std::string&)> linkAction);

    ~CivilopediaSearchPopup() override;

    CivilopediaSearchPopup(const CivilopediaSearchPopup&) = delete;
    CivilopediaSearchPopup& operator=(const CivilopediaSearchPopup&) = delete;

    /**
     * Strips diacritical marks so searches like "Orome" match "Orom\u00eb", "Eowyn" match
     * "\u00c9owyn", etc.
     *
     * Replaces precomposed accented Latin characters with their base form, then filters out any
     * remaining combining marks. Uses a static lookup table instead of `java.text.Normalizer`
     * for TeaVM (web build) compatibility.
     */
    static std::string removeDiacritics(const std::string& text);

    /** Mirrors `private fun isSearchRunning() = searchJob?.isActive == true`. */
    bool isSearchRunning() const;

    /** Mirrors `private fun startSearch(text: String)`. */
    void startSearch(const std::string& text);

    /** Ruleset currently used as the search source. */
    const models::ruleset::Ruleset& getRuleset() const { return *ruleset; }

private:
    /** `private inner class ModSelectBox : SelectBox<ModSelectEntry>(BaseScreen.skin)`. */
    class ModSelectBox;

    void searchLoop(utils::CoroutineScope& scope);
    void searchEntry(utils::CoroutineScope& scope, ICivilopediaText& entry);
    void addResult(utils::CoroutineScope& scope, ICivilopediaText& entry);
    void finishSearch();

    /** The `Cell` holding the result expander, resolved by index on demand. */
    gdx::Cell* resultCell();

    /** `ModSelectBox.selectedRuleset()`. */
    models::ruleset::Ruleset& selectedRuleset();

    CivilopediaScreen& pediaScreen;
    std::function<void(const std::string&)> linkAction;
    models::ruleset::Ruleset* ruleset = nullptr;
    std::shared_ptr<components::widgets::UncivTextField> searchText;
    std::shared_ptr<ModSelectBox> modSelect;
    std::shared_ptr<components::widgets::ExpanderTab> resultExpander;
    bool resultExpanderInitialized = false;
    /**
     * Index of the result cell inside the popup's top table. Storing the index instead of a
     * `gdx::Cell*` keeps the reference valid when further cells are appended.
     */
    std::size_t resultCellIndex = 0;
    std::shared_ptr<gdx::TextButton> searchButton;

    /** Keeps the invalid-regex toast alive while it is displayed. */
    std::shared_ptr<popups::ToastPopup> toast;

    /** Cleared on destruction so asynchronous callbacks can bail out safely. */
    std::shared_ptr<std::atomic<bool>> aliveToken_;

    utils::Job searchJob;
    std::function<bool(const std::string&)> checkLine;
};

} // namespace unciv::ui::screens::civilopediascreen
