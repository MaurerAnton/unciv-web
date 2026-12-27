#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/ui/screens/pickerscreens/PickerScreen.hpp"

#include <memory>
#include <optional>
#include <string>

namespace unciv::ui::screens::pickerscreens {

/**
 * Picker screen allowing a civilization to cast its United Nations vote for world leader
 * (or abstain).
 *
 * Mirrors `com.unciv.ui.screens.pickerscreens.DiplomaticVotePickerScreen : PickerScreen()` 1:1.
 */
class DiplomaticVotePickerScreen : public PickerScreen {
public:
    explicit DiplomaticVotePickerScreen(logic::civilization::Civilization& votingCiv);
    ~DiplomaticVotePickerScreen() override = default;

private:
    void voteAndClose();
    void addButton(const std::string& caption,
                   const std::string& pickText,
                   const std::optional<std::string>& choice,
                   std::shared_ptr<gdx::Actor> icon);

    logic::civilization::Civilization& votingCiv_;
    std::optional<std::string> chosenCiv_;
};

} // namespace unciv::ui::screens::pickerscreens
