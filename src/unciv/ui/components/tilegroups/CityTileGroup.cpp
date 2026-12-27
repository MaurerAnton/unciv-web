#include "unciv/ui/components/tilegroups/CityTileGroup.hpp"

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"

#include <mutex>
#include <utility>

namespace unciv::ui::components::tilegroups {

namespace {

std::mutex& hooksMutex() {
    static std::mutex mtx;
    return mtx;
}

CityTileGroupHooks& hooksSlot() {
    static CityTileGroupHooks hooks;
    return hooks;
}

CityTileGroupHooks currentCityHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    return hooksSlot();
}

std::shared_ptr<gdx::Image> fetchCityTileIcon(const std::string& path) {
    const auto sceneHooks = extensions::getScene2dExtensionsHooks();
    if (sceneHooks.getImage) {
        auto img = sceneHooks.getImage(path);
        if (img) return img;
    }
    auto fallback = std::make_shared<gdx::Image>(
        std::make_shared<gdx::ColorDrawable>(gdx::Color::WHITE));
    fallback->setName(path);
    return fallback;
}

} // namespace

void CityTileGroup::setCityHooks(CityTileGroupHooks hooks) {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = std::move(hooks);
}

CityTileGroupHooks CityTileGroup::getCityHooks() {
    return currentCityHooks();
}

void CityTileGroup::resetCityHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = CityTileGroupHooks{};
}

CityTileGroup::CityTileGroup(view::CityView* cityViewPtr,
                             view::TileView* tileViewPtr,
                             std::shared_ptr<TileSetStrings> tileSetStringsPtr,
                             bool nightMode,
                             bool isSpying)
    : TileGroup(tileViewPtr, std::move(tileSetStringsPtr)),
      cityView(cityViewPtr),
      nightMode_(nightMode),
      isSpying_(isSpying) {}

CityTileGroup::CityTileGroup(view::CityView* cityViewPtr,
                             view::TileView* tileViewPtr,
                             TileSetStrings& tileSetStringsRef,
                             bool nightMode,
                             bool isSpying)
    : TileGroup(tileViewPtr, tileSetStringsRef),
      cityView(cityViewPtr),
      nightMode_(nightMode),
      isSpying_(isSpying) {}

void CityTileGroup::update(view::CivView* viewingCiv) {
    (void)viewingCiv;
    const auto cHooks = currentCityHooks();
    const auto tHooks = currentHooks();

    view::CivView* cityViewingCiv =
        (cityView != nullptr && cHooks.cityViewingCiv) ? cHooks.cityViewingCiv(*cityView) : nullptr;
    TileGroup::update(cityViewingCiv);

    tileState = CityTileState::NONE;
    removeWorkedIcon();
    std::shared_ptr<gdx::Actor> icon;

    auto setDimmed = [&](float factor) {
        if (layerTerrain && tHooks.layerTerrainDim) {
            tHooks.layerTerrainDim(*layerTerrain, (nightMode_ ? 0.25f : 0.5f) * factor);
        }
    };
    auto setUndimmed = [&]() {
        if (nightMode_ && layerTerrain && tHooks.layerTerrainDim) {
            tHooks.layerTerrainDim(*layerTerrain, 0.5f);
        }
    };
    auto setYieldVisible = [&](bool visible) {
        if (layerYield && tHooks.layerYieldSetVisible) {
            tHooks.layerYieldSetVisible(*layerYield, visible);
        }
    };
    auto dimYields = [&](bool dim) {
        if (layerYield && tHooks.layerYieldDim) {
            tHooks.layerYieldDim(*layerYield, dim);
        }
    };

    if (tileView_ != nullptr && cityView != nullptr) {
        const bool sameCiv = cHooks.tileOwnedBySameCivAsCity &&
                             cHooks.tileOwnedBySameCivAsCity(*tileView_, *cityView);
        const bool inRange = cHooks.cityIsInRange && cHooks.cityIsInRange(*cityView, *tileView_);
        const bool worked = cHooks.tileIsWorked && cHooks.tileIsWorked(*tileView_);
        const bool workedByThisCity =
            cHooks.tileWorkingCityEquals && cHooks.tileWorkingCityEquals(*tileView_, *cityView);
        const bool cityCenter = cHooks.tileIsCityCenter && cHooks.tileIsCityCenter(*tileView_);

        if (!sameCiv) {
            // Does not belong to us
            setDimmed(0.6f);
            const bool showYields = UncivGame::isCurrentInitialized()
                ? UncivGame::current().settings.showTileYields
                : false;
            setYieldVisible(showYields);
            dimYields(true);

            // Can be purchased in principle? Add icon.
            if (cHooks.cityCanBuyTile && cHooks.cityCanBuyTile(*cityView, *tileView_)) {
                const int price = cHooks.cityGoldCostOfTile
                    ? cHooks.cityGoldCostOfTile(*cityView, *tileView_)
                    : 0;
                auto label = extensions::toLabel(models::translations::tr(price),
                                                 gdx::Color::WHITE,
                                                 9,
                                                 gdx::Align::center);
                auto image = fetchCityTileIcon("TileIcons/Buy");
                gdx::Image* rawImage = image.get();
                auto group = extensions::toGroup(std::move(image), 26.0f);
                group->setTransform(false);
                extensions::addToCenter(*group, label);
                label->setY(label->getY() - 15.0f);
                icon = std::move(group);

                // Can be purchased now?
                const bool canAfford = cHooks.cityOwningCivHasStatToBuy &&
                                       cHooks.cityOwningCivHasStatToBuy(
                                           *cityView, models::stats::Stat::Gold, price);
                if (!canAfford) {
                    rawImage->setColor(extensions::darken(gdx::Color::WHITE, 0.5f));
                    extensions::setFontColor(*label, gdx::Color::RED);
                } else {
                    tileState = CityTileState::PURCHASABLE;
                }
            }
        } else if (!inRange) {
            // Out of city range
            setDimmed(1.0f);
            dimYields(true);
        } else if (worked && !workedByThisCity) {
            // Worked by another city
            setDimmed(1.0f);
            dimYields(true);
        } else if (cityCenter) {
            // City Center - night mode does not apply to the city tile itself
            icon = fetchCityTileIcon("TileIcons/CityCenter");
            dimYields(false);
        } else if (cHooks.tileGetStats &&
                   cHooks.tileGetStats(*tileView_, cityViewingCiv, *cityView).isEmpty()) {
            // Does not provide yields - do nothing except night-mode dimming
            setUndimmed();
        } else if (cHooks.tileIsBlockaded && cHooks.tileIsBlockaded(*tileView_)) {
            // Blockaded
            icon = fetchCityTileIcon("TileIcons/Blockaded");
            tileState = CityTileState::BLOCKADED;
            setUndimmed();
            dimYields(true);
        } else if (cHooks.tileIsLocked && cHooks.tileIsLocked(*tileView_)) {
            // Locked
            icon = fetchCityTileIcon("TileIcons/Locked");
            tileState = CityTileState::WORKABLE;
            setUndimmed();
            dimYields(false);
        } else if (worked) {
            // Worked
            icon = fetchCityTileIcon("TileIcons/Worked");
            tileState = CityTileState::WORKABLE;
            setUndimmed();
            dimYields(false);
        } else if (cHooks.tileProvidesYield && cHooks.tileProvidesYield(*tileView_)) {
            // Provides yield without worker assigned (isWorked already tested above)
            setUndimmed();
        } else {
            // Not-worked
            icon = fetchCityTileIcon("TileIcons/NotWorked");
            tileState = CityTileState::WORKABLE;
            setUndimmed();
            dimYields(true);
        }
    }

    if (icon) {
        icon->setSize(26.0f, 26.0f);
        // Position absolutely: tile origin (x,y) + tile-local offset.
        icon->setPosition(getX() + getWidth() / 2.0f - icon->getWidth() / 2.0f,
                          getY() + getHeight() * 0.85f - icon->getHeight() / 2.0f);
        addWorkedIcon(std::move(icon));
    }

    // No unit flags and city-buttons inside CityScreen.
    if (layerUnitFlag && tHooks.layerUnitFlagSetVisible) {
        tHooks.layerUnitFlagSetVisible(*layerUnitFlag, false);
    } else if (layerUnitFlag && tHooks.asBaseUnitFlag && tHooks.layerSetVisible) {
        if (auto* base = tHooks.asBaseUnitFlag(layerUnitFlag.get())) {
            tHooks.layerSetVisible(*base, false);
        }
    }

    if (layerCityButton && tHooks.layerCityButtonSetVisible) {
        tHooks.layerCityButtonSetVisible(*layerCityButton, false);
    } else if (layerCityButton && tHooks.asBaseCityButton && tHooks.layerSetVisible) {
        if (auto* base = tHooks.asBaseCityButton(layerCityButton.get())) {
            tHooks.layerSetVisible(*base, false);
        }
    }

    // Pixel art, roads, improvements are dimmed inside CityScreen.
    if (isSpying_) {
        if (layerUnitArt && tHooks.layerUnitArtSetVisible) {
            tHooks.layerUnitArtSetVisible(*layerUnitArt, false);
        } else if (layerUnitArt && tHooks.asBaseUnitArt && tHooks.layerSetVisible) {
            if (auto* base = tHooks.asBaseUnitArt(layerUnitArt.get())) {
                tHooks.layerSetVisible(*base, false);
            }
        }
    } else {
        if (layerUnitArt && tHooks.layerUnitArtDim) {
            tHooks.layerUnitArtDim(*layerUnitArt);
        }
    }

    if (layerFeatures && tHooks.layerFeaturesDim) {
        tHooks.layerFeaturesDim(*layerFeatures);
    }
    if (layerImprovement && tHooks.layerImprovementDim) {
        tHooks.layerImprovementDim(*layerImprovement, true);
    }
}

} // namespace unciv::ui::components::tilegroups
