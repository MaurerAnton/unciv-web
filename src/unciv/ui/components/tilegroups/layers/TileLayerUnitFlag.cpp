#include "unciv/ui/components/tilegroups/layers/TileLayerUnitFlag.hpp"

#include "unciv/UncivGame.hpp"
#include "unciv/models/skins/SkinStrings.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/NonTransformGroup.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/tilegroups/TileGroup.hpp"

#include <algorithm>
#include <optional>
#include <string>
#include <vector>

namespace unciv::ui::components::tilegroups::layers {

namespace {

bool unitViewsEqual(const TileLayer::RuntimeHooks& hooks,
                    const view::ForeignMapUnitView* a,
                    const view::ForeignMapUnitView* b) {
    if (a == b) {
        return true;
    }
    if (a == nullptr || b == nullptr) {
        return false;
    }
    if (hooks.unitViewsEqual) {
        return hooks.unitViewsEqual(*a, *b);
    }
    return false;
}

bool foreignCivMatchesViewingCiv(const TileLayer::RuntimeHooks& hooks,
                                 const view::ForeignCivView* unitCiv,
                                 const view::CivView* viewingCiv) {
    if (unitCiv == nullptr || viewingCiv == nullptr) {
        return false;
    }
    if (hooks.foreignCivEqualsCivView) {
        return hooks.foreignCivEqualsCivView(*unitCiv, *viewingCiv);
    }
    if (hooks.getForeignCivName && hooks.getCivViewName) {
        return hooks.getForeignCivName(*unitCiv) == hooks.getCivViewName(*viewingCiv);
    }
    return false;
}

float currentUnitIconOpacity() {
    return UncivGame::isCurrentInitialized() ? UncivGame::current().settings.unitIconOpacity : 1.0f;
}

std::shared_ptr<gdx::Label> createLabelWithFallback(const TileLayer::RuntimeHooks& hooks,
                                                    const std::string& text,
                                                    const gdx::Color& color,
                                                    int fontSize,
                                                    int alignment) {
    if (hooks.createLabel) {
        if (auto lbl = hooks.createLabel(text, color, fontSize, alignment)) {
            return lbl;
        }
    }
    return extensions::toLabel(text, color, fontSize, alignment);
}

} // namespace

TileLayerUnitFlag::TileLayerUnitFlag(TileGroup& tileGroupRef, float sizeVal)
    : TileLayer(tileGroupRef, sizeVal) {}

void TileLayerUnitFlag::clearSlots() {
    if (civilianUnitIcon_.actor) {
        removeOwnedActor(civilianUnitIcon_.actor);
    }
    if (militaryUnitIcon_.actor) {
        removeOwnedActor(militaryUnitIcon_.actor);
    }
}

void TileLayerUnitFlag::setIconPosition(int slot, gdx::Group& icon) const {
    // Centre horizontally; offset vertically per slot (slot 0 = bottom, slot 1 = top)
    icon.setX(tileX + (size - icon.getWidth()) / 2.0f);
    icon.setY(tileY + (size - icon.getHeight()) / 2.0f + (slot == 1 ? 20.0f : -20.0f));
}

TileLayerUnitFlag::IconSlot TileLayerUnitFlag::newUnitIcon(int slot,
                                                           view::ForeignMapUnitView* unit,
                                                           bool isViewableVal,
                                                           const view::CivView* viewingCiv) {
    IconSlot newIcon;

    if (unit != nullptr && isViewableVal) {
        const TileLayer::RuntimeHooks hooks = getRuntimeHooks();
        if (hooks.createUnitIconGroup) {
            newIcon.icon = hooks.createUnitIconGroup(*unit, 30.0f);
            if (newIcon.icon && hooks.unitIconGroupAsGroupShared) {
                newIcon.actor = hooks.unitIconGroupAsGroupShared(newIcon.icon);
            }
        }
        if (!newIcon.actor) {
            newIcon.actor = std::make_shared<NonTransformGroup>();
            newIcon.actor->setSize(30.0f, 30.0f);
        }

        setIconPosition(slot, *newIcon.actor);
        addOwnedActor(newIcon.actor);

        // Display air unit table for carriers/transports
        view::TileView* unitTile = hooks.getUnitTile ? hooks.getUnitTile(*unit) : nullptr;
        if (unitTile != nullptr) {
            const std::vector<view::ForeignMapUnitView*> visibleUnits =
                hooks.getTileViewVisibleUnits ? hooks.getTileViewVisibleUnits(*unitTile)
                                              : std::vector<view::ForeignMapUnitView*>{};
            std::vector<view::ForeignMapUnitView*> airUnits;
            for (view::ForeignMapUnitView* visibleUnit : visibleUnits) {
                if (visibleUnit != nullptr && hooks.isUnitAirUnit &&
                    hooks.isUnitAirUnit(*visibleUnit)) {
                    airUnits.push_back(visibleUnit);
                }
            }

            const bool isCityCenter =
                hooks.isTileViewCityCenter ? hooks.isTileViewCityCenter(*unitTile) : false;
            const bool transportsAnyAir =
                hooks.isUnitTransportTypeOf &&
                std::any_of(airUnits.begin(), airUnits.end(),
                            [&hooks, unit](const view::ForeignMapUnitView* airUnit) {
                                return airUnit != nullptr &&
                                       hooks.isUnitTransportTypeOf(*unit, *airUnit);
                            });

            if (!isCityCenter && transportsAnyAir) {
                auto table = getAirUnitTable(*unit, static_cast<int>(airUnits.size()));
                newIcon.actor->addActor(table);
                table->toBack();
                table->setY(newIcon.actor->getHeight() / 2.0f - table->getHeight() / 2.0f);
                table->setX(newIcon.actor->getWidth() - table->getWidth() * 0.45f);
            }
        }

        view::ForeignCivView* unitCiv = hooks.getUnitCiv ? hooks.getUnitCiv(*unit) : nullptr;
        const bool isOwnUnit = foreignCivMatchesViewingCiv(hooks, unitCiv, viewingCiv);
        const float opacitySetting = currentUnitIconOpacity();

        // Fade out action indicator for own non-idle units
        const bool isIdle = hooks.isUnitIdle ? hooks.isUnitIdle(*unit) : true;
        if (isOwnUnit && !isIdle && opacitySetting == 1.0f && newIcon.icon &&
            hooks.getUnitIconActionGroup) {
            if (gdx::Group* actionGroup = hooks.getUnitIconActionGroup(*newIcon.icon)) {
                actionGroup->getColor().a = 0.5f;
            }
        }

        // Fade out flag for own out-of-moves units
        const bool hasMoves = hooks.unitHasMovement ? hooks.unitHasMovement(*unit) : true;
        if (isOwnUnit && !hasMoves) {
            newIcon.actor->getColor().a = 0.5f * opacitySetting;
        }
    }

    return newIcon;
}

std::shared_ptr<gdx::Table> TileLayerUnitFlag::getAirUnitTable(
    const view::ForeignMapUnitView& unit,
    int airUnitCount) const {
    const TileLayer::RuntimeHooks hooks = getRuntimeHooks();
    view::ForeignCivView* unitCiv = hooks.getUnitCiv ? hooks.getUnitCiv(unit) : nullptr;

    const gdx::Color iconColor = (unitCiv != nullptr && hooks.getForeignCivOuterColor)
                                     ? hooks.getForeignCivOuterColor(*unitCiv).cpy()
                                     : gdx::Color::WHITE;
    const gdx::Color bgColor = (unitCiv != nullptr && hooks.getForeignCivInnerColor)
                                   ? hooks.getForeignCivInnerColor(*unitCiv).cpy()
                                   : gdx::Color::BLACK;

    auto airUnitTable = std::make_shared<gdx::Table>();
    if (hooks.getSkinUiBackground) {
        airUnitTable->setBackground(
            hooks.getSkinUiBackground("WorldScreen/AirUnitTable", std::string(""), bgColor));
    } else {
        models::skins::SkinStrings fallbackSkin;
        airUnitTable->setBackground(
            fallbackSkin.getUiBackground("WorldScreen/AirUnitTable", std::string(""), bgColor));
    }
    airUnitTable->pad(0.0f);
    airUnitTable->defaults().pad(0.0f);
    airUnitTable->setSize(28.0f, 12.0f);

    auto table = std::make_shared<gdx::Table>();

    auto aircraftImage = detail::getImageOrFallback("OtherIcons/Aircraft");
    aircraftImage->setColor(iconColor);
    table->add(aircraftImage).size(8.0f);
    table->add(createLabelWithFallback(
        hooks, models::translations::tr(airUnitCount), iconColor, 10, gdx::Align::center));

    airUnitTable->add(table).expand().center().right();

    return airUnitTable;
}

void TileLayerUnitFlag::selectFlag(const view::ForeignMapUnitView& unitView) {
    widgets::UnitIconGroup* icon = getIcon(unitView);
    if (icon == nullptr) {
        return;
    }
    const TileLayer::RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.selectUnitIcon) {
        hooks.selectUnitIcon(*icon);
    }
}

widgets::UnitIconGroup* TileLayerUnitFlag::getIcon(const view::ForeignMapUnitView& unitView) const {
    const TileLayer::RuntimeHooks hooks = getRuntimeHooks();
    if (civilianUnitIcon_.icon && hooks.getUnitIconUnitView) {
        if (unitViewsEqual(hooks, hooks.getUnitIconUnitView(*civilianUnitIcon_.icon), &unitView)) {
            return civilianUnitIcon_.icon.get();
        }
    }
    if (militaryUnitIcon_.icon && hooks.getUnitIconUnitView) {
        if (unitViewsEqual(hooks, hooks.getUnitIconUnitView(*militaryUnitIcon_.icon), &unitView)) {
            return militaryUnitIcon_.icon.get();
        }
    }
    return nullptr;
}

gdx::Group* TileLayerUnitFlag::getIconActor(const view::ForeignMapUnitView& unitView) const {
    const TileLayer::RuntimeHooks hooks = getRuntimeHooks();
    if (civilianUnitIcon_.icon && hooks.getUnitIconUnitView) {
        if (unitViewsEqual(hooks, hooks.getUnitIconUnitView(*civilianUnitIcon_.icon), &unitView)) {
            return civilianUnitIcon_.actor.get();
        }
    }
    if (militaryUnitIcon_.icon && hooks.getUnitIconUnitView) {
        if (unitViewsEqual(hooks, hooks.getUnitIconUnitView(*militaryUnitIcon_.icon), &unitView)) {
            return militaryUnitIcon_.actor.get();
        }
    }
    return nullptr;
}

void TileLayerUnitFlag::highlightRed() {
    const TileLayer::RuntimeHooks hooks = getRuntimeHooks();
    if (!hooks.highlightUnitIconRed) {
        return;
    }
    if (civilianUnitIcon_.icon) {
        hooks.highlightUnitIconRed(*civilianUnitIcon_.icon);
    }
    if (militaryUnitIcon_.icon) {
        hooks.highlightUnitIconRed(*militaryUnitIcon_.icon);
    }
}

void TileLayerUnitFlag::fillSlots(const view::CivView* viewingCiv) {
    const bool viewable = isViewable(viewingCiv);
    const bool isCivilianShown = viewable;
    const bool isMilitaryShown = viewable;

    const TileLayer::RuntimeHooks hooks = getRuntimeHooks();
    view::TileView* tileView =
        hooks.getTileGroupTileView ? hooks.getTileGroupTileView(tileGroup)
                                   : tileGroup.getTileView();

    view::ForeignMapUnitView* civilianUnit =
        (tileView != nullptr && hooks.getTileViewCivilianUnit)
            ? hooks.getTileViewCivilianUnit(*tileView)
            : nullptr;
    view::ForeignMapUnitView* militaryUnit =
        (tileView != nullptr && hooks.getTileViewMilitaryUnit)
            ? hooks.getTileViewMilitaryUnit(*tileView)
            : nullptr;

    civilianUnitIcon_ = newUnitIcon(0, civilianUnit, isCivilianShown, viewingCiv);
    militaryUnitIcon_ = newUnitIcon(1, militaryUnit, isMilitaryShown, viewingCiv);
}

void TileLayerUnitFlag::doUpdate(const view::CivView* viewingCiv) {
    clearSlots();
    fillSlots(viewingCiv);

    if (viewingCiv != nullptr) {
        const TileLayer::RuntimeHooks hooks = getRuntimeHooks();
        view::TileView* tileView = hooks.getTileGroupTileView
                                       ? hooks.getTileGroupTileView(tileGroup)
                                       : tileGroup.getTileView();
        if (tileView != nullptr && hooks.getTileViewVisibleUnits && hooks.getUnitCiv &&
            hooks.isForeignCivAtWarWith && isViewable(viewingCiv)) {
            const std::vector<view::ForeignMapUnitView*> visibleUnits =
                hooks.getTileViewVisibleUnits(*tileView);
            const bool shouldBeHighlighted = std::any_of(
                visibleUnits.begin(), visibleUnits.end(),
                [&hooks, viewingCiv](const view::ForeignMapUnitView* unit) {
                    if (unit == nullptr) {
                        return false;
                    }
                    view::ForeignCivView* unitCiv = hooks.getUnitCiv(*unit);
                    return unitCiv != nullptr &&
                           hooks.isForeignCivAtWarWith(*unitCiv, *viewingCiv);
                });
            if (shouldBeHighlighted) {
                highlightRed();
            }
        }
    }
}

void TileLayerUnitFlag::reset() {
    clearSlots();
    civilianUnitIcon_.clear();
    militaryUnitIcon_.clear();
}

void TileLayerUnitFlag::determineVisibility() {
    setVisible(!civilianUnitIcon_.empty() || !militaryUnitIcon_.empty());
}

} // namespace unciv::ui::components::tilegroups::layers
