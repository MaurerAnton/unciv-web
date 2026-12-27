#pragma once

#include "gdx/Gdx.hpp"
#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"
#include "gdx/Math.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/Constants.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"
#include "unciv/ui/components/widgets/IconCircleButton.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/civilopediascreen/CivilopediaCategories.hpp"
#include "unciv/ui/screens/civilopediascreen/CivilopediaHistory.hpp"
#include "unciv/ui/screens/civilopediascreen/ICivilopediaText.hpp"

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace unciv::ui::screens::civilopediascreen {

class CivilopediaSearchPopup;
class CivilopediaHistoryMenu;

/**
 * Minimal `SplitPane` widget mirroring the LibGDX behavior the Civilopedia needs: two children
 * laid out along one axis with a settable split amount and a divider gap.
 *
 * `com.badlogic.gdx.scenes.scene2d.ui.SplitPane` is not part of the translated runtime, so this
 * local port keeps `CivilopediaScreen` self-contained.
 */
class CivilopediaSplitPane : public gdx::WidgetGroup {
public:
    CivilopediaSplitPane(std::shared_ptr<gdx::Actor> first,
                         std::shared_ptr<gdx::Actor> second,
                         bool vertical);

    ~CivilopediaSplitPane() override = default;

    /** Mirrors `SplitPane.splitAmount` (0..1); the first widget gets this share of the space. */
    float getSplitAmount() const noexcept { return splitAmount_; }
    void setSplitAmount(float value);

    bool isVertical() const noexcept { return vertical_; }

    float getPrefWidth() const override;
    float getPrefHeight() const override;
    void layout() override;

    const std::shared_ptr<gdx::Actor>& getFirstWidget() const noexcept { return first_; }
    const std::shared_ptr<gdx::Actor>& getSecondWidget() const noexcept { return second_; }

    /** Height (vertical) or width (horizontal) reserved for the divider. */
    static constexpr float dividerThickness = 4.0f;

private:
    std::shared_ptr<gdx::Actor> first_;
    std::shared_ptr<gdx::Actor> second_;
    bool vertical_ = true;
    float splitAmount_ = 0.5f;
};

/**
 * Screen displaying the Civilopedia.
 *
 * Mirrors `com.unciv.ui.screens.civilopediascreen.CivilopediaScreen : BaseScreen(),
 * RecreateOnResize` 1:1.
 */
class CivilopediaScreen : public basescreen::BaseScreen, public basescreen::RecreateOnResize {
public:
    /** Ruleset to display items from (`val ruleset: Ruleset`). */
    models::ruleset::Ruleset ruleset;

    /**
     * Container collecting data per Civilopedia entry. Mirrors `CivilopediaEntry`.
     *
     * - `name`       From the ruleset object's `INamed.name`.
     * - `image`      Icon for the button.
     * - `flavour`    Original `ICivilopediaText` reference allowing to render its content.
     * - `sortBy`     Optional, enables overriding alphabetical order (`getSortGroup`).
     * - `subCategory` Optional, enables grouping with sub-category labels (`getSubCategory`).
     */
    class CivilopediaEntry {
    public:
        std::string name;
        std::shared_ptr<gdx::Actor> image;
        std::shared_ptr<ICivilopediaText> flavour;
        int sortBy = 0;
        std::optional<std::string> subCategory;

        CivilopediaEntry() = default;
        CivilopediaEntry(std::string nameValue,
                         std::shared_ptr<gdx::Actor> imageValue,
                         std::shared_ptr<ICivilopediaText> flavourValue,
                         int sortByValue,
                         std::optional<std::string> subCategoryValue);

        CivilopediaEntry(const models::ruleset::Ruleset& rulesetValue,
                         std::shared_ptr<ICivilopediaText> item,
                         CivilopediaCategories category,
                         float imageSize);
    };

    /** Mirrors `private class CategoryButtonInfo(val button: Button, val x: Float, val width: Float)`. */
    class CategoryButtonInfo {
    public:
        std::shared_ptr<gdx::Button> button;
        float x = 0.0f;
        float width = 0.0f;

        CategoryButtonInfo() = default;
        CategoryButtonInfo(std::shared_ptr<gdx::Button> buttonValue, float xValue, float widthValue)
            : button(std::move(buttonValue)), x(xValue), width(widthValue) {}
    };

    /** Insertion-ordered map with index access. Mirrors `private class IndexedMap<K, V>`. */
    template <typename K, typename V>
    class IndexedMap {
    public:
        IndexedMap() = default;

        explicit IndexedMap(const std::vector<std::pair<K, V>>& source) {
            for (const auto& item : source) {
                insertOrAssign(item.first, item.second);
            }
        }

        void insertOrAssign(const K& key, V value) {
            const auto it = indexByKey_.find(key);
            if (it != indexByKey_.end()) {
                valueList_[it->second] = std::move(value);
                return;
            }
            keys_.push_back(key);
            indexByKey_[key] = valueList_.size();
            valueList_.push_back(std::move(value));
        }

        V& valueAt(int index) { return valueList_.at(static_cast<std::size_t>(index)); }
        const V& valueAt(int index) const { return valueList_.at(static_cast<std::size_t>(index)); }

        int indexOfKey(const K& key) const {
            const auto it = indexByKey_.find(key);
            return it == indexByKey_.end() ? -1 : static_cast<int>(it->second);
        }

        bool containsKey(const K& key) const { return indexByKey_.find(key) != indexByKey_.end(); }

        const V* get(const K& key) const {
            const auto it = indexByKey_.find(key);
            return it == indexByKey_.end() ? nullptr : &valueList_[it->second];
        }
        V* get(const K& key) {
            const auto it = indexByKey_.find(key);
            return it == indexByKey_.end() ? nullptr : &valueList_[it->second];
        }

        /** Mirrors `keys.firstOrNull()`. */
        std::optional<K> firstKey() const {
            if (keys_.empty()) return std::nullopt;
            return keys_.front();
        }

        const std::vector<K>& keys() const noexcept { return keys_; }
        const std::vector<V>& values() const noexcept { return valueList_; }
        std::size_t size() const noexcept { return valueList_.size(); }
        bool isEmpty() const noexcept { return valueList_.empty(); }

    private:
        std::vector<K> keys_;
        std::vector<V> valueList_;
        std::unordered_map<K, std::size_t> indexByKey_;
    };

    /**
     * @param rulesetValue Ruleset to display items from.
     * @param category     Category key to select.
     * @param link         Alternate selector to select category and/or entry. Can have the form
     *                     `category/entry` overriding the `category` parameter, or just `entry`
     *                     to complement it.
     */
    explicit CivilopediaScreen(const models::ruleset::Ruleset& rulesetValue,
                               CivilopediaCategories category = CivilopediaCategories::Tutorial,
                               const std::string& link = "");

    ~CivilopediaScreen() override;

    CivilopediaScreen(const CivilopediaScreen&) = delete;
    CivilopediaScreen& operator=(const CivilopediaScreen&) = delete;

    /**
     * Shared-ownership factory mirroring the public Kotlin constructor.
     * Prefer this over `std::make_shared` when the caller needs a `shared_ptr` immediately.
     */
    static std::shared_ptr<CivilopediaScreen> create(
        const models::ruleset::Ruleset& rulesetValue,
        CivilopediaCategories category = CivilopediaCategories::Tutorial,
        const std::string& link = "");

    /**
     * Screen factory usable as `BaseScreen::RuntimeHooks::createCivilopediaScreen`
     * (mirrors `CivilopediaScreen(ruleset, link = link)`).
     */
    static std::shared_ptr<basescreen::BaseScreen> createForRuleset(
        const models::ruleset::Ruleset& rulesetValue,
        const std::string& link);

    /** Mirrors `override fun recreate(): BaseScreen`. */
    std::shared_ptr<basescreen::BaseScreen> recreate() override;

    // --- Accessors mirroring the private Kotlin state (used by `CivilopediaSearchPopup`) ---

    const std::shared_ptr<gdx::ScrollPane>& getButtonTableScroll() const noexcept {
        return buttonTableScroll;
    }
    const std::shared_ptr<gdx::Table>& getEntrySelectTable() const noexcept {
        return entrySelectTable;
    }
    const std::shared_ptr<gdx::ScrollPane>& getEntrySelectScroll() const noexcept {
        return entrySelectScroll;
    }
    const std::shared_ptr<gdx::Table>& getFlavourTable() const noexcept { return flavourTable; }
    const std::shared_ptr<gdx::ScrollPane>& getFlavourScroll() const noexcept {
        return flavourScroll;
    }
    CivilopediaCategories getCurrentCategory() const noexcept { return currentCategory; }
    const std::string& getCurrentEntry() const;
    const IndexedMap<std::string, CivilopediaEntry>& getEntryIndex() const noexcept {
        return entryIndex;
    }

    /** Lazily constructed search popup (`private val searchPopup by lazy`). */
    CivilopediaSearchPopup& getSearchPopup();

    /** Public navigation entry point used by the search popup (`navigateToLink`). */
    void navigateToLink(const std::string& link);

    /**
     * Test whether to show Religion-specific items, does not require a game to be running.
     * - Do not make public in user code - use `IHasUniques.isHiddenFromCivilopedia` if possible!
     */
    static bool showReligionInCivilopedia(const models::ruleset::Ruleset* rulesetValue = nullptr);

protected:
    /**
     * Primary constructor mirroring the private Kotlin constructor.
     * @param historyEntry Navigates to that entry without adding to the history.
     */
    CivilopediaScreen(const models::ruleset::Ruleset& rulesetValue,
                      std::optional<CivilopediaHistory::Entry> historyEntry);

private:
    void initialize();

    /** `categoryToEntries[category]`, or `nullptr` when the category is absent. */
    const std::vector<CivilopediaEntry>* findCategoryEntries(CivilopediaCategories category) const;

    bool isValidHistoryEntry(const CivilopediaHistory::Entry& entry) const;
    void updateNavigationState();

    bool navigateToHistoryEntry(const std::optional<CivilopediaHistory::Entry>& historyEntry);
    void navigateToDefault(CivilopediaCategories category, const std::string& link);
    std::string chooseDefaultTutorial();

    bool navigateTo(CivilopediaCategories category,
                    const std::string& entryName,
                    float scrollY,
                    bool updateHistory);

    void updateCategory(CivilopediaCategories category);
    void selectEntry(const std::string& name, bool noScrollAnimation = false);
    void updateEntry(const CivilopediaEntry& entry);
    void navigateCategory(CivilopediaCategories category);
    void navigateCategories(int direction);
    void navigateEntry(const CivilopediaEntry& entry, bool noScrollAnimation = false);
    void navigateEntries(int direction);
    void updateCurrentHistoryScrollY();

    /** Right-click/`PediaHistory` handler of the back button. */
    void openHistory();

    // --- Fields mirroring `CivilopediaScreen.kt` ---

    /** Insertion-ordered `categoryToEntries`. */
    std::vector<std::pair<CivilopediaCategories, std::vector<CivilopediaEntry>>> categoryToEntries;

    /** Insertion-ordered `categoryToButtons`. */
    std::vector<std::pair<CivilopediaCategories, CategoryButtonInfo>> categoryToButtons;

    /** `lateinit var entryIndex: IndexedMap<String, CivilopediaEntry>`. */
    IndexedMap<std::string, CivilopediaEntry> entryIndex;

    std::shared_ptr<gdx::ScrollPane> buttonTableScroll;

    std::shared_ptr<gdx::Table> entrySelectTable;
    std::shared_ptr<gdx::ScrollPane> entrySelectScroll;
    std::shared_ptr<gdx::Table> flavourTable;
    std::shared_ptr<gdx::ScrollPane> flavourScroll;

    CivilopediaCategories currentCategory = CivilopediaCategories::Tutorial;
    std::unordered_map<CivilopediaCategories, std::string> currentEntryPerCategory;
    std::shared_ptr<components::widgets::IconCircleButton> backButton;

    std::shared_ptr<CivilopediaSearchPopup> searchPopup;

    /** Keeps the history menu alive while its deferred opening runs. */
    std::shared_ptr<CivilopediaHistoryMenu> historyMenu;
};

} // namespace unciv::ui::screens::civilopediascreen
