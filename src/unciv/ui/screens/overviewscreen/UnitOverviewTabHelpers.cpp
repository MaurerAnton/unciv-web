#include "unciv/ui/screens/overviewscreen/UnitOverviewTabHelpers.hpp"

#include "gdx/Graphics.hpp"
#include "unciv/GUI.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/map/mapunit/UnitUpgradeManager.hpp"
#include "unciv/models/UnitAction.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/ruleset/unit/Promotion.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/UncivTooltip.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/fonts/Fonts.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/popups/UnitUpgradeMenu.hpp"
#include "unciv/ui/screens/overviewscreen/UnitOverviewTab.hpp"

#include <algorithm>
#include <cstddef>
#include <exception>
#include <mutex>
#include <utility>
#include <vector>

namespace unciv::ui::screens::overviewscreen {

namespace {

std::mutex& unitTabHelpersHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

UnitOverviewTabHelpers::RuntimeHooks& unitTabHelpersHooksSlot() {
    static UnitOverviewTabHelpers::RuntimeHooks hooks;
    return hooks;
}

gdx::Stage& fallbackUnitOverviewStage() {
    static gdx::Stage stage;
    return stage;
}

bool isAllowedChangeStateSafe() {
    if (!GUI::isWorldLoaded()) {
        return true;
    }
    try {
        return GUI::isAllowedChangeState();
    } catch (const std::exception&) {
        return true;
    }
}

gdx::Stage& resolveOverviewStage(EmpireOverviewScreen* overviewScreen,
                                 const UnitOverviewTab& actionContext) {
    const auto hooks = UnitOverviewTabHelpers::getRuntimeHooks();
    if (hooks.getOverviewScreenStage && overviewScreen != nullptr) {
        if (gdx::Stage* st = hooks.getOverviewScreenStage(*overviewScreen)) {
            return *st;
        }
    }
    if (gdx::Stage* st = actionContext.getStage()) {
        return *st;
    }
    return fallbackUnitOverviewStage();
}

} // namespace

void UnitOverviewTabHelpers::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(unitTabHelpersHooksMutex());
    unitTabHelpersHooksSlot() = std::move(hooks);
}

UnitOverviewTabHelpers::RuntimeHooks UnitOverviewTabHelpers::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(unitTabHelpersHooksMutex());
    return unitTabHelpersHooksSlot();
}

void UnitOverviewTabHelpers::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(unitTabHelpersHooksMutex());
    unitTabHelpersHooksSlot() = RuntimeHooks{};
}

void UnitOverviewTabHelpers::showWorldScreenAt(const logic::map::HexCoord& position,
                                               const std::optional<view::MapUnitView>& unit) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.showWorldScreenAt) {
        hooks.showWorldScreenAt(position, unit);
        return;
    }
    if (GUI::isWorldLoaded()) {
        try {
            GUI::resetToWorldScreen();
        } catch (const std::exception&) {
            // WorldScreen hook not yet attached
        }
    }
}

void UnitOverviewTabHelpers::showWorldScreenAt(const view::MapUnitView& unit) {
    if (auto tile = unit.getTile()) {
        showWorldScreenAt(tile->position(), std::optional<view::MapUnitView>(unit));
    }
}

void UnitOverviewTabHelpers::showWorldScreenAt(const view::TileView& tile) {
    showWorldScreenAt(tile.position(), std::nullopt);
}

std::optional<std::string> UnitOverviewTabHelpers::getWorkerActionText(
    const view::MapUnitView& unit) {
    // Mirrors UnitTurnManager.endTurn / UnitGroup.getActionImage logic
    if (!unit.hasMovement()) {
        return std::nullopt;
    }
    if (!unit.canBuildCurrentImprovement()) {
        return std::nullopt;
    }
    return unit.getImprovementInProgress();
}

std::optional<std::string> UnitOverviewTabHelpers::getActionText(const view::MapUnitView& unit) {
    std::optional<std::optional<std::string>> cachedWorkerText;
    auto workerText = [&]() -> const std::optional<std::string>& {
        if (!cachedWorkerText.has_value()) {
            cachedWorkerText = getWorkerActionText(unit);
        }
        return *cachedWorkerText;
    };

    const auto& action = unit.action();
    if (!action.has_value()) {
        return workerText();
    }
    if (unit.isFortified()) {
        return models::UnitActionTypeUtil::value(models::UnitActionType::Fortify);
    }
    if (unit.isGuarding()) {
        return models::UnitActionTypeUtil::value(models::UnitActionType::Guard);
    }
    if (unit.isMoving()) {
        return std::string("Moving");
    }
    if (unit.isAutomated() && workerText().has_value()) {
        return "[" + *workerText() + "] " + components::fonts::Fonts::automateStr;
    }
    return action;
}

std::shared_ptr<gdx::Table> UnitOverviewTabHelpers::getUpgradeTable(
    const view::MapUnitView& unitView,
    UnitOverviewTab& actionContext) {
    std::vector<logic::map::mapunit::PossibleUpgrade> upgrades;
    for (const auto& candidate : unitView.getPossibleUpgrades()) {
        if (candidate.isShownToPlayer() && candidate.upgradedUnit != nullptr) {
            upgrades.push_back(candidate);
        }
    }
    if (upgrades.empty()) {
        return nullptr;
    }

    auto table = std::make_shared<gdx::Table>();
    const bool canEnable =
        actionContext.viewingPlayer.getCiv().isCurrentPlayer() && isAllowedChangeStateSafe();
    UnitOverviewTab* contextPtr = &actionContext;

    for (const auto& upgrade : upgrades) {
        const models::ruleset::unit::BaseUnit& unitToUpgradeTo = *upgrade.upgradedUnit;
        const bool enable = canEnable && unitView.canUpgradeTo(unitToUpgradeTo);
        const std::string selectKey = std::to_string(unitView.id());
        const gdx::Color iconTint =
            enable ? gdx::Color::GREEN : components::extensions::darken(gdx::Color::GREEN, 0.5f);
        auto upgradeIcon = images::ImageGetter::getUnitIcon(unitToUpgradeTo, iconTint);

        components::input::onClick(
            *upgradeIcon,
            [contextPtr, upgradeIcon, unitView, upgrade, enable, selectKey]() {
                if (contextPtr == nullptr) {
                    return;
                }
                gdx::Stage& stage = resolveOverviewStage(contextPtr->overviewScreen, *contextPtr);
                popups::UnitUpgradeMenu::create(
                    stage,
                    *upgradeIcon,
                    unitView,
                    upgrade,
                    enable,
                    /*callbackAfterAnimation=*/false,
                    [contextPtr, selectKey]() {
                        contextPtr->update(/*unitsChanged=*/true);
                        const RuntimeHooks hooks = getRuntimeHooks();
                        if (hooks.selectOverviewEntry && contextPtr->overviewScreen != nullptr) {
                            hooks.selectOverviewEntry(*contextPtr->overviewScreen,
                                                      models::metadata::OverviewCategory::Units,
                                                      selectKey);
                        }
                    });
            });

        components::addTooltip(*upgradeIcon, unitToUpgradeTo.name, 24.0f, false,
                               gdx::Align::topRight, gdx::Align::bottomLeft);
        table->add(std::move(upgradeIcon)).size(28.0f);
    }

    return table;
}

std::optional<std::string> UnitOverviewTabHelpers::getUpgradeSortString(
    const view::MapUnitView& unitView) {
    for (const auto& upgrade : unitView.getPossibleUpgrades()) {
        if (upgrade.isShownToPlayer() && upgrade.upgradedUnit != nullptr) {
            return models::translations::tr(upgrade.upgradedUnit->name, /*hideIcons=*/true);
        }
    }
    return std::nullopt;
}

std::shared_ptr<gdx::Table> UnitOverviewTabHelpers::getPromotionsTable(
    const view::MapUnitView& unitView,
    UnitOverviewTab& actionContext) {
    auto promotionsTable = std::make_shared<gdx::Table>();
    const bool canEnable =
        actionContext.viewingPlayer.getCiv().isCurrentPlayer() && isAllowedChangeStateSafe();
    updatePromotionsTable(*promotionsTable, unitView, canEnable);

    const std::string selectKey = std::to_string(unitView.id());
    UnitOverviewTab* contextPtr = &actionContext;

    components::input::onClick(*promotionsTable, [contextPtr, unitView, canEnable, selectKey]() {
        const bool canPromote = canEnable && unitView.canBePromoted();
        if (!canPromote && unitView.getPromotionNames().empty()) {
            return;
        }
        if (contextPtr == nullptr || contextPtr->overviewScreen == nullptr) {
            return;
        }
        const RuntimeHooks hooks = getRuntimeHooks();
        if (hooks.openPromotionPicker) {
            hooks.openPromotionPicker(
                *contextPtr->overviewScreen,
                unitView,
                [contextPtr, selectKey]() {
                    contextPtr->update();
                    const RuntimeHooks currentHooks = getRuntimeHooks();
                    if (currentHooks.selectOverviewEntry && contextPtr->overviewScreen != nullptr) {
                        currentHooks.selectOverviewEntry(*contextPtr->overviewScreen,
                                                         models::metadata::OverviewCategory::Units,
                                                         selectKey);
                    }
                });
        }
    });

    return promotionsTable;
}

void UnitOverviewTabHelpers::updatePromotionsTable(gdx::Table& table,
                                                   const view::MapUnitView& unitView,
                                                   bool canEnable) {
    table.clearChildren();

    // getPromotions() preserves JSON order matching UnitTable
    const auto promotions = unitView.getPromotions();
    const bool showPromoteStar = unitView.canBePromoted();
    if (!promotions.empty()) {
        const int iconCount = static_cast<int>(promotions.size()) + (showPromoteStar ? 1 : 0);
        const int numberOfLines = (iconCount - 1) / 8 + 1;
        const int promotionsPerLine = (iconCount - 1) / numberOfLines + 1;
        for (std::size_t start = 0; start < promotions.size();
             start += static_cast<std::size_t>(promotionsPerLine)) {
            const std::size_t end =
                (std::min)(promotions.size(), start + static_cast<std::size_t>(promotionsPerLine));
            for (std::size_t idx = start; idx < end; ++idx) {
                if (promotions[idx] != nullptr) {
                    table.add(images::ImageGetter::getPromotionPortrait(promotions[idx]->name));
                }
            }
            if (static_cast<int>(end - start) == promotionsPerLine) {
                table.row();
            }
        }
    }

    if (!showPromoteStar) {
        return;
    }

    auto star = images::ImageGetter::getImage("OtherIcons/Star");
    const bool canPromoteNow =
        canEnable && unitView.hasMovement() && unitView.attacksThisTurn() == 0;
    star->setColor(canPromoteNow ? gdx::Color::GOLDENROD
                                 : components::extensions::darken(gdx::Color::GOLDENROD, 0.25f));
    table.add(std::move(star)).size(24.0f).padLeft(8.0f);
}

} // namespace unciv::ui::screens::overviewscreen
