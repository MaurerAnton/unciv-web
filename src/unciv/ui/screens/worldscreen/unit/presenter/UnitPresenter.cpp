#include "unciv/ui/screens/worldscreen/unit/presenter/UnitPresenter.hpp"

#include "gdx/Scene2D.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/ruleset/unit/Promotion.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/fonts/Fonts.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/widgets/UnitIconGroup.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/images/Portrait.hpp"
#include "unciv/view/CivView.hpp"
#include "unciv/view/TileView.hpp"

#include <memory>
#include <utility>

namespace unciv::ui::screens::worldscreen::unit::presenter {

namespace {

std::shared_ptr<components::widgets::UnitIconGroup> createUnitIconGroup(
    const view::MapUnitView& unit, float size) {
    const auto hooks = components::widgets::UnitIconGroup::getRuntimeHooks();
    if (hooks.extractUnitViewData) {
        return std::make_shared<components::widgets::UnitIconGroup>(&unit, size);
    }
    return std::make_shared<components::widgets::UnitIconGroup>(unit.getUnit(), size, true);
}

void clearTableFully(gdx::Table& table) {
    table.clearChildren();
    table.clearActions();
    table.clearListeners();
}

} // namespace

UnitPresenter::UnitPresenter(UnitTable& unitTable, worldscreen::WorldScreen& worldScreen)
    : unitTable_(unitTable), worldScreen_(worldScreen) {}

std::optional<view::MapUnitView> UnitPresenter::selectedUnit() const {
    if (selectedUnits.empty()) {
        return std::nullopt;
    }
    return selectedUnits.front();
}

std::optional<logic::map::HexCoord> UnitPresenter::position() const {
    if (selectedUnits.empty()) {
        return std::nullopt;
    }
    const auto tile = selectedUnits.front().getTile();
    if (!tile) {
        return std::nullopt;
    }
    return tile->position();
}

void UnitPresenter::selectUnit(std::optional<view::MapUnitView> unitView, bool append) {
    if (!append) {
        selectedUnits.clear();
    }
    if (unitView.has_value()) {
        selectedUnits.push_back(std::move(*unitView));
        view::MapUnitView& added = selectedUnits.back();
        if (added.isPreparingParadrop() || added.isPreparingAirSweep()) {
            added.tryResetAction();
        }
    }
    selectedUnitIsSwapping = false;
    selectedUnitIsConnectingRoad = false;
}

void UnitPresenter::selectUnit(const view::MapUnitView* unitView, bool append) {
    if (unitView != nullptr) {
        selectUnit(std::optional<view::MapUnitView>(*unitView), append);
    } else {
        selectUnit(std::nullopt, append);
    }
}

void UnitPresenter::update() {
    if (selectedUnits.empty()) {
        return;
    }
    const view::MapUnitView unit = selectedUnits.front();

    // The unit that was selected, was captured. It exists but is no longer ours.
    const view::CivView* civView = resolveWorldScreenCivView(worldScreen_);
    const bool captured =
        (civView != nullptr) ? (unit.civ() != *civView && !civView->isSpectator()) : false;
    // The unit that was there no longer exists.
    const bool disappeared = unit.hasDisappeared();
    if (captured || disappeared) {
        const RuntimeHooks hooks = getRuntimeHooks();
        if (hooks.selectUnitOnUnitTable) {
            hooks.selectUnitOnUnitTable(unitTable_);
        } else {
            selectUnit();
        }
        markWorldScreenShouldUpdate(worldScreen_, true);
        return;
    }

    // Set texts - this is valid even when it's the same unit, because movement points and health change.
    // Single selected unit:
    if (selectedUnits.size() == 1) {
        if (gdx::Actor* separator = resolveSeparator(unitTable_)) {
            separator->setVisible(true);
        }

        applyUnitTableNameLabelText(unitTable_, buildNameLabelText(unit));

        if (gdx::Label* unitNameLabel = resolveUnitNameLabel(unitTable_)) {
            unitNameLabel->clearListeners();
            components::input::onClick(*unitNameLabel, [this, unit]() {
                if (!resolveWorldScreenCanChangeState(worldScreen_)) {
                    return;
                }
                invokeOpenUnitRenamePopup(worldScreen_, unit, [this, unit]() {
                    if (gdx::Label* label = resolveUnitNameLabel(unitTable_)) {
                        label->setText(buildNameLabelText(unit));
                    }
                    markUnitTableShouldUpdate(unitTable_, true);
                });
            });
        }

        if (gdx::Table* descriptionTable = resolveDescriptionTable(unitTable_)) {
            clearTableFully(*descriptionTable);
            descriptionTable->defaults().pad(2.0f);
            descriptionTable
                ->add(std::string(components::fonts::Fonts::movementStr) +
                      unit.getMovementString())
                .padRight(10.0f);

            const models::ruleset::unit::BaseUnit& baseUnit = unit.getBaseUnit();
            if (!unit.isCivilian()) {
                descriptionTable
                    ->add(std::string(components::fonts::Fonts::strengthStr) +
                          models::translations::tr(baseUnit.strength))
                    .padRight(10.0f);
            }

            if (baseUnit.rangedStrength != 0) {
                descriptionTable
                    ->add(std::string(components::fonts::Fonts::rangedStrengthStr) +
                          models::translations::tr(baseUnit.rangedStrength))
                    .padRight(10.0f);
            }

            if (baseUnit.isRanged()) {
                descriptionTable
                    ->add(std::string(components::fonts::Fonts::rangeStr) +
                          models::translations::tr(unit.getRange()))
                    .padRight(10.0f);
            }

            const int interceptionRange = unit.getInterceptionRange();
            if (interceptionRange > 0) {
                descriptionTable->add(images::ImageGetter::getStatIcon("InterceptRange"))
                    .size(20.0f);
                descriptionTable->add(models::translations::tr(interceptionRange)).padRight(10.0f);
            }

            if (!unit.isCivilian()) {
                auto xpLabel = components::extensions::toLabel("XP");
                components::input::onClick(*xpLabel, [this, unit]() {
                    if (!selectedUnit().has_value()) {
                        return;
                    }
                    invokeOpenPromotionPicker(worldScreen_, unit);
                });
                descriptionTable->add(std::move(xpLabel));
                descriptionTable->add(models::translations::tr(unit.xp()) + "/" +
                                      models::translations::tr(unit.xpForNextPromotion()));
            }

            if (baseUnit.religiousStrength > 0) {
                descriptionTable->add(images::ImageGetter::getStatIcon("ReligiousStrength"))
                    .size(20.0f);
                descriptionTable->add(
                    models::translations::tr(baseUnit.religiousStrength -
                                             unit.religiousStrengthLost()));
            }
        }

        if (gdx::Table* promotionsTable = resolvePromotionsTable(unitTable_)) {
            // The unit has been promoted! Reload promotions!
            if (unit.getPromotionNames().size() != promotionsTable->getChildren().size()) {
                markUnitTableShouldUpdate(unitTable_, true);
            }
        }
    } else { // Multiple selected units
        applyUnitTableNameLabelText(unitTable_, "");
        if (gdx::Table* descriptionTable = resolveDescriptionTable(unitTable_)) {
            clearTableFully(*descriptionTable);
        }
    }
}

void UnitPresenter::updateWhenNeeded() {
    if (selectedUnits.empty()) {
        return;
    }
    const view::MapUnitView unit = selectedUnits.front();

    // Single selected unit
    if (selectedUnits.size() == 1) {
        if (gdx::Table* unitIconHolder = resolveUnitIconHolder(unitTable_)) {
            unitIconHolder->add(createUnitIconGroup(unit, 30.0f)).pad(5.0f);
            components::input::onClick(*unitIconHolder, [this, unit]() {
                invokeOpenCivilopedia(worldScreen_, unit.getBaseUnit().makeLink());
            });
        }

        if (gdx::Table* promotionsTable = resolvePromotionsTable(unitTable_)) {
            for (const models::ruleset::unit::Promotion* promotion : unit.getPromotions()) {
                if (promotion == nullptr) {
                    continue;
                }
                if (!promotion->hasUnique(
                        models::ruleset::unique::UniqueType::NotShownOnWorldScreen)) {
                    promotionsTable
                        ->add(images::ImageGetter::getPromotionPortrait(promotion->name, 20.0f))
                        .padBottom(2.0f);
                }
            }

            for (const auto& [statusKey, status] : unit.getStatusMap()) {
                (void)statusKey;
                bool hidden = false;
                for (const auto& unique : status.uniques) {
                    if (unique.type ==
                        models::ruleset::unique::UniqueType::NotShownOnWorldScreen) {
                        hidden = true;
                        break;
                    }
                }
                if (hidden) {
                    continue;
                }

                auto group = images::ImageGetter::getPromotionPortrait(status.name);
                auto turnsLeftLabel = components::extensions::toLabel(
                    std::to_string(status.turnsLeft) + components::fonts::Fonts::turnStr,
                    gdx::Color::WHITE,
                    8);
                auto turnsLeft = components::extensions::surroundWithCircle(
                    std::move(turnsLeftLabel), 15.0f, true, images::ImageGetter::charcoal());
                if (group && turnsLeft) {
                    group->addActor(turnsLeft);
                    turnsLeft->setPosition(group->getWidth(), 0.0f, gdx::Align::bottomRight);
                }
                promotionsTable->add(std::move(group)).padBottom(2.0f);
            }

            // Since Clear also clears the listeners, we need to re-add them every time.
            components::input::onClick(*promotionsTable, [this, unit]() {
                gdx::Table* promTable = resolvePromotionsTable(unitTable_);
                if (!selectedUnit().has_value() || promTable == nullptr ||
                    promTable->getChildren().empty()) {
                    return;
                }
                invokeOpenPromotionPicker(worldScreen_, unit);
            });
        }
    } else { // Multiple selected units
        if (gdx::Table* unitIconHolder = resolveUnitIconHolder(unitTable_)) {
            for (const auto& selectedUnitView : selectedUnits) {
                unitIconHolder->add(createUnitIconGroup(selectedUnitView, 30.0f)).pad(5.0f);
            }
        }
    }
}

std::string UnitPresenter::buildNameLabelText(const view::MapUnitView& unit) {
    std::string nameLabelText = models::translations::tr(unit.displayName(), true);
    if (unit.unitHealth() < 100) {
        nameLabelText += std::string(" (") + models::translations::tr(unit.unitHealth()) + ")";
    }
    return nameLabelText;
}

} // namespace unciv::ui::screens::worldscreen::unit::presenter
