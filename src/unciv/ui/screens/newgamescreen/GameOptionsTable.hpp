#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/metadata/GameParameters.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/skins/SkinStrings.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"
#include "unciv/ui/components/widgets/TranslatedSelectBox.hpp"
#include "unciv/ui/components/widgets/UncivSlider.hpp"
#include "unciv/ui/screens/newgamescreen/IPreviousScreen.hpp"
#include "unciv/ui/screens/newgamescreen/ModCheckboxTable.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace unciv::ui::screens::newgamescreen {

class NewGameScreen;
class NationTable;

/**
 * Popup allowing the player to edit `GameParameters::randomNationsPool` by moving
 * major civilizations between "Banned nations" and "Available nations" lists.
 *
 * Mirrors file-private `com.unciv.ui.screens.newgamescreen.RandomNationPickerPopup` 1:1.
 */
class RandomNationPickerPopup : public gdx::Table {
public:
    static constexpr float buttonsCircleSize = 70.0f;
    static constexpr float buttonsIconSize = 50.0f;
    static constexpr float buttonsOffsetFromEdge = 5.0f;

    /** Mirrors `val buttonsBackColor: Color = ImageGetter.CHARCOAL.cpy().apply { a = 0.67f }`. */
    static gdx::Color buttonsBackColor();

    /** Callbacks invoked whenever this popup is shown/closed (mirroring `Popup`). */
    std::vector<std::function<void()>> showListeners;
    std::vector<std::function<void()>> closeListeners;

    RandomNationPickerPopup(IPreviousScreen& previousScreen,
                            models::metadata::GameParameters& gameParameters,
                            std::function<void()> onExit);
    ~RandomNationPickerPopup() override = default;

    void open(bool force = false);
    virtual void close();
    void update();

    bool isOpened() const noexcept { return opened_; }
    const gdx::OrderedSet<std::string>& getAvailableNations() const noexcept {
        return availableNations_;
    }
    const gdx::OrderedSet<std::string>& getSelectedNations() const noexcept {
        return selectedNations_;
    }

private:
    struct NationTableEntry {
        models::ruleset::nation::Nation nation;
        std::shared_ptr<gdx::Table> table;
    };

    void buildPopupShell();
    void updateNationListTable(
        gdx::Table& table,
        const gdx::OrderedSet<std::string>& nations,
        const std::function<std::function<void()>(const models::ruleset::nation::Nation&)>&
            actionFactory);

    static std::shared_ptr<gdx::Group> makeImageButton(const std::string& imagePath,
                                                       const gdx::Color& overColor);

    void addNationToPool(const models::ruleset::nation::Nation& nation);
    void removeNationFromPool(const models::ruleset::nation::Nation& nation);
    void returnSelected();
    void switchAllNations();
    void show();

    IPreviousScreen* previousScreen_ = nullptr;
    gdx::Stage* stageToShowOn_ = nullptr;
    models::metadata::GameParameters* gameParameters_ = nullptr;
    std::function<void()> onExit_;

    bool isPortrait_ = false;
    float civBlocksWidth_ = 0.0f;
    float partHeight_ = 0.0f;
    float maxPopupWidth_ = 0.0f;
    float maxPopupHeight_ = 0.0f;
    bool clickBehindToClose_ = true;
    bool opened_ = false;
    bool attachedToStage_ = false;

    std::shared_ptr<gdx::Table> innerTable_;
    std::shared_ptr<gdx::Table> topTable_;
    std::shared_ptr<gdx::Table> bottomTable_;
    std::shared_ptr<components::widgets::AutoScrollPane> popupScrollPane_;

    std::shared_ptr<gdx::Table> availableNationsListTable_;
    std::shared_ptr<components::widgets::AutoScrollPane> availableNationsListScroll_;
    std::shared_ptr<gdx::Table> selectedNationsListTable_;
    std::shared_ptr<components::widgets::AutoScrollPane> selectedNationsListScroll_;

    std::vector<NationTableEntry> allNationTables_;
    gdx::OrderedSet<std::string> availableNations_;
    gdx::OrderedSet<std::string> selectedNations_;
};

/**
 * Column table on `NewGameScreen` (and other `IPreviousScreen` screens) configuring ruleset,
 * difficulty, speed, era, player/city-state counts, victory types, multiplayer timers,
 * advanced checkboxes, random nations pool, and extension mods.
 *
 * Mirrors `com.unciv.ui.screens.newgamescreen.GameOptionsTable` 1:1.
 */
class GameOptionsTable : public gdx::Table {
public:
    /**
     * Runtime hooks decoupling `GameOptionsTable` and `RandomNationPickerPopup` from
     * not-yet-translated `BaseScreen`, `NewGameScreen`, `MultiplayerHelpers`, `NationTable`,
     * `NewGameModCheckHelpers`, and `Popup`.
     */
    struct RuntimeHooks {
        /** Mirrors `previousScreen as BaseScreen`. */
        std::function<basescreen::BaseScreen*(IPreviousScreen* previousScreen)> asBaseScreen;

        /** Mirrors `(previousScreen as BaseScreen).isPortrait()`. */
        std::function<std::optional<bool>(const IPreviousScreen* previousScreen)> isScreenPortrait;

        /** Mirrors `(previousScreen as? NewGameScreen)?.refreshExampleMap()`. */
        std::function<void(IPreviousScreen* previousScreen)> refreshExampleMap;

        /** Mirrors `MultiplayerHelpers.showDropboxWarning(previousScreen as BaseScreen)`. */
        std::function<void(basescreen::BaseScreen* screen)> showDropboxWarning;

        /** Mirrors `BaseScreen.skinStrings`. */
        std::function<const models::skins::SkinStrings*()> getSkinStrings;

        /** Mirrors `NationTable(nation, width, minHeight, ruleset)` for `RandomNationPickerPopup`. */
        std::function<std::shared_ptr<gdx::Table>(
            const models::ruleset::nation::Nation& nation,
            float width,
            float minHeight,
            const models::ruleset::Ruleset* ruleset)>
            createNationTable;

        /** Optional hook invoked when `RandomNationPickerPopup::open` attaches to a stage. */
        std::function<void(gdx::Stage& stage, std::shared_ptr<gdx::Actor> popup, bool force)>
            openPopupOnStage;
    };

    /**
     * Three linked `SelectBox<std::string>` widgets (days, hours, minutes) editing a
     * minute-denominated `GameParameters` field while forbidding a 0-minute duration.
     *
     * Mirrors private `GameOptionsTable.DurationSelector` 1:1.
     */
    class DurationSelector {
    public:
        std::shared_ptr<gdx::SelectBox<std::string>> dayBox;
        std::shared_ptr<gdx::SelectBox<std::string>> hourBox;
        std::shared_ptr<gdx::SelectBox<std::string>> minuteBox;
        std::vector<std::shared_ptr<gdx::SelectBox<std::string>>> boxes;

        DurationSelector(
            models::metadata::GameParameters* gameParameters,
            int models::metadata::GameParameters::* param,
            int defaultDayValue,
            int defaultHourValue,
            int defaultMinuteValue,
            std::vector<int> dayValues = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11},
            std::vector<int> hourValues = {0, 1, 2, 3, 4, 5, 6, 8, 10, 12, 16, 20},
            std::vector<int> minuteValues = {0, 3, 5, 10, 15, 20, 25, 30, 35, 40, 45, 50});

        void attachListeners(const std::weak_ptr<DurationSelector>& selfWeak);
        void preventNullTime();
        void updateGameParameter();
        std::shared_ptr<gdx::SelectBox<std::string>> createTimeCell(
            const std::vector<int>& intValues, int initialValue, const std::string& unit);

    private:
        models::metadata::GameParameters* gameParameters_ = nullptr;
        int models::metadata::GameParameters::* param_ = nullptr;
        std::vector<int> dayValues_;
        std::vector<int> hourValues_;
        std::vector<int> minuteValues_;
    };

    bool locked = false;

    /**
     * Holds the UI for the Extension Mods.
     * - With `isPortrait == false`, this Table contains `modCheckboxes`.
     * - With `isPortrait == true`, this Table only initializes `modCheckboxes` and
     *   `NewGameScreen` fetches and places it.
     * Also accessed by `NewGameScreen` to inspect `ModCheckboxTable::savedModcheckResult`.
     */
    std::shared_ptr<ModCheckboxTable> modCheckboxes;

    GameOptionsTable(
        IPreviousScreen& previousScreen,
        bool isPortrait = false,
        std::function<void(const std::string& desiredCiv)> updatePlayerPickerTable = nullptr,
        std::function<void()> updatePlayerPickerRandomLabel = nullptr);

    ~GameOptionsTable() override = default;

    void update();
    void updateRuleset(models::ruleset::Ruleset& newRuleset);
    void changeGameParameters(models::metadata::GameParameters& newGameParameters);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    std::shared_ptr<gdx::CheckBox> addCheckbox(gdx::Table& target,
                                               const std::string& text,
                                               bool initialState,
                                               bool lockable,
                                               std::function<void(bool)> onChange);

    std::shared_ptr<gdx::CheckBox> addNoCityRazingCheckbox(gdx::Table& target);
    std::shared_ptr<gdx::CheckBox> addNoBarbariansCheckbox(gdx::Table& target);
    std::shared_ptr<gdx::CheckBox> addRagingBarbariansCheckbox(gdx::Table& target);
    std::shared_ptr<gdx::CheckBox> addOneCityChallengeCheckbox(gdx::Table& target);
    std::shared_ptr<gdx::CheckBox> addNuclearWeaponsCheckbox(gdx::Table& target);
    std::shared_ptr<gdx::CheckBox> addIsOnlineMultiplayerCheckbox(gdx::Table& target);
    std::shared_ptr<gdx::CheckBox> addAnyoneCanSpectateCheckbox(gdx::Table& target);
    std::shared_ptr<gdx::CheckBox> addEnableEspionageCheckbox(gdx::Table& target);
    void addRandomNationsPoolCheckbox(gdx::Table& target);
    std::shared_ptr<gdx::CheckBox> addShowCivilizationStatsCheckbox(gdx::Table& target);
    std::shared_ptr<gdx::CheckBox> addShowDemographicsCheckbox(gdx::Table& target);
    std::shared_ptr<gdx::CheckBox> addShowRankingsCheckbox(gdx::Table& target);
    std::shared_ptr<gdx::CheckBox> addShowChartsCheckbox(gdx::Table& target);
    std::shared_ptr<gdx::CheckBox> addCensorStatsCheckbox(gdx::Table& target);
    std::shared_ptr<gdx::CheckBox> addShowAdditionalRankingTypesCheckbox(gdx::Table& target);
    void addNationsSelectTextButton(gdx::Table& target);

    int numberOfMajorCivs() const;
    int numberOfCityStates() const;

    std::shared_ptr<gdx::CheckBox> addNoStartBiasCheckbox(gdx::Table& target);
    std::shared_ptr<gdx::CheckBox> addRandomPlayersCheckbox(gdx::Table& target);
    std::shared_ptr<gdx::CheckBox> addRandomCityStatesCheckbox(gdx::Table& target);

    void addLinkedMinMaxSliders(gdx::Table& target,
                                int minValue,
                                int maxValue,
                                const std::string& minText,
                                const std::string& maxText,
                                int models::metadata::GameParameters::* minField,
                                int models::metadata::GameParameters::* maxField,
                                std::function<void()> onChangeCallback = nullptr);
    void addMinMaxPlayersSliders(gdx::Table& target);
    void addMinMaxCityStatesSliders(gdx::Table& target);
    void addCityStatesSlider(gdx::Table& target);
    std::shared_ptr<components::widgets::UncivSlider> addMaxTurnsSlider(gdx::Table& target);

    std::shared_ptr<components::widgets::TranslatedSelectBox> addSelectBox(
        gdx::Table& target,
        const std::string& text,
        const std::vector<std::string>& values,
        const std::string& initialState,
        std::function<std::optional<std::string>(const std::string&)> onChange);

    void addDifficultySelectBox(gdx::Table& target);
    void addBaseRulesetSelectBox(gdx::Table& target);
    void addGameSpeedSelectBox(gdx::Table& target);
    void addEraSelectBox(gdx::Table& target);
    void addDurationSelectBox(gdx::Table& target,
                              const std::string& title,
                              int models::metadata::GameParameters::* param,
                              int defaultDayValue,
                              int defaultHourValue,
                              int defaultMinuteValue);
    void addVictoryTypeCheckboxes();

    void reloadRuleset();
    std::shared_ptr<ModCheckboxTable> getModCheckboxes(bool isPortrait);
    void onChooseMod(const std::string& mod);

    basescreen::BaseScreen* resolveBaseScreen() const;

    IPreviousScreen* previousScreen_ = nullptr;
    bool isPortrait_ = false;
    std::function<void(const std::string&)> updatePlayerPickerTable_;
    std::function<void()> updatePlayerPickerRandomLabel_;

    models::metadata::GameParameters* gameParameters_ = nullptr;
    models::ruleset::Ruleset* ruleset_ = nullptr;
    std::int32_t baseRulesetHash_ = 0;

    // Remember this so we can unselect it when the pool dialog returns an empty pool
    std::shared_ptr<gdx::CheckBox> randomNationsPoolCheckbox_;
    // Allow resetting base ruleset from outside
    std::shared_ptr<components::widgets::TranslatedSelectBox> baseRulesetSelectBox_;
    // Retains active multiplayer DurationSelector instances for the lifetime of the current layout
    std::vector<std::shared_ptr<DurationSelector>> durationSelectors_;
};

} // namespace unciv::ui::screens::newgamescreen
