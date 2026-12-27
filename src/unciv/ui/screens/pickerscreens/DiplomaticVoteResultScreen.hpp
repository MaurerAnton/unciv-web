#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/ui/screens/pickerscreens/PickerScreen.hpp"

#include <optional>
#include <string>
#include <unordered_map>

namespace unciv::ui::screens::pickerscreens {

/**
 * Displays the breakdown of votes cast in a United Nations diplomatic victory election
 * and announces the winner or next vote countdown.
 *
 * Mirrors `com.unciv.ui.screens.pickerscreens.DiplomaticVoteResultScreen : PickerScreen()` 1:1.
 */
class DiplomaticVoteResultScreen : public PickerScreen {
public:
    logic::GameInfo& gameInfo;

    DiplomaticVoteResultScreen(
        gdx::OrderedMap<std::string, std::optional<std::string>> votesCast,
        logic::civilization::Civilization& viewingCiv);

    DiplomaticVoteResultScreen(
        const std::unordered_map<std::string, std::optional<std::string>>& votesCast,
        logic::civilization::Civilization& viewingCiv);

    ~DiplomaticVoteResultScreen() override = default;

private:
    static gdx::OrderedMap<std::string, std::optional<std::string>> toOrderedMap(
        const std::unordered_map<std::string, std::optional<std::string>>& map);

    void addVote(const logic::civilization::Civilization& civ, int votesReceived);

    gdx::OrderedMap<std::string, std::optional<std::string>> votesCast_;
    std::optional<std::string> constructionNameUN_;
    std::optional<std::string> civOwningUN_;
};

} // namespace unciv::ui::screens::pickerscreens
