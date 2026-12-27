#include "unciv/ui/screens/victoryscreen/VictoryScreenReplay.hpp"

#include "gdx/Math.hpp"
#include "unciv/models/UncivSound.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/YearTextUtil.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/fonts/Fonts.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/images/ImageGetter.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace unciv::ui::screens::victoryscreen {

VictoryScreenReplay::VictoryScreenReplay(worldscreen::WorldScreen& worldScreen)
    : VictoryScreenReplay(worldScreen, VictoryScreen::makeContext(worldScreen)) {}

VictoryScreenReplay::VictoryScreenReplay(worldscreen::WorldScreen& /*worldScreen*/,
                                         const VictoryScreenContext& ctx)
    : gameInfo_(ctx.gameInfo),
      finalTurn_(ctx.gameInfo ? ctx.gameInfo->turns : 0),
      header_(std::make_shared<gdx::Table>()),
      yearLabel_(components::extensions::toLabel("")),
      playImage_(images::ImageGetter::getImage("OtherIcons/ForwardArrow")),
      pauseImage_(images::ImageGetter::getImage("OtherIcons/Pause")) {
    if (!gameInfo_) {
        return;
    }

    logic::civilization::Civilization* viewingCiv =
        ctx.viewingCiv ? ctx.viewingCiv : ctx.selectedCiv;
    if (viewingCiv == nullptr) {
        return;
    }

    const int firstTurn = gameInfo_->historyStartTurn;
    const float maxSliderPercent = ctx.isPortrait ? 0.75f : 0.5f;
    float sliderWidth = static_cast<float>(finalTurn_ - firstTurn) * 15.0f + 60.0f;
    sliderWidth = std::min(sliderWidth, ctx.stageWidth * maxSliderPercent);
    sliderWidth = std::min(sliderWidth, ctx.stageWidth - 190.0f);
    sliderWidth = std::max(sliderWidth, 120.0f);

    const float sliderMin = static_cast<float>(std::min(firstTurn, finalTurn_));
    const float sliderMax = static_cast<float>(std::max(firstTurn, finalTurn_));
    const float sliderInitial = static_cast<float>(std::min(firstTurn, finalTurn_));
    slider_ = std::make_shared<components::widgets::UncivSlider>(
        sliderMin,
        sliderMax,
        1.0f,
        /*vertical=*/false,
        /*plusMinus=*/true,
        sliderInitial,
        models::UncivSound::Silent,
        components::widgets::UncivSlider::TipType::None,
        nullptr,
        [this](float value) { sliderChanged(value); });

    replayMap_ = std::make_shared<ReplayMap>(
        gameInfo_->tileMap,
        *viewingCiv,
        ctx.stageWidth - 50.0f,
        ctx.stageHeight - 250.0f);

    components::extensions::setSize(*playImage_, 24.0f);
    components::extensions::setSize(*pauseImage_, 24.0f);
    playPauseButton_ = std::make_shared<gdx::Container>(pauseImage_);
    playPauseButton_->setSize(26.0f, 26.0f);
    components::input::onClick(*playPauseButton_, [this]() { togglePause(); });

    yearLabel_->setAlignment(gdx::Align::right);
    components::input::onClick(*yearLabel_, [this]() {
        if (gameInfo_) {
            updateReplayTable(gameInfo_->historyStartTurn);
        }
        restartTimer();
    });

    header_->defaults().space(15.0f).fillX().padTop(15.0f);
    header_->add(yearLabel_).minWidth(80.0f).right();
    header_->add(slider_).width(sliderWidth);
    header_->add(playPauseButton_).minWidth(80.0f);

    add(replayMap_).pad(10.0f);
}

void VictoryScreenReplay::act(float delta) {
    gdx::Table::act(delta);
    if (!timerActive_) {
        return;
    }
    if (firstTickPending_) {
        firstTickPending_ = false;
        tickTimer();
        return;
    }
    timerAccumulator_ += delta;
    while (timerActive_ && timerAccumulator_ >= 0.1f) {
        timerAccumulator_ -= 0.1f;
        tickTimer();
    }
}

void VictoryScreenReplay::togglePause() {
    if (!timerActive_) {
        restartTimer();
    } else {
        resetTimer();
    }
}

void VictoryScreenReplay::restartTimer() {
    resetTimer();
    if (!slider_) {
        return;
    }
    const int firstTurn = static_cast<int>(slider_->getValue());
    timerActive_ = true;
    firstTickPending_ = true;
    nextTurn_ = firstTurn;
    timerAccumulator_ = 0.0f;
    if (playPauseButton_ && pauseImage_) {
        playPauseButton_->setActor(pauseImage_);
    }
}

void VictoryScreenReplay::resetTimer() {
    timerActive_ = false;
    firstTickPending_ = false;
    timerAccumulator_ = 0.0f;
    if (playPauseButton_ && playImage_) {
        playPauseButton_->setActor(playImage_);
    }
}

void VictoryScreenReplay::tickTimer() {
    if (!timerActive_) {
        return;
    }
    const int turn = nextTurn_++;
    updateReplayTable(turn);
    if (nextTurn_ > finalTurn_) {
        resetTimer();
    }
}

void VictoryScreenReplay::sliderChanged(float value) {
    resetTimer();
    updateReplayTable(static_cast<int>(value));
}

void VictoryScreenReplay::updateReplayTable(int turn) {
    if (!gameInfo_) {
        return;
    }
    const int year = gameInfo_->getYear(turn - finalTurn_);
    const bool usesMayaCalendar =
        gameInfo_->currentPlayerCiv != nullptr &&
        gameInfo_->currentPlayerCiv->isLongCountDisplay();
    yearLabel_->setText(
        components::YearTextUtil::toYearText(year, usesMayaCalendar) +
        " / " +
        models::translations::tr(turn) +
        components::fonts::Fonts::turnStr);
    if (slider_) {
        slider_->setValue(static_cast<float>(turn));
    }
    if (replayMap_) {
        replayMap_->update(turn);
    }
    if (turn == finalTurn_) {
        resetTimer();
    }
}

void VictoryScreenReplay::activated(int /*index*/,
                                    const std::string& /*caption*/,
                                    components::widgets::TabbedPager& /*pager*/) {
    restartTimer();
}

void VictoryScreenReplay::deactivated(int /*index*/,
                                      const std::string& /*caption*/,
                                      components::widgets::TabbedPager& /*pager*/) {
    resetTimer();
}

std::shared_ptr<gdx::Actor> VictoryScreenReplay::getFixedContent() {
    return header_;
}

} // namespace unciv::ui::screens::victoryscreen
