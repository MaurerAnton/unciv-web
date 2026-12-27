#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/models/ruleset/IConstruction.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/view/TileView.hpp"

#include <atomic>
#include <memory>
#include <optional>
#include <vector>

namespace unciv::ui::screens::cityscreen {

class CityScreen;

/**
 * This class handles everything related to buying constructions. This includes
 * showing and handling `ConfirmBuyPopup` and the actual purchase in `purchaseConstruction`.
 *
 * Mirrors `com.unciv.ui.screens.cityscreen.BuyButtonFactory` 1:1.
 */
class BuyButtonFactory {
public:
    CityScreen& cityScreen;

    explicit BuyButtonFactory(CityScreen& cityScreenRef);
    ~BuyButtonFactory();

    BuyButtonFactory(const BuyButtonFactory&) = delete;
    BuyButtonFactory& operator=(const BuyButtonFactory&) = delete;

    bool hasBuyButtons(const models::ruleset::IConstruction* construction);

    std::vector<std::shared_ptr<gdx::TextButton>> getBuyButtons(
        const models::ruleset::IConstruction* construction);

    /**
     * Ask whether user wants to buy [construction] for [stat].
     *
     * Used from onClick and keyboard dispatch, thus only minimal parameters are passed,
     * and it needs to do all checks and the sound as appropriate.
     */
    void askToBuyConstruction(
        const models::ruleset::INonPerpetualConstruction& construction,
        std::optional<models::stats::Stat> stat = std::nullopt,
        std::optional<view::TileView> tile = std::nullopt);

private:
    class ConfirmBuyPopup;

    std::shared_ptr<gdx::TextButton> getBuyButton(
        const models::ruleset::INonPerpetualConstruction* construction,
        models::stats::Stat stat = models::stats::Stat::Gold);

    void buyButtonOnClick(const models::ruleset::INonPerpetualConstruction& construction,
                          models::stats::Stat stat);
    void buyButtonOnClick(const models::ruleset::INonPerpetualConstruction& construction);

    /** This tests whether the buy button should be shown. */
    bool isConstructionPurchaseShown(
        const models::ruleset::INonPerpetualConstruction& construction,
        models::stats::Stat stat) const;

    /**
     * Called only by askToBuyConstruction's Yes answer - not to be confused with
     * `CityConstructions::purchaseConstruction`.
     * @param tile supports `UniqueType::CreatesOneImprovement`
     */
    static void purchaseConstruction(
        CityScreen& cityScreen,
        const models::ruleset::INonPerpetualConstruction& construction,
        models::stats::Stat stat = models::stats::Stat::Gold,
        std::optional<view::TileView> tile = std::nullopt);

    models::stats::Stat preferredBuyStat_ = models::stats::Stat::Gold; // Used for keyboard buy
    std::shared_ptr<std::atomic<bool>> aliveToken_;
};

} // namespace unciv::ui::screens::cityscreen
