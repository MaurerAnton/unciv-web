#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/skins/SkinStrings.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"
#include "unciv/ui/components/widgets/ColorMarkupLabel.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace unciv::ui::screens::newgamescreen {

/**
 * Confirmation popup shown when starting a game whose selected mod combination has
 * known warning/error diagnostics, allowing the player to review color-coded problems
 * and explicitly accept or cancel.
 *
 * Mirrors `com.unciv.ui.screens.newgamescreen.AcceptModErrorsPopup : ConfirmPopup` 1:1,
 * inheriting `gdx::Table` with full `ConfirmPopup`/`Popup` layout and lifecycle behavior
 * and integrating with `BaseScreen` / `ConfirmPopup` via `RuntimeHooks`.
 */
class AcceptModErrorsPopup : public gdx::Table {
public:
    /**
     * Runtime hooks decoupling `AcceptModErrorsPopup` from not-yet-translated
     * `BaseScreen`, `Popup`, and `ConfirmPopup` modules.
     */
    struct RuntimeHooks {
        /** Mirrors `screen.stage`. */
        std::function<gdx::Stage*(basescreen::BaseScreen& screen)> getScreenStage;

        /** Mirrors `screen.closeAllPopups()`. */
        std::function<void(basescreen::BaseScreen& screen)> closeAllPopups;

        /** Mirrors `BaseScreen.skinStrings`. */
        std::function<const models::skins::SkinStrings*()> getSkinStrings;

        /** Mirrors `BaseScreen.skin.get(styleName, TextButtonStyle::class.java)`. */
        std::function<std::optional<gdx::TextButton::TextButtonStyle>(const std::string& styleName)>
            getTextButtonStyle;

        /** Optional hook invoked when opening this popup on a stage (`force = true`). */
        std::function<void(gdx::Stage& stage, std::shared_ptr<gdx::Actor> popup, bool force)>
            openPopupOnStage;
    };

    /** Callbacks invoked whenever this popup is shown (mirrors `Popup.showListeners`). */
    std::vector<std::function<void()>> showListeners;

    /** Callbacks invoked whenever this popup is closed (mirrors `Popup.closeListeners`). */
    std::vector<std::function<void()>> closeListeners;

    AcceptModErrorsPopup(basescreen::BaseScreen& screen,
                         const std::string& modCheckResult,
                         std::function<void()> action);

    AcceptModErrorsPopup(basescreen::BaseScreen* screen,
                         const std::string& modCheckResult,
                         std::function<void()> action);

    AcceptModErrorsPopup(gdx::Stage& stageToShowOn,
                         const std::string& modCheckResult,
                         std::function<void()> action);

    ~AcceptModErrorsPopup() override = default;

    /**
     * Constructs a `std::shared_ptr`-managed `AcceptModErrorsPopup` and attaches it to
     * `screen`'s stage (ensuring `shared_from_this()` is live when `open(true)` runs).
     */
    static std::shared_ptr<AcceptModErrorsPopup> create(basescreen::BaseScreen& screen,
                                                        const std::string& modCheckResult,
                                                        std::function<void()> action);

    static std::shared_ptr<AcceptModErrorsPopup> create(gdx::Stage& stageToShowOn,
                                                        const std::string& modCheckResult,
                                                        std::function<void()> action);

    /** Applies color-markup substitutions for `Error:`, `Warning:`, and `OK:`. */
    static std::string formatModCheckResult(const std::string& modCheckResult);

    /** Displays the popup on its stage (mirrors `Popup.open(force)`). */
    void open(bool force = false);

    /** Closes the popup and notifies `closeListeners` (mirrors `Popup.close()`). */
    virtual void close();

    bool isOpened() const noexcept { return opened_; }
    bool isClickBehindToClose() const noexcept { return clickBehindToClose_; }
    void setClickBehindToClose(bool value) noexcept { clickBehindToClose_ = value; }

    gdx::Stage* getStageToShowOn() const noexcept { return stageToShowOn_; }
    const std::shared_ptr<components::widgets::AutoScrollPane>& getScrollPane() const noexcept {
        return scrollPane_;
    }
    const std::shared_ptr<gdx::Table>& getInnerTable() const noexcept { return innerTable_; }
    const std::shared_ptr<gdx::Table>& getTopTable() const noexcept { return topTable_; }
    const std::shared_ptr<gdx::Table>& getBottomTable() const noexcept { return bottomTable_; }
    const std::shared_ptr<components::widgets::ColorMarkupLabel>& getQuestionLabel() const noexcept {
        return questionLabel_;
    }
    const std::shared_ptr<components::widgets::ColorMarkupLabel>& getWarningsLabel() const noexcept {
        return warningsLabel_;
    }
    const std::shared_ptr<gdx::TextButton>& getCancelButton() const noexcept {
        return cancelButton_;
    }
    const std::shared_ptr<gdx::TextButton>& getConfirmButton() const noexcept {
        return confirmButton_;
    }

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    void initialize(basescreen::BaseScreen* screen,
                    gdx::Stage* stage,
                    const std::string& modCheckResult,
                    std::function<void()> action);
    void buildConfirmPopupShell(std::function<void()> action);
    void equalizeLastTwoButtonWidths();
    void recalculateInnerTableMaxHeight();
    void recalculateInnerTableMaxWidth();
    void show();

    basescreen::BaseScreen* screen_ = nullptr;
    gdx::Stage* stageToShowOn_ = nullptr;
    float maxPopupWidth_ = 0.0f;
    float maxPopupHeight_ = 0.0f;
    bool clickBehindToClose_ = false;
    bool opened_ = false;
    bool attachedToStage_ = false;

    std::shared_ptr<gdx::Table> innerTable_;
    std::shared_ptr<gdx::Table> topTable_;
    std::shared_ptr<gdx::Table> bottomTable_;
    std::shared_ptr<components::widgets::AutoScrollPane> scrollPane_;
    gdx::Cell* topTableCell_ = nullptr;

    std::shared_ptr<gdx::Label> promptLabel_;
    std::shared_ptr<gdx::TextButton> cancelButton_;
    std::shared_ptr<gdx::TextButton> confirmButton_;
    std::shared_ptr<components::widgets::ColorMarkupLabel> questionLabel_;
    std::shared_ptr<components::widgets::ColorMarkupLabel> warningsLabel_;
};

} // namespace unciv::ui::screens::newgamescreen
