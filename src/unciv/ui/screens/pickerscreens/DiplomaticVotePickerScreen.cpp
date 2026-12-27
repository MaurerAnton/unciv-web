#include "unciv/ui/screens/pickerscreens/DiplomaticVotePickerScreen.hpp"

#include "unciv/UncivGame.hpp"
#include "unciv/models/UncivSound.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/images/Portrait.hpp"
#include "unciv/ui/screens/pickerscreens/PickerPane.hpp"

#include <utility>

namespace unciv::ui::screens::pickerscreens {

DiplomaticVotePickerScreen::DiplomaticVotePickerScreen(
    logic::civilization::Civilization& votingCiv)
    : PickerScreen(), votingCiv_(votingCiv) {
    setDefaultCloseAction();
    rightSideButton->setText(models::translations::tr("Choose a civ to vote for"));

    descriptionLabel->setText(models::translations::tr(
        "Choose who should become the world leader and win a Diplomatic Victory!"));

    const auto choosableCivs = votingCiv_.diplomacyFunctions.getKnownCivsSorted(false);
    for (const logic::civilization::Civilization* civ : choosableCivs) {
        if (civ == nullptr) {
            continue;
        }
        addButton(
            civ->civName,
            std::string("Vote for [") + civ->civName + "]",
            civ->civID,
            images::ImageGetter::getNationPortrait(civ->nation(), PickerPane::pickerOptionIconSize));
    }

    auto stopIcon = images::ImageGetter::getImage("OtherIcons/Stop");
    stopIcon->setSize(PickerPane::pickerOptionIconSize, PickerPane::pickerOptionIconSize);
    addButton("Abstain", "Abstain", std::nullopt, std::move(stopIcon));

    components::input::onClick(*rightSideButton, models::UncivSound::Chimes, [this]() {
        voteAndClose();
    });
}

void DiplomaticVotePickerScreen::voteAndClose() {
    votingCiv_.diplomaticVoteForCiv(chosenCiv_);
    UncivGame::current().popScreen();
}

void DiplomaticVotePickerScreen::addButton(const std::string& caption,
                                           const std::string& pickText,
                                           const std::optional<std::string>& choice,
                                           std::shared_ptr<gdx::Actor> icon) {
    auto button = PickerPane::getPickerOptionButton(std::move(icon), caption);
    components::input::onClick(*button, [this, choice, pickText]() {
        chosenCiv_ = choice;
        pick(models::translations::tr(pickText));
    });
    components::input::onDoubleClick(*button, models::UncivSound::Chimes, [this, choice]() {
        chosenCiv_ = choice;
        voteAndClose();
    });
    topTable->add(std::move(button)).fillX().pad(10.0f).row();
}

} // namespace unciv::ui::screens::pickerscreens
