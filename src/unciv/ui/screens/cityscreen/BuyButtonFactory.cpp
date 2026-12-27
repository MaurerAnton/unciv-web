#include "unciv/ui/screens/cityscreen/BuyButtonFactory.hpp"

#include "gdx/Graphics.hpp"
#include "unciv/Constants.hpp"
#include "unciv/models/Religion.hpp"
#include "unciv/models/UncivSound.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/PerpetualConstruction.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/audio/SoundPlayer.hpp"
#include "unciv/ui/components/InputDisabling.hpp"
#include "unciv/ui/components/UncivTooltip.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"
#include "unciv/ui/popups/Popup.hpp"
#include "unciv/ui/screens/cityscreen/CityScreen.hpp"
#include "unciv/utils/Concurrency.hpp"
#include "unciv/view/CityConstructionsView.hpp"
#include "unciv/view/CityView.hpp"
#include "unciv/view/CivView.hpp"

#include <string>
#include <utility>

namespace unciv::ui::screens::cityscreen {

namespace {

std::string religionDisplayNameOrUnknown(const models::Religion* religion) {
    return religion != nullptr ? religion->getReligionDisplayName()
                               : std::string(Constants::unknownCityName);
}

bool religionsDiffer(const models::Religion* lhs, const models::Religion* rhs) {
    if (lhs == nullptr && rhs == nullptr) {
        return false;
    }
    if (lhs == nullptr || rhs == nullptr) {
        return true;
    }
    return *lhs != *rhs;
}

} // namespace

/**
 * Confirmation dialog for purchasing a construction with a given stat currency.
 *
 * Mirrors `BuyButtonFactory.ConfirmBuyPopup` 1:1.
 * Calls `open(true)` from the caller after `std::make_shared` so `shared_from_this` is valid.
 */
class BuyButtonFactory::ConfirmBuyPopup : public popups::Popup {
public:
    ConfirmBuyPopup(CityScreen& cityScreenRef,
                    const models::ruleset::INonPerpetualConstruction& construction,
                    models::stats::Stat stat,
                    int constructionStatBuyCost,
                    std::optional<view::TileView> tile)
        : popups::Popup(cityScreenRef.getStage()) {
        const view::CityView& cityView = cityScreenRef.cityView;
        const int balance = cityView.getStatReserve(stat);
        const models::Religion* majorityReligion = cityView.getMajorityReligion();
        const models::Religion* yourReligion = cityView.viewingCiv().getReligion();
        const bool isBuyingWithFaithForForeignReligion =
            construction.hasUnique(models::ruleset::unique::UniqueType::ReligiousUnit) &&
            !construction.hasUnique(
                models::ruleset::unique::UniqueType::TakeReligionOverBirthCity) &&
            religionsDiffer(majorityReligion, yourReligion);

        addGoodSizedLabel("Currently you have [" + std::to_string(balance) + "] [" +
                          models::stats::StatUtil::name(stat) + "].")
            .padBottom(10.0f)
            .row();
        if (isBuyingWithFaithForForeignReligion) {
            // Earlier tests should forbid this Popup unless both religions are non-null, but to be safe:
            addGoodSizedLabel(
                "You are buying a religious unit in a city that doesn't follow the religion you founded ([" +
                religionDisplayNameOrUnknown(yourReligion) +
                "]). This means that the unit is tied to that foreign religion ([" +
                religionDisplayNameOrUnknown(majorityReligion) + "]) and will be less useful.")
                .row();
            gdx::Cell& warningCell = addGoodSizedLabel(
                "Are you really sure you want to purchase this unit?",
                Constants::headingFontSize);
            if (warningCell.actor) {
                warningCell.actor->setColor(gdx::Color::FIREBRICK);
            }
            warningCell.padBottom(10.0f).row();
        }
        addGoodSizedLabel("Would you like to purchase [" + construction.name + "] for [" +
                          std::to_string(constructionStatBuyCost) + "] [" +
                          models::stats::StatUtil::character(stat) + "]?")
            .row();

        const auto screenAlive = cityScreenRef.aliveToken();
        addCloseButton(
            Constants::cancel,
            components::input::KeyboardBinding::Cancel,
            [&cityScreenRef, screenAlive]() {
                if (screenAlive && screenAlive->load()) {
                    cityScreenRef.updateAsync();
                }
            });

        const gdx::TextButton::TextButtonStyle confirmStyle =
            popups::Popup::getNamedTextButtonStyle("positive");
        addOKButton(
            "Purchase",
            components::input::KeyboardBinding::Confirm,
            confirmStyle,
            [&cityScreenRef,
             screenAlive,
             constructionPtr = &construction,
             stat,
             tile = std::move(tile)]() {
                if (screenAlive && screenAlive->load()) {
                    BuyButtonFactory::purchaseConstruction(
                        cityScreenRef, *constructionPtr, stat, tile);
                }
            });
        equalizeLastTwoButtonWidths();
    }
};

BuyButtonFactory::BuyButtonFactory(CityScreen& cityScreenRef)
    : cityScreen(cityScreenRef),
      aliveToken_(std::make_shared<std::atomic<bool>>(true)) {}

BuyButtonFactory::~BuyButtonFactory() {
    if (aliveToken_) {
        aliveToken_->store(false);
    }
}

bool BuyButtonFactory::hasBuyButtons(const models::ruleset::IConstruction* construction) {
    return !getBuyButtons(construction).empty();
}

std::vector<std::shared_ptr<gdx::TextButton>> BuyButtonFactory::getBuyButtons(
    const models::ruleset::IConstruction* construction) {
    const bool selection =
        cityScreen.getSelectedConstruction() != nullptr || cityScreen.selectedQueueEntry() >= 0;
    if (selection && construction != nullptr &&
        dynamic_cast<const models::ruleset::PerpetualConstruction*>(construction) == nullptr) {
        const auto* nonPerpetual =
            dynamic_cast<const models::ruleset::INonPerpetualConstruction*>(construction);
        if (nonPerpetual == nullptr) {
            return {};
        }
        std::vector<std::shared_ptr<gdx::TextButton>> buttons;
        for (const models::stats::Stat stat : models::stats::StatUtil::statsUsableToBuy()) {
            if (auto button = getBuyButton(nonPerpetual, stat)) {
                buttons.push_back(std::move(button));
            }
        }
        return buttons;
    }
    return {};
}

std::shared_ptr<gdx::TextButton> BuyButtonFactory::getBuyButton(
    const models::ruleset::INonPerpetualConstruction* construction,
    models::stats::Stat stat) {
    if (!models::stats::StatUtil::isUsableToBuy(stat) || construction == nullptr) {
        return nullptr;
    }

    const view::CityView& cityView = cityScreen.cityView;
    auto button = components::extensions::toTextButton("");

    if (!isConstructionPurchaseShown(*construction, stat)) {
        // This can't ever be bought with the given currency.
        // We want one disabled "buy" button without a price for "priceless" buildings such as wonders
        // We don't want such a button when the construction can be bought using a different currency
        if (stat != models::stats::Stat::Gold ||
            cityView.canBePurchasedWithAnyStat(*construction)) {
            return nullptr;
        }
        button->setText(models::translations::tr("Buy"));
        components::extensions::disable(*button);
    } else {
        const auto buyCostOpt = cityView.constructions().getStatBuyCost(*construction, stat);
        if (!buyCostOpt.has_value()) {
            return nullptr;
        }
        const int constructionBuyCost = *buyCostOpt;
        button->setText(models::translations::tr("Buy") + " " +
                        models::translations::tr(constructionBuyCost) +
                        models::stats::StatUtil::character(stat));

        const auto alive = aliveToken_;
        components::input::onActivation(
            *button,
            components::input::KeyboardBinding::BuyConstruction,
            [this, alive, button, construction, stat]() {
                components::extensions::disable(*button);
                if (alive && alive->load()) {
                    buyButtonOnClick(*construction, stat);
                }
            });
        // allow puppets, since isConstructionPurchaseAllowed handles that and exceptions to that rule
        components::extensions::setEnabled(
            *button,
            cityScreen.canChangeState &&
                cityView.constructions().isConstructionPurchaseAllowed(
                    *construction, stat, constructionBuyCost));
        preferredBuyStat_ = stat; // Not very intelligent, but the least common currency "wins"
        if (cityView.constructions().isConstructionPurchaseBlockedByUnit(*construction)) {
            components::addTooltip(*button, "Move unit out of city first", 26.0f, false);
        }
    }

    if (!button->getCells().empty() && button->getCells().front()) {
        button->getCells().front()->pad(5.0f);
    }

    return button;
}

void BuyButtonFactory::buyButtonOnClick(
    const models::ruleset::INonPerpetualConstruction& construction) {
    buyButtonOnClick(construction, preferredBuyStat_);
}

void BuyButtonFactory::buyButtonOnClick(
    const models::ruleset::INonPerpetualConstruction& construction,
    models::stats::Stat stat) {
    const auto* building = dynamic_cast<const models::ruleset::Building*>(&construction);
    if (building == nullptr || !building->hasCreateOneImprovementUnique()) {
        askToBuyConstruction(construction, stat);
        return;
    }
    if (cityScreen.selectedQueueEntry() < 0) {
        cityScreen.startPickTileForCreatesOneImprovement(*building, stat, true);
        return;
    }
    // Buying a UniqueType.CreatesOneImprovement building from queue must pass down
    // the already selected tile, otherwise a new one is chosen from Automation code.
    const view::CityView& cityView = cityScreen.cityView;
    const auto* improvement = cityView.getImprovementToCreate(*building);
    const std::optional<view::TileView> tileForImprovement =
        (improvement != nullptr)
            ? cityView.constructions().getTileForImprovement(improvement->name)
            : std::nullopt;
    askToBuyConstruction(construction, stat, tileForImprovement);
}

void BuyButtonFactory::askToBuyConstruction(
    const models::ruleset::INonPerpetualConstruction& construction,
    std::optional<models::stats::Stat> statOpt,
    std::optional<view::TileView> tile) {
    const models::stats::Stat stat = statOpt.value_or(preferredBuyStat_);
    if (!isConstructionPurchaseShown(construction, stat)) {
        return;
    }
    const view::CityView& cityView = cityScreen.cityView;
    const auto buyCostOpt = cityView.constructions().getStatBuyCost(construction, stat);
    if (!buyCostOpt.has_value()) {
        return;
    }
    const int constructionStatBuyCost = *buyCostOpt;
    if (!cityView.constructions().isConstructionPurchaseAllowed(
            construction, stat, constructionStatBuyCost)) {
        return;
    }

    popups::closeAllPopups(cityScreen);
    auto popup = std::make_shared<ConfirmBuyPopup>(
        cityScreen, construction, stat, constructionStatBuyCost, std::move(tile));
    popup->open(true);
}

bool BuyButtonFactory::isConstructionPurchaseShown(
    const models::ruleset::INonPerpetualConstruction& construction,
    models::stats::Stat stat) const {
    return cityScreen.cityView.canBePurchasedWithStat(construction, stat);
}

void BuyButtonFactory::purchaseConstruction(
    CityScreen& cityScreen,
    const models::ruleset::INonPerpetualConstruction& construction,
    models::stats::Stat stat,
    std::optional<view::TileView> tile) {
    audio::SoundPlayer::play(models::UncivSound(models::stats::StatUtil::purchaseSoundName(stat)));
    view::CityView cityView = cityScreen.cityView;
    const int queueEntry = cityScreen.selectedQueueEntry();
    const auto screenAlive = cityScreen.aliveToken();

    gdx::InputProcessor* inputProcessor = components::InputDisabling::disableInput();
    utils::Concurrency::run(
        [&cityScreen,
         screenAlive,
         cityView,
         constructionPtr = &construction,
         queueEntry,
         stat,
         tile = std::move(tile),
         inputProcessor]() mutable {
            const view::TileView* tilePtr = tile.has_value() ? &(*tile) : nullptr;
            const bool purchased = cityView.constructions().purchaseConstruction(
                *constructionPtr, queueEntry, false, stat, tilePtr);
            utils::Concurrency::runOnGLThread(
                [&cityScreen, screenAlive, cityView, constructionPtr, purchased, inputProcessor]() mutable {
                    components::InputDisabling::setInputProcessor(inputProcessor);
                    if (!screenAlive || !screenAlive->load()) {
                        return;
                    }
                    if (!purchased) {
                        auto failPopup = std::make_shared<popups::Popup>(cityScreen);
                        failPopup
                            ->add(models::translations::tr(
                                "No space available to place [" + constructionPtr->name +
                                "] near [" + cityView.name() + "]"))
                            .row();
                        failPopup->addCloseButton();
                        failPopup->open();
                        return;
                    }
                    const auto* selected = cityScreen.getSelectedConstruction();
                    const bool selectedIsBuildable =
                        (selected != nullptr) && cityView.constructions().isBuildable(*selected);
                    if (cityScreen.selectedQueueEntry() >= 0 || !selectedIsBuildable) {
                        cityScreen.setSelectedQueueEntry(-1);
                        cityScreen.clearSelection();

                        const std::string newName =
                            cityView.constructions().currentConstructionName(); // Once: the queue can change between two reads
                        if (!newName.empty()) {
                            const models::ruleset::IConstruction& newConstruction =
                                cityView.constructions().getConstruction(newName);
                            if (dynamic_cast<const models::ruleset::INonPerpetualConstruction*>(
                                    &newConstruction) != nullptr) {
                                cityScreen.selectConstruction(newConstruction);
                            }
                        }
                    }
                    cityScreen.updateAsync();
                });
        });
}

} // namespace unciv::ui::screens::cityscreen
