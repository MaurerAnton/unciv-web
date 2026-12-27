#include "unciv/ui/screens/worldscreen/topbar/WorldScreenTopBarStats.hpp"

#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/FormattingExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/fonts/Fonts.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/overviewscreen/EmpireOverviewScreen.hpp"
#include "unciv/ui/screens/worldscreen/topbar/WorldScreenTopBar.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <cmath>
#include <limits>
#include <utility>

namespace unciv::ui::screens::worldscreen::topbar {

WorldScreenTopBarStats::WorldScreenTopBarStats(WorldScreenTopBar& topbar)
    : components::widgets::ScalingTableWrapper(),
      goldLabel_(components::extensions::toLabel(
          "0", components::extensions::colorFromRGB(225, 217, 71))),
      goldPerTurnLabel_(components::extensions::toLabel(
          "+0", components::extensions::colorFromRGB(225, 217, 71), 14)),
      scienceLabel_(components::extensions::toLabel(
          "0", components::extensions::colorFromRGB(78, 140, 151))),
      happinessLabel_(components::extensions::toLabel("0")),
      cultureLabel_(components::extensions::toLabel(
          "0", components::extensions::colorFromRGB(210, 94, 210))),
      faithLabel_(components::extensions::toLabel(
          "0", components::extensions::colorFromRGB(168, 196, 241))),
      faithPerTurnLabel_(components::extensions::toLabel(
          "+0", components::extensions::colorFromRGB(168, 196, 241), 14)),
      happinessContainer_(std::make_shared<gdx::Group>()),
      malcontentColor_(components::extensions::colorFromRGB(239, 83, 80)),
      happinessColor_(components::extensions::colorFromRGB(92, 194, 77)),
      malcontentImage_(images::ImageGetter::getStatIcon("Malcontent")),
      happinessImage_(images::ImageGetter::getStatIcon("Happiness")),
      worldScreen_(topbar.worldScreen) {
    setTransform(false);

    defaults().pad(defaultTopPad, defaultHorizontalPad, defaultBottomPad, defaultHorizontalPad);

    addStat("Gold", goldLabel_, overviewscreen::EmpireOverviewCategories::Stats, true);
    addPerTurnLabel(goldPerTurnLabel_);

    addStat("Science", scienceLabel_, false, [this]() -> std::shared_ptr<basescreen::BaseScreen> {
        if (auto civView = WorldScreenTopBar::resolveSelectedCivView(worldScreen_);
            civView.has_value()) {
            return WorldScreenTopBar::createTechPickerScreen(civView->getCiv());
        }
        return nullptr;
    });

    auto invokeResourcesPage = [this]() {
        WorldScreenTopBar::openEmpireOverview(
            worldScreen_, overviewscreen::EmpireOverviewCategories::Resources);
    };
    components::input::onClick(*happinessContainer_, invokeResourcesPage);
    components::input::onClick(*happinessLabel_, invokeResourcesPage);
    add(happinessContainer_).padBottom(defaultImageBottomPad).size(defaultImageSize);
    add(happinessLabel_).padRight(padRightBetweenStats);

    addStat("Culture", cultureLabel_, false, [this]() -> std::shared_ptr<basescreen::BaseScreen> {
        logic::GameInfo* gameInfo = WorldScreenTopBar::resolveGameInfo(worldScreen_);
        if (gameInfo == nullptr || gameInfo->ruleset.policyBranches.empty()) {
            return nullptr;
        }
        logic::civilization::Civilization* selectedCiv =
            WorldScreenTopBar::resolveSelectedCiv(worldScreen_);
        if (selectedCiv == nullptr) {
            return nullptr;
        }
        return WorldScreenTopBar::createPolicyPickerScreen(
            *selectedCiv, WorldScreenTopBar::resolveCanChangeState(worldScreen_));
    });

    logic::GameInfo* gameInfo = WorldScreenTopBar::resolveGameInfo(worldScreen_);
    if (gameInfo != nullptr && gameInfo->isReligionEnabled()) {
        addStat("Faith", faithLabel_, overviewscreen::EmpireOverviewCategories::Religion, true);
        addPerTurnLabel(faithPerTurnLabel_);
    } else {
        add(components::extensions::toLabel("Religion: Off"));
    }
}

void WorldScreenTopBarStats::addStat(
    const std::string& icon,
    const std::shared_ptr<gdx::Label>& label,
    bool noPad,
    std::function<std::shared_ptr<basescreen::BaseScreen>()> screenFactory) {
    auto image = images::ImageGetter::getStatIcon(icon);
    auto action = [this, factory = std::move(screenFactory)]() {
        utils::Concurrency::runOnGLThread([this, factory]() {
            // Return event immediately to avoid blocking; pushScreen requires a non-null screen.
            std::shared_ptr<basescreen::BaseScreen> screen = factory ? factory() : nullptr;
            if (screen != nullptr) {
                if (UncivGame* game = WorldScreenTopBar::resolveGame(worldScreen_)) {
                    game->pushScreen([screen]() { return screen; });
                }
            }
        });
    };
    components::input::onClick(*label, action);
    components::input::onClick(*image, action);
    add(std::move(image)).padBottom(defaultImageBottomPad).size(defaultImageSize);
    add(label).padRight(noPad ? 0.0f : padRightBetweenStats);
}

void WorldScreenTopBarStats::addStat(
    const std::string& icon,
    const std::shared_ptr<gdx::Label>& label,
    overviewscreen::EmpireOverviewCategories overviewPage,
    bool noPad) {
    addStat(icon, label, noPad, [this, overviewPage]() -> std::shared_ptr<basescreen::BaseScreen> {
        if (auto civView = WorldScreenTopBar::resolveSelectedCivView(worldScreen_);
            civView.has_value()) {
            return std::make_shared<overviewscreen::EmpireOverviewScreen>(*civView, overviewPage);
        }
        return nullptr;
    });
}

void WorldScreenTopBarStats::addPerTurnLabel(const std::shared_ptr<gdx::Label>& label) {
    add(label)
        .padRight(padRightBetweenStats)
        .height(static_cast<float>(Constants::defaultFontSize))
        .top();
}

void WorldScreenTopBarStats::update(logic::civilization::Civilization& civInfo) {
    resetScale();

    const models::stats::Stats& nextTurnStats = civInfo.stats.statsForNextTurn;

    goldLabel_->setText(models::translations::tr(civInfo.gold));
    goldPerTurnLabel_->setText(rateLabel(nextTurnStats.gold));

    scienceLabel_->setText(rateLabel(nextTurnStats.science));

    happinessLabel_->setText(getHappinessText(civInfo));

    if (civInfo.getHappiness() < 0) {
        components::extensions::setFontColor(*happinessLabel_, malcontentColor_);
        happinessContainer_->clearChildren();
        happinessContainer_->addActor(malcontentImage_);
    } else {
        components::extensions::setFontColor(*happinessLabel_, happinessColor_);
        happinessContainer_->clearChildren();
        happinessContainer_->addActor(happinessImage_);
    }

    cultureLabel_->setText(getCultureText(civInfo, nextTurnStats));

    faithLabel_->setText(models::translations::tr(civInfo.religionManager.storedFaith));
    faithPerTurnLabel_->setText(rateLabel(nextTurnStats.faith));

    const float stageW = WorldScreenTopBar::resolveStageWidth(worldScreen_, getStage());
    if (stageW > 0.0f) {
        scaleToWidth(stageW);
    }
}

std::string WorldScreenTopBarStats::getCultureText(
    const logic::civilization::Civilization& civInfo,
    const models::stats::Stats& nextTurnStats) {
    std::string cultureString = rateLabel(nextTurnStats.culture);
    // Match Kotlin IEEE-754 Float division by zero (+inf / -inf / NaN) without triggering UB.
    const float cultureNeeded = static_cast<float>(
        civInfo.policies.getCultureNeededForNextPolicy() - civInfo.policies.storedCulture);
    float turnsToNextPolicy = 0.0f;
    if (nextTurnStats.culture == 0.0f) {
        if (cultureNeeded < 0.0f) {
            turnsToNextPolicy = -std::numeric_limits<float>::infinity();
        } else if (cultureNeeded > 0.0f) {
            turnsToNextPolicy = std::numeric_limits<float>::infinity();
        } else {
            turnsToNextPolicy = std::numeric_limits<float>::quiet_NaN();
        }
    } else {
        turnsToNextPolicy = cultureNeeded / nextTurnStats.culture;
    }

    // U+2004: Three-Per-Em Space, U+2009: Thin Space
    constexpr const char* kThreePerEmSpace = "\xE2\x80\x84";
    constexpr const char* kThinSpace = "\xE2\x80\x89";

    if (turnsToNextPolicy <= 0.0f) {
        // Can choose policy right now
        cultureString += std::string(kThreePerEmSpace) + "(!)";
    } else if (nextTurnStats.culture <= 0.0f) {
        // When you start the game, you are not producing any culture
        cultureString += std::string(kThreePerEmSpace) + "(" +
                         components::fonts::Fonts::infinityStr + ")";
    } else {
        const int turnsCeil = static_cast<int>(std::ceil(turnsToNextPolicy));
        cultureString += std::string(kThreePerEmSpace) + "(" +
                         components::fonts::Fonts::turnStr + kThinSpace +
                         models::translations::tr(turnsCeil) + ")";
    }
    return cultureString;
}

std::string WorldScreenTopBarStats::getHappinessText(
    const logic::civilization::Civilization& civInfo) {
    std::string happinessText = models::translations::tr(civInfo.getHappiness());
    const auto& goldenAges = civInfo.goldenAges;
    if (goldenAges.isGoldenAge()) {
        happinessText += models::translations::tr(
            "    {GOLDEN AGE}(" + std::to_string(goldenAges.turnsLeftForCurrentGoldenAge) + ")");
    } else {
        happinessText += " (" + models::translations::tr(goldenAges.storedHappiness) + "/" +
                         models::translations::tr(goldenAges.happinessRequiredForNextGoldenAge()) +
                         ")";
    }
    return happinessText;
}

std::string WorldScreenTopBarStats::rateLabel(float value) {
    // Matches Kotlin Float.roundToInt() (halfway rounds towards +infinity).
    const int rounded = static_cast<int>(std::floor(value + 0.5f));
    // U+00B1: Plus-Minus Sign
    if (rounded == 0) {
        return "\xC2\xB1" "0";
    }
    return components::extensions::toStringSigned(rounded);
}

} // namespace unciv::ui::screens::worldscreen::topbar
