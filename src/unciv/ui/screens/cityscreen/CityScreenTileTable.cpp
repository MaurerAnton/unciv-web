#include "unciv/ui/screens/cityscreen/CityScreenTileTable.hpp"

#include "unciv/Constants.hpp"
#include "unciv/logic/city/managers/CityExpansionManager.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/models/UncivSound.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/ui/audio/SoundPlayer.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"
#include "unciv/ui/popups/AnimatedMenuPopup.hpp"
#include "unciv/ui/screens/cityscreen/CityScreen.hpp"
#include "unciv/utils/Log.hpp"
#include "unciv/view/CivView.hpp"
#include "unciv/view/GameView.hpp"

#include <algorithm>
#include <cstddef>
#include <deque>
#include <memory>
#include <sstream>
#include <unordered_set>
#include <utility>
#include <vector>

namespace unciv::ui::screens::cityscreen {

namespace {

std::string formatHexCoordList(const std::vector<logic::map::HexCoord>& coords) {
    std::ostringstream oss;
    oss << '[';
    for (std::size_t i = 0; i < coords.size(); ++i) {
        if (i > 0) {
            oss << ", ";
        }
        oss << coords[i].toString();
    }
    oss << ']';
    return oss.str();
}

} // namespace

/**
 * Context menu attached to the Buy Tile button offering bulk purchases of all buyable tiles
 * within each ring up to the city's work range.
 *
 * Mirrors `CityScreenTileTable.TileBuyMenu` 1:1.
 */
class CityScreenTileTable::TileBuyMenu : public popups::AnimatedMenuPopup {
public:
    static std::shared_ptr<TileBuyMenu> create(CityScreenTileTable& owner,
                                               gdx::TextButton& buyTileButton) {
        gdx::Stage* targetStage = owner.getStage();
        if (targetStage == nullptr) {
            targetStage = &owner.cityScreen_.getStage();
        }
        std::shared_ptr<TileBuyMenu> menu(
            new TileBuyMenu(DeferShowTag{}, owner, *targetStage, buyTileButton));
        menu->scheduleCreateAndShow();
        return menu;
    }

    std::shared_ptr<gdx::Table> createContentTable() override {
        const int maxRing = owner_.cityView.getWorkRange();
        std::vector<std::vector<view::TileView>> rings;
        rings.reserve(static_cast<std::size_t>(std::max(0, maxRing) + 1));
        for (int ring = 0; ring <= maxRing; ++ring) {
            // One flood per ring. Includes radius 0 (always empty) and 1 (almost always empty).
            rings.push_back(getBuyableTiles(ring));
        }
        if (rings.empty() || rings.back().size() < 2) {
            return nullptr;
        }

        auto table = AnimatedMenuPopup::createContentTable();
        if (!table) {
            return nullptr;
        }

        const int currentGold = owner_.cityView.viewingCiv().gold();
        table
            ->add(components::extensions::toLabel(
                "Currently you have [" + std::to_string(currentGold) + "] [Gold].",
                gdx::Color::WHITE,
                Constants::defaultFontSize,
                gdx::Align::center))
            .growX()
            .row();

        for (int ring = 0; ring <= maxRing; ++ring) {
            const auto& tiles = rings[static_cast<std::size_t>(ring)];
            if (tiles.empty() ||
                (ring > 0 && tiles.size() == rings[static_cast<std::size_t>(ring - 1)].size())) {
                continue;
            }
            const int cost = getCost(tiles);
            const std::string text =
                "Buy [" + std::to_string(tiles.size()) + "] tiles in ring [" +
                std::to_string(ring) + "] for [" + std::to_string(cost) + "][" +
                models::stats::StatUtil::character(models::stats::Stat::Gold) + "]";
            auto button = getButton(
                text,
                components::input::KeyboardBinding::None,
                [this, ring]() { buyRing(ring); });
            button->setDisabled(!owner_.cityScreen_.canChangeState ||
                                cost > owner_.cityView.viewingCiv().gold());
            table->add(button).row();
        }
        return table;
    }

private:
    TileBuyMenu(DeferShowTag tag,
                CityScreenTileTable& owner,
                gdx::Stage& targetStage,
                gdx::TextButton& buyTileButton)
        : popups::AnimatedMenuPopup(tag, targetStage, buyTileButton),
          owner_(owner) {}

    /**
     * Unowned explored tiles within [ring] that this city can buy, in a valid buying order:
     * those buyable now first, then those reachable only through tiles earlier in the list.
     */
    std::vector<view::TileView> getBuyableTiles(int ring) const {
        std::unordered_set<view::TileView> candidates;
        for (const view::TileView& tile :
             owner_.cityView.getCenterTile().getExploredTilesInDistance(ring)) {
            if (tile.getOwner() == nullptr) {
                candidates.insert(tile); // flood-fillable area
            }
        }

        std::vector<view::TileView> result;
        std::unordered_set<view::TileView> visited;
        std::deque<view::TileView> queue;
        for (const view::TileView& tile : candidates) {
            if (owner_.cityView.canBuyTile(tile)) {
                if (visited.insert(tile).second) {
                    result.push_back(tile); // part that can be bought immediately
                    queue.push_back(tile);
                }
            }
        }

        while (!queue.empty()) {
            const view::TileView tile = queue.front();
            queue.pop_front();
            for (view::TileView* neighborPtr : tile.getNeighbors()) {
                if (neighborPtr == nullptr) {
                    continue;
                }
                const view::TileView& neighbor = *neighborPtr;
                if (candidates.find(neighbor) != candidates.end() &&
                    visited.insert(neighbor).second) {
                    result.push_back(neighbor);
                    queue.push_back(neighbor);
                }
            }
        }
        return result;
    }

    int getCost(const std::vector<view::TileView>& tiles) const {
        int extra = 0;
        int total = 0;
        const view::TileView center = owner_.cityView.getCenterTile();
        for (const view::TileView& tile : tiles) {
            total += owner_.cityView.getGoldCostOfTile(tile, extra);
            if (center.aerialDistanceTo(tile) > 1) {
                ++extra; // ring-1 purchases don't raise tilesClaimed()
            }
        }
        return total;
    }

    void buyRing(int ring) {
        const std::vector<view::TileView> tiles = getBuyableTiles(ring);
        const int soundCount = std::min<int>(static_cast<int>(tiles.size()), 3);

        // Mirrors Kotlin try / catch / finally: sound and CityScreen refresh always run.
        struct FinallyGuard {
            CityScreenTileTable& owner;
            int repeats;
            ~FinallyGuard() {
                audio::SoundPlayer::playRepeated(
                    models::UncivSound(
                        models::stats::StatUtil::purchaseSoundName(models::stats::Stat::Gold)),
                    repeats);
                view::CityView refreshedCity = owner.cityView;
                owner.cityScreen_.getGame().replaceCurrentScreen(
                    [refreshedCity]() -> std::shared_ptr<basescreen::BaseScreen> {
                        return std::make_shared<CityScreen>(refreshedCity);
                    }); // update doesn't redo the tiles
            }
        } guard{owner_, soundCount};

        try {
            for (const view::TileView& tileView : tiles) {
                if (!owner_.cityView.tryBuyTile(tileView)) {
                    break;
                }
            }
        } catch (const logic::city::managers::CityExpansionManager::
                     NotEnoughGoldToBuyTileException&) {
            std::vector<logic::map::HexCoord> loggableTiles;
            loggableTiles.reserve(tiles.size());
            std::vector<logic::map::HexCoord> unbought;
            for (const view::TileView& tile : tiles) {
                const logic::map::HexCoord pos = tile.position();
                loggableTiles.push_back(pos);
                if (tile.getOwner() == nullptr) {
                    unbought.push_back(pos);
                }
            }
            const int restGold =
                (owner_.getCivView() != nullptr) ? owner_.getCivView()->gold()
                                                 : owner_.cityView.viewingCiv().gold();
            utils::Log::debug(
                "TileBuyMenu could not buy all tiles it promised:\n\tTiles to buy = %s\n\tUnbought = %s, rest gold = %s",
                formatHexCoordList(loggableTiles),
                formatHexCoordList(unbought),
                restGold);
        }
    }

    CityScreenTileTable& owner_;
};

CityScreenTileTable::CityScreenTileTable(CityScreen& cityScreenRef)
    : CityScreenTileTable(cityScreenRef, cityScreenRef.cityView) {}

CityScreenTileTable::CityScreenTileTable(CityScreen& cityScreenRef, view::CityView cityViewVal)
    : components::widgets::BasicTileInfo(
          &cityScreenRef,
          &cityViewVal.viewingCiv(),
          &cityScreenRef.cityView,
          cityScreenRef.isSpying,
          "CityScreen/CityScreenTileTable/InnerTable",
          2.0f,
          "CityScreen/CityScreenTileTable/Background"),
      cityView(std::move(cityViewVal)),
      cityScreen_(cityScreenRef) {
    // Rebind base cityView_ to our member instance once constructed.
    cityView_ = &cityView;
}

void CityScreenTileTable::addAdditionalContent(gdx::Table& targetTable,
                                               const view::TileView& tileView) {
    if (cityView.canBuyTile(tileView)) {
        addBuyTileButton(targetTable, tileView);
    }

    addClickableCityReference(targetTable, tileView.owningCity(), "Owned");
    addClickableCityReference(targetTable, tileView.getWorkingCity(), "Worked");

    if (cityView.isWorked(tileView)) {
        if (tileView.isLocked()) {
            addLockOrUnlockButton(targetTable, tileView, "Unlock", &view::CityView::tryUnlockTile);
        } else {
            addLockOrUnlockButton(targetTable, tileView, "Lock", &view::CityView::tryLockTile);
        }
    }

    if (tileView.isCityCenter()) {
        const auto owning = tileView.owningCity();
        const auto otherCityView = owning.has_value() ? owning->tryGetCityView() : std::nullopt;
        if (otherCityView.has_value() && *otherCityView != cityView) {
            auto moveButton = components::extensions::toTextButton("Move to city");
            components::input::onClick(*moveButton, [this, targetCity = *otherCityView]() {
                jumpToCity(targetCity);
            });
            targetTable.add(moveButton);
        }
    }
}

void CityScreenTileTable::addBuyTileButton(gdx::Table& targetTable,
                                           const view::TileView& tileView) {
    const int goldCostOfTile = cityView.getGoldCostOfTile(tileView);
    auto buyTileButton = components::extensions::toTextButton(
        "Buy for [" + std::to_string(goldCostOfTile) + "] gold");
    const view::TileView tileCopy = tileView;
    components::input::onActivation(
        *buyTileButton,
        components::input::KeyboardBinding::BuyTile,
        [this, button = buyTileButton, tileCopy]() {
            components::extensions::disable(*button);
            cityScreen_.askToBuyTile(tileCopy);
        });
    popups::AnimatedMenuPopup::addContextMenu(
        *buyTileButton,
        [this, button = buyTileButton]() -> std::shared_ptr<popups::AnimatedMenuPopup> {
            return TileBuyMenu::create(*this, *button);
        });
    components::extensions::setEnabled(
        *buyTileButton,
        cityScreen_.canChangeState &&
            cityView.viewingCiv().hasStatToBuy(models::stats::Stat::Gold, goldCostOfTile));
    targetTable.add(buyTileButton).padTop(5.0f).row();
}

void CityScreenTileTable::addLockOrUnlockButton(
    gdx::Table& targetTable,
    const view::TileView& tileView,
    const std::string& label,
    bool (view::CityView::*action)(const view::TileView&)) {
    auto lockButton = components::extensions::toTextButton(label);
    const view::TileView tileCopy = tileView;
    components::input::onClick(*lockButton, [this, tileCopy, action]() {
        (cityView.*action)(tileCopy);
        const view::TileView& stableTile = cityView.gameView().getTile(tileCopy);
        update(&stableTile);
        cityScreen_.updateAsync();
    });
    if (!cityScreen_.canChangeState) {
        components::extensions::disable(*lockButton);
    }
    targetTable.add(lockButton).padTop(5.0f).row();
}

void CityScreenTileTable::addClickableCityReference(
    gdx::Table& targetTable,
    const std::optional<view::ForeignCityView>& otherCity,
    const std::string& ref) {
    if (!otherCity.has_value()) {
        return;
    }
    auto label = components::extensions::toLabel(ref + " by [" + otherCity->name() + "]");
    targetTable.add(label).row();
    const auto otherCityView = otherCity->tryGetCityView();
    if (!otherCityView.has_value() || *otherCityView == cityView) {
        return;
    }
    components::input::onClick(*label, [this, targetCity = *otherCityView]() {
        jumpToCity(targetCity);
    });
}

void CityScreenTileTable::jumpToCity(view::CityView otherCityView) {
    cityScreen_.getGame().replaceCurrentScreen(
        [otherCityView]() -> std::shared_ptr<basescreen::BaseScreen> {
            return std::make_shared<CityScreen>(otherCityView);
        });
}

} // namespace unciv::ui::screens::cityscreen
