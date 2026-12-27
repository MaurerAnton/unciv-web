#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/managers/ReligionManager.hpp"
#include "unciv/models/ruleset/Belief.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/ui/screens/pickerscreens/PickerScreen.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace unciv::ui::screens::pickerscreens {

/**
 * Picker screen allowing a civilization to select a Pantheon belief.
 *
 * Mirrors `com.unciv.ui.screens.pickerscreens.PantheonPickerScreen : ReligionPickerScreenCommon` 1:1,
 * inlining the `ReligionPickerScreenCommon` layout and belief-selection helpers directly on top
 * of `PickerScreen` because `ReligionPickerScreenCommon` resides in a later translation batch.
 */
class PantheonPickerScreen : public PickerScreen {
public:
    explicit PantheonPickerScreen(logic::civilization::Civilization& choosingCiv);
    ~PantheonPickerScreen() override = default;

    models::ruleset::Ruleset getCivilopediaRuleset() override;

    bool beliefIsAllowed(const models::ruleset::Belief& belief,
                         const logic::civilization::Civilization& choosingCiv) const;

protected:
    /** Tracks the currently selected belief button, mirroring `ReligionPickerScreenCommon.Selection`. */
    class Selection {
    public:
        const std::shared_ptr<gdx::Button>& getButton() const noexcept { return button_; }
        void switchSelection(std::shared_ptr<gdx::Button> newButton);
        void clear() noexcept { button_.reset(); }
        bool isEmpty() const noexcept { return button_ == nullptr; }

    private:
        std::shared_ptr<gdx::Button> button_;
    };

    static constexpr const char* defaultLink = "Tutorial/Religion";
    static gdx::Color redDisableColor();
    static gdx::Color greenDisableColor();

    void setOKAction(
        const std::string& buttonText,
        std::function<void(logic::civilization::managers::ReligionManager&)> action);

    std::shared_ptr<gdx::Button> getBeliefButton(
        const models::ruleset::Belief* belief = nullptr,
        std::optional<models::ruleset::BeliefType> beliefType = std::nullopt,
        bool withTypeLabel = true);

    void onClickSelect(std::shared_ptr<gdx::Button> button,
                       Selection& selection,
                       const models::ruleset::Belief* belief,
                       std::function<void()> fn);

    /** Disable a Button by setting its touchable and the given color. */
    static void disableButton(gdx::Button& button, const gdx::Color& color);

    /** Creates a translated Label owning its own clone of the default LabelStyle. */
    static std::shared_ptr<gdx::Label> toOwnStyleLabel(const std::string& text);

    logic::civilization::Civilization& choosingCiv_;
    logic::GameInfo& gameInfo_;
    const models::ruleset::Ruleset& ruleset_;

private:
    std::shared_ptr<gdx::Table> descriptionTable_;
    std::string civilopediaLink_ = defaultLink;
    const models::ruleset::Belief* selectedPantheon_ = nullptr;
    Selection selection_;
};

} // namespace unciv::ui::screens::pickerscreens
