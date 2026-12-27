#include "unciv/ui/screens/pickerscreens/DiplomaticVoteResultScreen.hpp"

#include "gdx/Scene2D.hpp"
#include "unciv/Constants.hpp"
#include "unciv/models/UncivSound.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/images/Portrait.hpp"

#include <utility>

namespace unciv::ui::screens::pickerscreens {

gdx::OrderedMap<std::string, std::optional<std::string>>
DiplomaticVoteResultScreen::toOrderedMap(
    const std::unordered_map<std::string, std::optional<std::string>>& map) {
    gdx::OrderedMap<std::string, std::optional<std::string>> out;
    for (const auto& [k, v] : map) {
        out.put(k, v);
    }
    return out;
}

DiplomaticVoteResultScreen::DiplomaticVoteResultScreen(
    const std::unordered_map<std::string, std::optional<std::string>>& votesCast,
    logic::civilization::Civilization& viewingCiv)
    : DiplomaticVoteResultScreen(toOrderedMap(votesCast), viewingCiv) {}

DiplomaticVoteResultScreen::DiplomaticVoteResultScreen(
    gdx::OrderedMap<std::string, std::optional<std::string>> votesCast,
    logic::civilization::Civilization& viewingCiv)
    : PickerScreen(),
      gameInfo(*viewingCiv.gameInfo),
      votesCast_(std::move(votesCast)) {
    closeButton->remove();
    topTable->pad(10.0f);
    topTable->defaults().space(15.0f);

    const auto findUN = viewingCiv.victoryManager.getUNBuildingAndOwnerNames();
    constructionNameUN_ = findUN.first;
    civOwningUN_ = findUN.second;

    const auto breakdown = viewingCiv.victoryManager.getDiplomaticVictoryVoteBreakdown();

    const auto orderedCivs = gameInfo.getCivsSorted(true, false, &viewingCiv);
    for (const logic::civilization::Civilization* civ : orderedCivs) {
        if (civ == nullptr) {
            continue;
        }
        addVote(*civ, breakdown.results.get(civ->civID));
    }

    descriptionLabel->setAlignment(gdx::Align::center);
    descriptionLabel->setText(models::translations::tr(breakdown.winnerText));

    components::input::onActivation(*rightSideButton, models::UncivSound::Click, [this, &viewingCiv]() {
        viewingCiv.addFlag(
            logic::civilization::CivFlagsUtil::name(
                logic::civilization::CivFlags::ShowDiplomaticVotingResults),
            -1);
        getGame().popScreen();
    });
    components::input::keyShortcuts(*rightSideButton).add(components::input::KeyCharAndCode::BACK);
    components::input::keyShortcuts(*rightSideButton).add(components::input::KeyCharAndCode::SPACE);
    components::extensions::enable(*rightSideButton);
    rightSideButton->setText(models::translations::tr("Continue"));
    if (!bottomTable->getCells().empty() && bottomTable->getCells()[0]) {
        bottomTable->getCells()[0]->minWidth(rightSideButton->getPrefWidth() + 20.0f); // center descriptionLabel
    }
}

void DiplomaticVoteResultScreen::addVote(const logic::civilization::Civilization& civ,
                                         int votesReceived) {
    const std::string& civName = civ.civName;

    if (civ.isMajorCiv) {
        topTable->add(components::extensions::toLabel(votesReceived));
    } else {
        topTable->add();
    }

    topTable->add(images::ImageGetter::getNationPortrait(civ.nation(), 30.0f));
    topTable->add(components::extensions::toLabel(
                      civName,
                      gdx::Color::WHITE,
                      Constants::defaultFontSize,
                      gdx::Align::left,
                      true))
        .padLeft(20.0f)
        .padRight(20.0f);

    if (civOwningUN_.has_value() && civ.civID == *civOwningUN_ &&
        constructionNameUN_.has_value()) {
        topTable->add(images::ImageGetter::getConstructionPortrait(*constructionNameUN_, 30.0f));
        topTable->add(components::extensions::toLabel("[2] votes"));
    } else {
        topTable->add(components::extensions::toLabel("[1] vote")).colspan(2);
    }

    auto abstained = [this]() {
        topTable->add(components::extensions::toLabel("Abstained")).colspan(3).row();
    };

    const auto* votedCivNamePtr = votesCast_.getPtr(civ.civID);
    if (votedCivNamePtr == nullptr || !votedCivNamePtr->has_value()) {
        abstained();
        return;
    }

    const auto& votedCiv = gameInfo.getCivilization(**votedCivNamePtr);
    if (votedCiv.isDefeated()) {
        abstained();
        return;
    }

    topTable->add(components::extensions::toLabel("Voted for")).padLeft(20.0f);
    topTable->add(images::ImageGetter::getNationPortrait(votedCiv.nation(), 30.0f));
    topTable->add(components::extensions::toLabel(
        votedCiv.civName,
        gdx::Color::WHITE,
        Constants::defaultFontSize,
        gdx::Align::left,
        true));
    topTable->row();
}

} // namespace unciv::ui::screens::pickerscreens
