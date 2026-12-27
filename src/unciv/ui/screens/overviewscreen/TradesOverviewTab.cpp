#include "unciv/ui/screens/overviewscreen/TradesOverviewTab.hpp"

#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/images/Portrait.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"

#include <algorithm>
#include <cstddef>
#include <mutex>
#include <utility>
#include <vector>

namespace unciv::ui::screens::overviewscreen {

namespace {

std::mutex& tradesTabHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

TradesOverviewTab::RuntimeHooks& tradesTabHooksSlot() {
    static TradesOverviewTab::RuntimeHooks hooks;
    return hooks;
}

int indexOfCiv(const std::vector<std::shared_ptr<logic::civilization::Civilization>>& civs,
               const logic::civilization::Civilization& target) {
    for (std::size_t i = 0; i < civs.size(); ++i) {
        if (civs[i].get() == &target) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

int floorMod(int a, int n) {
    if (n <= 0) {
        return 0;
    }
    const int r = a % n;
    return r < 0 ? r + n : r;
}

int maxOurOfferDuration(const logic::civilization::diplomacy::DiplomacyManager& dip) {
    if (dip.trades.empty()) {
        return 0;
    }
    const auto& offers = dip.trades.front().ourOffers;
    if (offers.isEmpty()) {
        return 0;
    }
    int maxDuration = offers[0].duration;
    for (const auto& offer : offers) {
        if (offer.duration > maxDuration) {
            maxDuration = offer.duration;
        }
    }
    return maxDuration;
}

} // namespace

void TradesOverviewTab::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(tradesTabHooksMutex());
    tradesTabHooksSlot() = std::move(hooks);
}

TradesOverviewTab::RuntimeHooks TradesOverviewTab::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(tradesTabHooksMutex());
    return tradesTabHooksSlot();
}

void TradesOverviewTab::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(tradesTabHooksMutex());
    tradesTabHooksSlot() = RuntimeHooks{};
}

TradesOverviewTab::TradesOverviewTab(view::CivView viewingPlayerView, EmpireOverviewScreen* screen)
    : gdx::Table(),
      viewingPlayer(std::move(viewingPlayerView)),
      overviewScreen(screen),
      gameInfo(viewingPlayer.getCiv().gameInfo),
      persistableData(std::make_shared<models::metadata::OverviewTabPersistableData>()) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getGame && overviewScreen != nullptr) {
        game = hooks.getGame(*overviewScreen);
    } else {
        game = UncivGame::currentOrNull();
    }

    defaults().pad(10.0f);

    const auto& civ = viewingPlayer.getCiv();

    std::vector<const logic::civilization::diplomacy::DiplomacyManager*> diplomaciesWithPendingTrade;
    for (const auto& [otherName, dipManager] : civ.diplomacy) {
        (void)otherName;
        const auto* otherCiv = dipManager.getOtherCivOrNull();
        if (otherCiv == nullptr) {
            continue;
        }
        bool hasPending = false;
        for (const auto& req : otherCiv->tradeRequests) {
            if (req.requestingCiv == civ.civID) {
                hasPending = true;
                break;
            }
        }
        if (hasPending) {
            diplomaciesWithPendingTrade.push_back(&dipManager);
        }
    }

    // Pending trades that will be evaluated first are shown at the top:
    // civs take their turns in list order, starting with the one after us
    if (gameInfo != nullptr && !gameInfo->civilizations.empty()) {
        const auto& civs = gameInfo->civilizations;
        const int selfIdx = indexOfCiv(civs, civ);
        const int totalCivs = static_cast<int>(civs.size());
        std::stable_sort(
            diplomaciesWithPendingTrade.begin(),
            diplomaciesWithPendingTrade.end(),
            [&civs, selfIdx, totalCivs](const auto* lhs, const auto* rhs) {
                const int lhsIdx = indexOfCiv(civs, lhs->otherCiv());
                const int rhsIdx = indexOfCiv(civs, rhs->otherCiv());
                return floorMod(lhsIdx - selfIdx, totalCivs) <
                       floorMod(rhsIdx - selfIdx, totalCivs);
            });
    }

    if (!diplomaciesWithPendingTrade.empty()) {
        add(components::extensions::toLabel("Pending trades", gdx::Color::WHITE,
                                            Constants::headingFontSize))
            .padTop(10.0f)
            .row();
    }
    for (const auto* diplomacy : diplomaciesWithPendingTrade) {
        const auto& otherCiv = diplomacy->otherCiv();
        for (const auto& tradeRequest : otherCiv.tradeRequests) {
            if (tradeRequest.requestingCiv == civ.civID) {
                add(createTradeTable(tradeRequest.trade.reverse(), otherCiv)).row();
            }
        }
    }

    std::vector<const logic::civilization::diplomacy::DiplomacyManager*> diplomaciesWithExistingTrade;
    for (const auto& [otherName, dipManager] : civ.diplomacy) {
        (void)otherName;
        if (!dipManager.trades.empty()) {
            diplomaciesWithExistingTrade.push_back(&dipManager);
        }
    }
    std::stable_sort(
        diplomaciesWithExistingTrade.begin(),
        diplomaciesWithExistingTrade.end(),
        [](const auto* lhs, const auto* rhs) {
            return maxOurOfferDuration(*lhs) < maxOurOfferDuration(*rhs);
        });

    if (!diplomaciesWithExistingTrade.empty()) {
        add(components::extensions::toLabel("Current trades", gdx::Color::WHITE,
                                            Constants::headingFontSize))
            .padTop(10.0f)
            .row();
    }
    for (const auto* diplomacy : diplomaciesWithExistingTrade) {
        const auto* otherCiv = diplomacy->getOtherCivOrNull();
        if (otherCiv == nullptr) {
            continue;
        }
        for (const auto& trade : diplomacy->trades) {
            add(createTradeTable(trade, *otherCiv)).row();
        }
    }
}

void TradesOverviewTab::activated(int index,
                                  const std::string& caption,
                                  components::widgets::TabbedPager& /*pager*/) {
    if (caption.empty()) {
        return; // Called from EmpireOverviewScreen.resume()
    }
    const auto& categories = models::metadata::allOverviewCategories();
    if (index < 0 || static_cast<std::size_t>(index) >= categories.size()) {
        return;
    }
    const auto category = categories[static_cast<std::size_t>(index)];
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.setPersistStateLast && overviewScreen != nullptr) {
        hooks.setPersistStateLast(*overviewScreen, category);
    } else if (game != nullptr) {
        game->settings.overview.last = category;
    }
}

std::optional<float> TradesOverviewTab::select(const std::string& /*selection*/) {
    return std::nullopt;
}

float TradesOverviewTab::resolveStageWidth() const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getStage && overviewScreen != nullptr) {
        if (gdx::Stage* st = hooks.getStage(*overviewScreen)) {
            return st->getWidth();
        }
    }
    if (gdx::Stage* st = getStage()) {
        return st->getWidth();
    }
    return 1280.0f;
}

std::shared_ptr<gdx::Table> TradesOverviewTab::createTradeTable(
    const logic::trade::Trade& trade,
    const logic::civilization::Civilization& otherCiv) const {
    auto table = std::make_shared<gdx::Table>();
    const float quarterWidth = resolveStageWidth() / 4.0f;
    table->add(createOffersTable(viewingPlayer.getCiv(), trade.ourOffers,
                                 static_cast<int>(trade.theirOffers.size())))
        .minWidth(quarterWidth)
        .fillY();
    table->add(createOffersTable(otherCiv, trade.theirOffers,
                                 static_cast<int>(trade.ourOffers.size())))
        .minWidth(quarterWidth)
        .fillY();
    return table;
}

std::shared_ptr<gdx::Table> TradesOverviewTab::createOffersTable(
    const logic::civilization::Civilization& civ,
    const logic::trade::TradeOffersList& offersList,
    int numberOfOtherSidesOffers) const {
    auto table = std::make_shared<gdx::Table>();
    table->defaults().pad(10.0f);
    table->setBackground(basescreen::BaseScreen::skinStrings.getUiBackground(
        "OverviewScreen/TradesOverviewTab/OffersTable",
        std::nullopt,
        civ.getNation().getOuterColor().cpy()));

    auto titleTable = std::make_shared<gdx::Table>();
    titleTable->add(images::ImageGetter::getNationPortrait(civ.getNation(), 30.0f)).padRight(5.0f);
    titleTable->add(components::extensions::toLabel(
        civ.civName,
        civ.getNation().getInnerColor(),
        Constants::defaultFontSize,
        gdx::Align::left,
        /*hideIcons=*/true));
    table->add(std::move(titleTable)).row();
    components::extensions::addSeparator(*table);

    for (const auto& offer : offersList) {
        std::string offerText = offer.getOfferText();
        if (offerText.find('\n') == std::string::npos) {
            offerText += "\n";
        }
        table->add(components::extensions::toLabel(
                       offerText,
                       civ.getNation().getInnerColor(),
                       Constants::defaultFontSize,
                       gdx::Align::center))
            .row();
    }

    // Pad with blank lines so both sides of the trade table have equal row counts
    const int extraRows = numberOfOtherSidesOffers - static_cast<int>(offersList.size());
    for (int i = 0; i < extraRows; ++i) {
        table->add(components::extensions::toLabel("\n")).row();
    }
    return table;
}

} // namespace unciv::ui::screens::overviewscreen
