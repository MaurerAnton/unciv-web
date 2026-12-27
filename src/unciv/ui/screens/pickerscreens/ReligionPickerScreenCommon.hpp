#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/managers/ReligionManager.hpp"
#include "unciv/models/ruleset/Belief.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace unciv::ui::screens::pickerscreens {

/**
 * Shared abstract base class for religion / pantheon picker screens.
 *
 * Mirrors `com.unciv.ui.screens.pickerscreens.ReligionPickerScreenCommon : PickerScreen` 1:1.
 * Inline-builds the `PickerPane` layout on top of `basescreen::BaseScreen` while
 * `PickerScreen` itself lives in another translation batch.
 */
class ReligionPickerScreenCommon : public basescreen::BaseScreen {
public:
    ~ReligionPickerScreenCommon() override = default;

    // --- PickerPane / PickerScreen layout elements ---
    std::shared_ptr<gdx::Table> pickerPane;
    std::shared_ptr<gdx::Table> topTable;
    std::shared_ptr<gdx::Table> bottomTable;
    std::shared_ptr<components::widgets::AutoScrollPane> scrollPane;
    std::shared_ptr<gdx::TextButton> closeButton;
    std::shared_ptr<gdx::Label> descriptionLabel;
    std::shared_ptr<components::widgets::AutoScrollPane> descriptionScroll;
    std::shared_ptr<gdx::Table> rightSideGroup;
    std::shared_ptr<gdx::TextButton> rightSideButton;

    void setDefaultCloseAction();
    void setRightSideButtonEnabled(bool enabled);
    void pick(const std::string& rightButtonText);

    models::ruleset::Ruleset getCivilopediaRuleset() override;

protected:
    /**
     * Tracks the currently selected button within one selection group (icon list,
     * left belief slots, or right available beliefs).
     *
     * Mirrors `ReligionPickerScreenCommon.Selection` 1:1.
     */
    class Selection {
    public:
        const std::shared_ptr<gdx::Button>& button() const noexcept { return button_; }
        const std::shared_ptr<gdx::Button>& getButton() const noexcept { return button_; }

        /** Switches the active selection to [newButton], re-enabling the previous one. */
        void switchSelection(std::shared_ptr<gdx::Button> newButton);

        void clear() noexcept { button_.reset(); }
        bool isEmpty() const noexcept { return button_ == nullptr; }

    private:
        std::shared_ptr<gdx::Button> button_;
    };

    explicit ReligionPickerScreenCommon(logic::civilization::Civilization& choosingCivRef,
                                        bool disableScroll = false);

    void setOKAction(
        const std::string& buttonText,
        std::function<void(logic::civilization::managers::ReligionManager&)> action);

    std::shared_ptr<gdx::Button> getBeliefButton(
        const models::ruleset::Belief* belief = nullptr,
        std::optional<models::ruleset::BeliefType> beliefType = std::nullopt,
        bool withTypeLabel = true);

    void onClickSelect(const std::shared_ptr<gdx::Button>& button,
                       Selection& selection,
                       const models::ruleset::Belief* belief,
                       std::function<void()> function);

    /** Disable a [Button] by setting its touchable state and the given [color]. */
    void disableButton(gdx::Button& button, const gdx::Color& color);

    /**
     * Creates a `gdx::Label` with its own copy of the default `LabelStyle` so hovering
     * buttons does not tint shared label styles across the screen.
     */
    std::shared_ptr<gdx::Label> toLabel(const std::string& text) const;

    static const gdx::Color& redDisableColor();
    static const gdx::Color& greenDisableColor();
    static constexpr const char* defaultLink = "Tutorial/Religion";

    logic::civilization::Civilization& choosingCiv;
    logic::GameInfo& gameInfo;
    models::ruleset::Ruleset& ruleset;

private:
    void buildPickerPane(bool disableScroll);

    std::shared_ptr<gdx::Table> descriptionTable_;
    std::string civilopediaLink_ = defaultLink;
};

} // namespace unciv::ui::screens::pickerscreens
