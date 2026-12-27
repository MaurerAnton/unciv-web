#include "unciv/ui/screens/worldscreen/status/NextTurnProgress.hpp"

#include "unciv/GUI.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/managers/TurnManager.hpp"
#include "unciv/models/metadata/GameParameters.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/worldscreen/WorldScreen.hpp"
#include "unciv/ui/screens/worldscreen/status/NextTurnAction.hpp"
#include "unciv/ui/screens/worldscreen/status/NextTurnButton.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <algorithm>
#include <utility>

namespace unciv::ui::screens::worldscreen::status {

namespace {

bool isRandomNumberOfCivs(const models::metadata::GameParameters& params) {
    return params.randomNumberOfPlayers || params.randomNumberOfCityStates;
}

int minNumberOfCivs(const models::metadata::GameParameters& params) {
    const int minPlayers = params.randomNumberOfPlayers
                               ? params.minNumberOfPlayers
                               : static_cast<int>(params.players.size());
    const int minCityStates = params.randomNumberOfCityStates
                                  ? params.minNumberOfCityStates
                                  : params.numberOfCityStates;
    return minPlayers + minCityStates;
}

} // namespace

gdx::Color NextTurnProgress::defaultRightColor() {
    return gdx::Color(0x600000FFu);
}

NextTurnProgress::NextTurnProgress(NextTurnButton* nextTurnButton)
    : nextTurnButton_(nextTurnButton),
      aliveToken_(std::make_shared<std::atomic<bool>>(true)) {
    registerRuntimeHooks();

    setBackground(basescreen::BaseScreen::skinStrings.getUiBackground(
        "WorldScreen/NextTurn/ProgressBar",
        std::nullopt,
        defaultRightColor()));
    const gdx::Color leftColor = basescreen::BaseScreen::skinStrings.getUIColor(
        "WorldScreen/NextTurn/ProgressColor", gdx::Color::FOREST);
    add(images::ImageGetter::getDot(leftColor)); // active bar part
    add();                                       // empty cell for the remainder portion of the bar
}

NextTurnProgress::~NextTurnProgress() {
    if (aliveToken_) {
        aliveToken_->store(false);
    }
}

std::shared_ptr<NextTurnProgress> NextTurnProgress::create(NextTurnButton* nextTurnButton) {
    return std::make_shared<NextTurnProgress>(nextTurnButton);
}

void NextTurnProgress::registerRuntimeHooks() {
    auto hooks = logic::civilization::managers::TurnManager::getRuntimeHooks();
    if (!hooks.incrementProgressBar) {
        hooks.incrementProgressBar = [](NextTurnProgress& progressBar) {
            progressBar.increment();
        };
        logic::civilization::managers::TurnManager::setRuntimeHooks(std::move(hooks));
    }
}

void NextTurnProgress::start(WorldScreen& worldScreen) {
    progress_.store(0);
    worldScreenHash_ = reinterpret_cast<std::uintptr_t>(&worldScreen);

    int steps = 0;
    if (worldScreen.gameInfo) {
        const auto& game = *worldScreen.gameInfo;
        if (game.turns > 0) {
            // Later turns = two steps per city (startTurn and endTurn).
            // Note we ignore cities being founded or destroyed - after turn 0 that proportion
            // should be small, so the bar may clamp at max for a short while;
            // or the new WorldScreen starts before it's full. Far simpler code this way.
            steps = static_cast<int>(game.getCities().size()) * 2;
        } else if (isRandomNumberOfCivs(game.gameParameters)) {
            // If we shouldn't disclose how many civs there are to Mr. Eagle Eye counting steps:
            steps = minNumberOfCivs(game.gameParameters);
        } else {
            // One step per expected city to be founded (they get an endTurn, no startTurn).
            for (const auto& civ : game.civilizations) {
                if (civ && ((civ->isMajorCiv && civ->isAI()) || civ->isCityState)) {
                    ++steps;
                }
            }
        }
    }
    // One extra step after clone and just before new worldscreen, 1 extra so it's never 100%.
    progressMax_ = 3 + steps;

    startUpdateProgress();
}

void NextTurnProgress::increment() {
    progress_.fetch_add(1);
    startUpdateProgress();
}

void NextTurnProgress::startUpdateProgress() {
    isDirty_.store(true);
    auto token = aliveToken_;
    std::weak_ptr<gdx::Actor> weakSelf = weak_from_this();
    utils::Concurrency::runOnGLThread([this, token, weakSelf]() {
        if (!token->load()) {
            return;
        }
        // Keep shared ownership alive while updating if managed via shared_ptr.
        auto strongSelf = weakSelf.lock();
        (void)strongSelf;
        updateProgress();
    });
}

void NextTurnProgress::updateProgress() {
    if (!isDirty_.exchange(false)) {
        return;
    }

    const auto activeWorldScreen = GUI::getWorldScreenIfActive();
    const std::uintptr_t currentWorldScreenHash =
        activeWorldScreen ? reinterpret_cast<std::uintptr_t>(activeWorldScreen.get()) : 0;
    if (progressMax_ == 0 || currentWorldScreenHash != worldScreenHash_) {
        remove();
        return;
    }

    const int currentProgress = progress_.load();

    // On first update the button text is not yet updated. To stabilize geometry, do it now.
    if (currentProgress == 0 && nextTurnButton_ != nullptr) {
        components::extensions::disable(*nextTurnButton_);
        if (activeWorldScreen && activeWorldScreen->isAutoPlaying()) {
            nextTurnButton_->updateButton(NextTurnAction::AutoPlay);
        } else {
            nextTurnButton_->updateButton(NextTurnAction::Working);
        }

        auto buttonBg = nextTurnButton_->getBackground();
        if (!buttonBg) {
            buttonBg = nextTurnButton_->getStyle().up;
        }
        const float bgHorizontalPad =
            buttonBg ? (buttonBg->getLeftWidth() + buttonBg->getRightWidth()) : 0.0f;
        // "Cut off" the rounded parts of the button.
        barWidth_ = nextTurnButton_->getWidth() - removeHorizontalPad - bgHorizontalPad;
        setPosition((nextTurnButton_->getWidth() - barWidth_) / 2.0f, barYPos);
    }

    const int clampedProgress = std::min(currentProgress, progressMax_);
    const float cellWidth =
        barWidth_ * static_cast<float>(clampedProgress) / static_cast<float>(progressMax_);
    const auto ownBg = getBackground();
    const float bgMinHeight = ownBg ? ownBg->getMinHeight() : 0.0f;
    const float cellHeight = std::max(bgMinHeight, defaultBarHeight);

    const auto& tableCells = getCells();
    if (tableCells.size() >= 2) {
        if (tableCells[0] && tableCells[0]->actor) {
            tableCells[0]->actor->setSize(cellWidth, cellHeight);
        }
        if (tableCells[1]) {
            // Necessary - Table has a quirk so a simple fillX() won't shrink.
            tableCells[1]->width(barWidth_ - cellWidth);
        }
    }
    setSize(barWidth_, defaultBarHeight);

    if (getParent() == nullptr && nextTurnButton_ != nullptr) {
        getColor().a = 0.0f;
        std::shared_ptr<gdx::Actor> selfActor = weak_from_this().lock();
        if (!selfActor) {
            selfActor = std::shared_ptr<gdx::Actor>(this, [](gdx::Actor*) {});
        }
        nextTurnButton_->addActor(std::move(selfActor));
        // Also helps hide the jerkiness when many cities are founded on turn 0.
        addAction(gdx::Actions::fadeIn(fadeInDuration));
        nextTurnButton_ = nullptr; // Release reference as early as possible
    }
}

} // namespace unciv::ui::screens::worldscreen::status
