#pragma once

#include "gdx/KotlinCompat.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/MapParameters.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/ui/components/widgets/TabbedPager.hpp"
#include "unciv/ui/components/widgets/TranslatedSelectBox.hpp"
#include "unciv/ui/screens/mapeditorscreen/tabs/MapEditorOptionsTab.hpp"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace unciv::ui::screens::mapeditorscreen {
class MapEditorScreen;
} // namespace unciv::ui::screens::mapeditorscreen

namespace unciv::ui::screens::newgamescreen {
class ModCheckboxTable;
} // namespace unciv::ui::screens::newgamescreen

namespace unciv::ui::screens::mapeditorscreen::tabs {

/**
 * Abstract handle bridging `ModCheckboxTable` until `ui::screens::newgamescreen` is translated.
 */
struct ModCheckboxTableHandle {
    std::shared_ptr<gdx::Table> table;
    std::function<void(const std::string& newBaseRulesetName)> setBaseRuleset;
    std::function<void()> disableAllCheckboxes;
};

/**
 * Implements the Map Editor Mods tab: base ruleset selector, extension mod checkbox list,
 * apply/revert buttons with tooltips, ruleset incompatibility inspection, and optional map
 * normalization confirmation popup.
 *
 * Mirrors `com.unciv.ui.screens.mapeditorscreen.tabs.MapEditorModsTab` 1:1.
 */
class MapEditorModsTab : public gdx::Table,
                         public components::widgets::TabbedPager::IPageExtensions {
public:
    class AskFitMapToRulesetPopup;

    /**
     * Runtime callbacks decoupling `MapEditorModsTab` from not-yet-translated
     * `MapEditorScreen`, `ModCheckboxTable`, `Popup`, and `ToastPopup`.
     */
    struct RuntimeHooks {
        /** Mirrors `&editorScreen.newMapParameters`. */
        std::function<logic::map::MapParameters*(MapEditorScreen&)> getNewMapParameters;

        /** Mirrors `&editorScreen.tileMap`. */
        std::function<logic::map::TileMap*(MapEditorScreen&)> getTileMap;

        /** Mirrors `&editorScreen.stage`. */
        std::function<gdx::Stage*(MapEditorScreen&)> getStage;

        /** Mirrors `editorScreen.modsTabNeedsRefresh`. */
        std::function<bool(const MapEditorScreen&)> getModsTabNeedsRefresh;

        /** Mirrors `editorScreen.modsTabNeedsRefresh = value`. */
        std::function<void(MapEditorScreen&, bool value)> setModsTabNeedsRefresh;

        /** Mirrors `editorScreen.applyRuleset(newRuleset, newBaseRuleset, mods)`. */
        std::function<void(MapEditorScreen&,
                           models::ruleset::Ruleset newRuleset,
                           const std::string& newBaseRuleset,
                           const gdx::OrderedSet<std::string>& mods)>
            applyRuleset;

        /** Mirrors `ModCheckboxTable(mods, initialBaseRuleset, editorScreen, isPortrait, onUpdate)`. */
        std::function<ModCheckboxTableHandle(gdx::OrderedSet<std::string>& mods,
                                             const std::string& initialBaseRuleset,
                                             MapEditorScreen* editorScreen,
                                             bool isPortrait,
                                             std::function<void(const std::string&)> onUpdate)>
            createModCheckboxTable;

        /**
         * Optional override opening `AskFitMapToRulesetPopup` via `ui::popups::Popup`.
         */
        std::function<void(MapEditorScreen& screen,
                           const std::vector<std::string>& incompatibilities,
                           std::function<void()> onOK)>
            openFitMapToRulesetPopup;

        /** Mirrors `ToastPopup(message, editorScreen)` used by fallback `ModCheckboxTable`. */
        std::function<void(const std::string& message, MapEditorScreen& screen)> showToast;
    };

    explicit MapEditorModsTab(MapEditorScreen* editorScreen);
    ~MapEditorModsTab() override = default;

    /**
     * Rebuild the controls to reflect `MapEditorScreen.newMapParameters` -
     * e.g. after parameters were pasted.
     */
    void updateControls();

    void activated(int index,
                   const std::string& caption,
                   components::widgets::TabbedPager& pager) override;

    const std::shared_ptr<gdx::TextButton>& getApplyButton() const noexcept { return applyButton_; }
    const std::shared_ptr<gdx::TextButton>& getRevertButton() const noexcept {
        return revertButton_;
    }
    const std::shared_ptr<components::widgets::TranslatedSelectBox>& getBaseRulesetSelectBox()
        const noexcept {
        return baseRulesetSelectBox_;
    }

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    // Read through a getter: pasting parameters replaces the mod set instance in newMapParameters
    gdx::OrderedSet<std::string>& mods();
    const gdx::OrderedSet<std::string>& mods() const;

    void enableApplyButton();
    void revertControls();
    void updateControlsFrom(const logic::map::MapParameters& parameters);
    void applyControls();
    std::vector<std::string> getIncompatibilities(const models::ruleset::Ruleset& newRuleset) const;
    void fitMapToRuleset(const models::ruleset::Ruleset& newRuleset);

    logic::map::MapParameters& resolveNewMapParameters();
    const logic::map::MapParameters& resolveNewMapParameters() const;
    logic::map::TileMap* resolveTileMap() const;
    gdx::Stage* resolveStage() const;

    ModCheckboxTableHandle createModCheckboxTable(
        gdx::OrderedSet<std::string>& modSet,
        const std::string& initialBaseRuleset,
        std::function<void(const std::string&)> onUpdate);

    MapEditorScreen* editorScreen_ = nullptr;
    logic::map::MapParameters fallbackNewMapParameters_;
    gdx::OrderedSet<std::string> initialDummyMods_;

    ModCheckboxTableHandle modsTable_;
    gdx::Cell* modsTableCell_ = nullptr;
    std::shared_ptr<gdx::TextButton> applyButton_;
    std::shared_ptr<gdx::TextButton> revertButton_;
    std::shared_ptr<components::widgets::TranslatedSelectBox> baseRulesetSelectBox_;
};

/**
 * Confirmation popup displaying ruleset incompatibilities and asking whether to normalize
 * the map to fit the newly selected ruleset.
 *
 * Mirrors `MapEditorModsTab.AskFitMapToRulesetPopup` 1:1.
 */
class MapEditorModsTab::AskFitMapToRulesetPopup : public gdx::Table {
public:
    AskFitMapToRulesetPopup(gdx::Stage* stageToShowOn,
                            const std::vector<std::string>& incompatibilities,
                            std::function<void()> onOK);
    ~AskFitMapToRulesetPopup() override = default;

    void open(bool force = false);
    void close();

    const std::shared_ptr<gdx::TextButton>& getYesButton() const noexcept { return yesButton_; }
    const std::shared_ptr<gdx::TextButton>& getNoButton() const noexcept { return noButton_; }

private:
    gdx::Stage* stageToShowOn_ = nullptr;
    std::shared_ptr<gdx::TextButton> yesButton_;
    std::shared_ptr<gdx::TextButton> noButton_;
};

} // namespace unciv::ui::screens::mapeditorscreen::tabs
