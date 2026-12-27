#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/view/CivView.hpp"
#include "unciv/view/GameView.hpp"

#include <functional>
#include <memory>
#include <string>

namespace unciv::ui::screens::worldscreen {

/**
 * A holder for Tech, Policies, Diplomacy, Espionage, Undo, and Fog-of-War buttons positioned
 * in the top left of `WorldScreen` just under `WorldScreenTopBar`.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.TechPolicyDiplomacyButtons` 1:1.
 */
class TechPolicyDiplomacyButtons : public gdx::Table {
public:
    /**
     * Runtime callbacks decoupling `TechPolicyDiplomacyButtons` from not-yet-translated
     * `WorldScreen` / `WorldScreenTopBar` / `UnitTable` members and `pickerscreens` widgets
     * (`TechPickerScreen`, `PolicyPickerScreen`, `TechButton`).
     */
    struct RuntimeHooks {
        /** Mirrors `&worldScreen.selectedGameView`. */
        std::function<view::GameView*(WorldScreen& worldScreen)> getWorldScreenGameView;

        /** Mirrors `&worldScreen.game`. */
        std::function<UncivGame*(WorldScreen& worldScreen)> getWorldScreenGame;

        /** Mirrors `worldScreen.gameInfo`. */
        std::function<std::shared_ptr<logic::GameInfo>(const WorldScreen& worldScreen)>
            getWorldScreenGameInfo;

        /** Mirrors `&worldScreen.selectedCiv`. */
        std::function<logic::civilization::Civilization*(WorldScreen& worldScreen)>
            getWorldScreenSelectedCiv;

        /** Mirrors `worldScreen.canChangeState`. */
        std::function<bool(const WorldScreen& worldScreen)> getWorldScreenCanChangeState;

        /** Mirrors `worldScreen.fogOfWar`. */
        std::function<bool(const WorldScreen& worldScreen)> getWorldScreenFogOfWar;

        /** Mirrors `worldScreen.fogOfWar = value`. */
        std::function<void(WorldScreen& worldScreen, bool value)> setWorldScreenFogOfWar;

        /** Mirrors `worldScreen.shouldUpdate = value`. */
        std::function<void(WorldScreen& worldScreen, bool value)> setWorldScreenShouldUpdate;

        /** Mirrors `worldScreen.topBar.y`. */
        std::function<float(const WorldScreen& worldScreen)> getWorldScreenTopBarY;

        /** Mirrors `worldScreen.bottomUnitTable.selectedSpy != null`. */
        std::function<bool(const WorldScreen& worldScreen)> hasSelectedSpy;

        /** Mirrors `worldScreen.bottomUnitTable.selectSpy(null)`. */
        std::function<void(WorldScreen& worldScreen)> clearSelectedSpy;

        /** Mirrors `TechPickerScreen(viewingCiv.getCiv())`. */
        std::function<std::shared_ptr<basescreen::BaseScreen>(
            logic::civilization::Civilization& civ)>
            createTechPickerScreen;

        /** Mirrors `PolicyPickerScreen(worldScreen.selectedCiv, worldScreen.canChangeState)`. */
        std::function<std::shared_ptr<basescreen::BaseScreen>(
            logic::civilization::Civilization& selectedCiv, bool canChangeState)>
            createPolicyPickerScreen;

        /**
         * Mirrors constructing and configuring `TechButton(techName, techManager)`:
         * setting `buttonColor`, `text` label to `displayText`, and `turns` label to `turnsText`.
         */
        std::function<std::shared_ptr<gdx::Table>(
            const std::string& techName,
            logic::civilization::managers::TechManager& techManager,
            const gdx::Color& buttonColor,
            const std::string& displayText,
            const std::string& turnsText)>
            createTechButton;
    };

    WorldScreen& worldScreen;

    explicit TechPolicyDiplomacyButtons(WorldScreen& worldScreenRef);
    ~TechPolicyDiplomacyButtons() override = default;

    /**
     * Refreshes visibility/content of all buttons, packs the table, and positions it under
     * `worldScreen.topBar`.
     * @return `true` if the diplomacy button is visible/enabled.
     */
    bool update();

    void act(float delta) override;
    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;
    gdx::Actor* hit(float x, float y, bool touchable) override;

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    view::CivView resolveViewingCiv();
    UncivGame* resolveGame() const;
    std::shared_ptr<logic::GameInfo> resolveGameInfo() const;
    logic::civilization::Civilization* resolveSelectedCiv() const;
    bool resolveCanChangeState() const;
    float resolveTopBarY() const;

    void updateFogOfWarButton(const view::CivView& viewingCiv);
    void updateTechButton(view::CivView& viewingCiv);
    void updateUndoButton();
    void updatePolicyButton(const view::CivView& viewingCiv);
    bool updateDiplomacyButton(const view::CivView& viewingCiv);
    void updateEspionageButton();
    void handleUndo();

    std::shared_ptr<gdx::Container> fogOfWarButtonHolder_;
    std::shared_ptr<gdx::TextButton> fogOfWarButton_;

    std::shared_ptr<gdx::Container> techButtonHolder_;
    std::shared_ptr<gdx::Table> pickTechButton_;
    std::shared_ptr<gdx::Label> pickTechLabel_;

    std::shared_ptr<gdx::Container> policyButtonHolder_;
    std::shared_ptr<gdx::Button> policyScreenButton_;
    std::shared_ptr<gdx::Container> diplomacyButtonHolder_;
    std::shared_ptr<gdx::Button> diplomacyButton_;
    std::shared_ptr<gdx::Container> undoButtonHolder_;
    std::shared_ptr<gdx::Button> undoButton_;
    std::shared_ptr<gdx::Container> espionageButtonHolder_;
    std::shared_ptr<gdx::Button> espionageButton_;

    std::shared_ptr<view::GameView> fallbackGameView_;
};

} // namespace unciv::ui::screens::worldscreen
