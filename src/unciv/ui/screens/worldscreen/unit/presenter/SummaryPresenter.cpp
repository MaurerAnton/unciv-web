#include "unciv/ui/screens/worldscreen/unit/presenter/SummaryPresenter.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/cityscreen/CityScreen.hpp"

#include <memory>
#include <mutex>
#include <utility>
#include <vector>

namespace unciv::ui::screens::worldscreen::unit::presenter {

namespace {

std::mutex& presenterHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

UnitTablePresenter::RuntimeHooks& presenterHooksSlot() {
    static UnitTablePresenter::RuntimeHooks hooks;
    return hooks;
}

std::shared_ptr<basescreen::BaseScreen> resolveWorldScreenBase(
    worldscreen::WorldScreen& worldScreen) {
    if (!UncivGame::isCurrentInitialized()) {
        return nullptr;
    }
    const auto gameHooks = UncivGame::getRuntimeHooks();
    if (!gameHooks.worldScreenToBaseScreen) {
        return nullptr;
    }
    if (auto ws = UncivGame::current().worldScreen(); ws && ws.get() == &worldScreen) {
        return gameHooks.worldScreenToBaseScreen(ws);
    }
    return nullptr;
}

} // namespace

// ============================================================================
// UnitTablePresenter static runtime hooks & helpers
// ============================================================================

void UnitTablePresenter::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(presenterHooksMutex());
    presenterHooksSlot() = std::move(hooks);
}

UnitTablePresenter::RuntimeHooks UnitTablePresenter::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(presenterHooksMutex());
    return presenterHooksSlot();
}

void UnitTablePresenter::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(presenterHooksMutex());
    presenterHooksSlot() = RuntimeHooks{};
}

worldscreen::WorldScreen* UnitTablePresenter::resolveWorldScreen(UnitTable& unitTable) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getWorldScreen) {
        if (auto* ws = hooks.getWorldScreen(unitTable)) {
            return ws;
        }
    }
    if (UncivGame::isCurrentInitialized()) {
        if (auto ws = UncivGame::current().worldScreen()) {
            return ws.get();
        }
    }
    return nullptr;
}

gdx::Table* UnitTablePresenter::resolveUnitIconHolder(UnitTable& unitTable) {
    const RuntimeHooks hooks = getRuntimeHooks();
    return hooks.getUnitIconHolder ? hooks.getUnitIconHolder(unitTable) : nullptr;
}

gdx::Label* UnitTablePresenter::resolveUnitNameLabel(UnitTable& unitTable) {
    const RuntimeHooks hooks = getRuntimeHooks();
    return hooks.getUnitNameLabel ? hooks.getUnitNameLabel(unitTable) : nullptr;
}

gdx::Table* UnitTablePresenter::resolvePromotionsTable(UnitTable& unitTable) {
    const RuntimeHooks hooks = getRuntimeHooks();
    return hooks.getPromotionsTable ? hooks.getPromotionsTable(unitTable) : nullptr;
}

gdx::Table* UnitTablePresenter::resolveDescriptionTable(UnitTable& unitTable) {
    const RuntimeHooks hooks = getRuntimeHooks();
    return hooks.getDescriptionTable ? hooks.getDescriptionTable(unitTable) : nullptr;
}

gdx::Actor* UnitTablePresenter::resolveCloseButton(UnitTable& unitTable) {
    const RuntimeHooks hooks = getRuntimeHooks();
    return hooks.getCloseButton ? hooks.getCloseButton(unitTable) : nullptr;
}

gdx::Actor* UnitTablePresenter::resolveSeparator(UnitTable& unitTable) {
    const RuntimeHooks hooks = getRuntimeHooks();
    return hooks.getSeparator ? hooks.getSeparator(unitTable) : nullptr;
}

void UnitTablePresenter::markUnitTableShouldUpdate(UnitTable& unitTable, bool value) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.setUnitTableShouldUpdate) {
        hooks.setUnitTableShouldUpdate(unitTable, value);
    }
}

void UnitTablePresenter::applyUnitTableNameLabelText(UnitTable& unitTable,
                                                     const std::string& value) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.setUnitTableNameLabelText) {
        hooks.setUnitTableNameLabelText(unitTable, value);
        return;
    }
    if (gdx::Label* label = resolveUnitNameLabel(unitTable)) {
        if (label->getText() != value) {
            label->setText(value);
            markUnitTableShouldUpdate(unitTable, true);
        }
    }
}

void UnitTablePresenter::invokeUnitTableSelectUnit(UnitTable& unitTable) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.selectUnitOnUnitTable) {
        hooks.selectUnitOnUnitTable(unitTable);
    }
}

bool UnitTablePresenter::resolveWorldScreenCanChangeState(
    const worldscreen::WorldScreen& worldScreen) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.canWorldScreenChangeState) {
        return hooks.canWorldScreenChangeState(worldScreen);
    }
    const auto guiHooks = GUI::getRuntimeHooks();
    if (guiHooks.canWorldScreenChangeState) {
        return guiHooks.canWorldScreenChangeState(worldScreen);
    }
    return false;
}

void UnitTablePresenter::markWorldScreenShouldUpdate(worldscreen::WorldScreen& worldScreen,
                                                     bool value) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.setWorldScreenShouldUpdate) {
        hooks.setWorldScreenShouldUpdate(worldScreen, value);
        return;
    }
    const auto guiHooks = GUI::getRuntimeHooks();
    if (guiHooks.setWorldScreenShouldUpdate) {
        guiHooks.setWorldScreenShouldUpdate(worldScreen, value);
        return;
    }
    const auto gameHooks = UncivGame::getRuntimeHooks();
    if (gameHooks.setWorldScreenShouldUpdate) {
        gameHooks.setWorldScreenShouldUpdate(worldScreen, value);
    }
}

const view::CivView* UnitTablePresenter::resolveWorldScreenCivView(
    worldscreen::WorldScreen& worldScreen) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getWorldScreenCivView) {
        return hooks.getWorldScreenCivView(worldScreen);
    }
    return nullptr;
}

void UnitTablePresenter::invokeOpenCivilopedia(worldscreen::WorldScreen& worldScreen,
                                               const std::string& link) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.openCivilopedia) {
        hooks.openCivilopedia(worldScreen, link);
        return;
    }
    if (auto base = resolveWorldScreenBase(worldScreen)) {
        base->openCivilopedia(link);
        return;
    }
    GUI::openCivilopedia(link);
}

void UnitTablePresenter::invokeOpenCityRenamePopup(worldscreen::WorldScreen& worldScreen,
                                                   view::CityView cityView,
                                                   std::function<void()> actionOnClose) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.openCityRenamePopup) {
        hooks.openCityRenamePopup(worldScreen, std::move(cityView), std::move(actionOnClose));
        return;
    }
    const auto cityHooks = cityscreen::CityScreen::getRuntimeHooks();
    if (cityHooks.openCityRenamePopup) {
        if (auto base = resolveWorldScreenBase(worldScreen)) {
            cityHooks.openCityRenamePopup(*base, std::move(cityView), std::move(actionOnClose));
        }
    }
}

void UnitTablePresenter::invokeOpenUnitRenamePopup(worldscreen::WorldScreen& worldScreen,
                                                   const view::MapUnitView& unit,
                                                   std::function<void()> actionOnClose) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.openUnitRenamePopup) {
        hooks.openUnitRenamePopup(worldScreen, unit, std::move(actionOnClose));
    }
}

void UnitTablePresenter::invokeOpenPromotionPicker(worldscreen::WorldScreen& worldScreen,
                                                   const view::MapUnitView& unit) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.openPromotionPicker) {
        hooks.openPromotionPicker(worldScreen, unit);
    }
}

// ============================================================================
// SummaryPresenter
// ============================================================================

SummaryPresenter::SummaryPresenter(UnitTable& unitTable) : unitTable_(unitTable) {}

void SummaryPresenter::update() {
    if (gdx::Actor* closeButton = resolveCloseButton(unitTable_)) {
        closeButton->setVisible(false);
    }
}

void SummaryPresenter::updateWhenNeeded() {
    gdx::Table* descriptionTable = resolveDescriptionTable(unitTable_);
    gdx::Label* unitNameLabel = resolveUnitNameLabel(unitTable_);
    gdx::Actor* separator = resolveSeparator(unitTable_);

    if (descriptionTable != nullptr) {
        descriptionTable->clearChildren();
        descriptionTable->clearActions();
        descriptionTable->clearListeners();
    }

    if (unitNameLabel != nullptr) {
        unitNameLabel->setText(models::translations::tr("Units"));
    }

    const view::CivView* civView = nullptr;
    if (worldscreen::WorldScreen* ws = resolveWorldScreen(unitTable_)) {
        civView = resolveWorldScreenCivView(*ws);
    }

    const int idleCount = (civView != nullptr) ? view::idleUnitsCount(*civView, true) : 0;
    const int waitingCount = (civView != nullptr) ? view::idleUnitsCount(*civView, false) : 0;

    std::vector<std::string> parts;
    if (idleCount > 0) {
        parts.push_back(
            models::translations::tr(std::string("[") + std::to_string(idleCount) + "] idle"));
    }
    if (waitingCount > 0) {
        parts.push_back(models::translations::tr(std::string("[") + std::to_string(waitingCount) +
                                                 "] skipping"));
    }
    const std::string subText = gdx::str::join(parts, ", ");

    if (!subText.empty()) {
        if (separator != nullptr) {
            separator->setVisible(true);
        }
        if (descriptionTable != nullptr) {
            descriptionTable->add(subText);
        }
    } else {
        if (separator != nullptr) {
            separator->setVisible(false);
        }
    }
}

} // namespace unciv::ui::screens::worldscreen::unit::presenter
