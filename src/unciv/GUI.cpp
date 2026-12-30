#include "unciv/GUI.hpp"

#include "gdx/Gdx.hpp"

#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv {

namespace {

std::mutex& guiStateMutex() {
    static auto* mtx = new std::mutex();
    return *mtx;
}

GUI::RuntimeHooks& guiHooksSlot() {
    static auto* hooks = new GUI::RuntimeHooks();
    return *hooks;
}

std::optional<bool>& keyboardAvailableCacheSlot() {
    static std::optional<bool> cache = std::nullopt;
    return cache;
}

bool defaultHardwareKeyboardAvailable() {
    switch (gdx::Gdx::app().getType()) {
        case gdx::ApplicationType::Desktop:
        case gdx::ApplicationType::HeadlessDesktop:
        case gdx::ApplicationType::WebGL:
            return true;
        case gdx::ApplicationType::Android:
        case gdx::ApplicationType::iOS:
            return false;
    }
    return false;
}

} // namespace

void GUI::setUpdateWorldOnNextRender() {
    if (!UncivGame::isCurrentInitialized()) {
        return;
    }
    const auto ws = UncivGame::current().worldScreen();
    if (!ws) {
        return;
    }

    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.setWorldScreenShouldUpdate) {
        hooks.setWorldScreenShouldUpdate(*ws, true);
        return;
    }

    const UncivGame::RuntimeHooks gameHooks = UncivGame::getRuntimeHooks();
    if (gameHooks.setWorldScreenShouldUpdate) {
        gameHooks.setWorldScreenShouldUpdate(*ws, true);
    }
}

void GUI::pushScreen(
    std::function<void(const std::shared_ptr<ui::screens::basescreen::BaseScreen>&)>
        onScreenCreated,
    std::function<std::shared_ptr<ui::screens::basescreen::BaseScreen>()> getScreen) {
    UncivGame::current().pushScreen(std::move(onScreenCreated), std::move(getScreen));
}

void GUI::pushScreen(
    std::function<std::shared_ptr<ui::screens::basescreen::BaseScreen>()> getScreen) {
    UncivGame::current().pushScreen(std::move(getScreen));
}

void GUI::resetToWorldScreen() {
    UncivGame::current().resetToWorldScreen();
}

models::metadata::GameSettings& GUI::getSettings() {
    return UncivGame::current().settings;
}

bool GUI::isWorldLoaded() {
    return UncivGame::isCurrentInitialized() && UncivGame::current().worldScreen() != nullptr;
}

bool GUI::isMyTurn() {
    if (!UncivGame::isCurrentInitialized() || !isWorldLoaded()) {
        return false;
    }
    const auto ws = UncivGame::current().worldScreen();
    if (!ws) {
        return false;
    }
    const RuntimeHooks hooks = getRuntimeHooks();
    if (!hooks.isWorldScreenPlayersTurn) {
        return false;
    }
    return hooks.isWorldScreenPlayersTurn(*ws);
}

bool GUI::isAllowedChangeState() {
    ui::screens::worldscreen::WorldScreen& ws = getWorldScreen();
    const RuntimeHooks hooks = getRuntimeHooks();
    if (!hooks.canWorldScreenChangeState) {
        throw std::logic_error("GUI::RuntimeHooks::canWorldScreenChangeState is not registered");
    }
    return hooks.canWorldScreenChangeState(ws);
}

ui::screens::worldscreen::WorldScreen& GUI::getWorldScreen() {
    const auto ws = getWorldScreenPtr();
    return *ws;
}

std::shared_ptr<ui::screens::worldscreen::WorldScreen> GUI::getWorldScreenPtr() {
    const auto ws = UncivGame::current().worldScreen();
    if (!ws) {
        throw std::logic_error("UncivGame::Current.worldScreen is null");
    }
    return ws;
}

std::shared_ptr<ui::screens::worldscreen::WorldScreen> GUI::getWorldScreenIfActive() {
    return UncivGame::current().getWorldScreenIfActive();
}

ui::screens::worldscreen::worldmap::WorldMapHolder& GUI::getMap() {
    ui::screens::worldscreen::WorldScreen& ws = getWorldScreen();
    const RuntimeHooks hooks = getRuntimeHooks();
    if (!hooks.getWorldScreenMapHolder) {
        throw std::logic_error("GUI::RuntimeHooks::getWorldScreenMapHolder is not registered");
    }
    ui::screens::worldscreen::worldmap::WorldMapHolder* mapHolder =
        hooks.getWorldScreenMapHolder(ws);
    if (!mapHolder) {
        throw std::logic_error("WorldScreen::mapHolder is null");
    }
    return *mapHolder;
}

ui::screens::worldscreen::unit::UnitTable& GUI::getUnitTable() {
    ui::screens::worldscreen::WorldScreen& ws = getWorldScreen();
    const RuntimeHooks hooks = getRuntimeHooks();
    if (!hooks.getWorldScreenUnitTable) {
        throw std::logic_error("GUI::RuntimeHooks::getWorldScreenUnitTable is not registered");
    }
    ui::screens::worldscreen::unit::UnitTable* unitTable = hooks.getWorldScreenUnitTable(ws);
    if (!unitTable) {
        throw std::logic_error("WorldScreen::bottomUnitTable is null");
    }
    return *unitTable;
}

logic::civilization::Civilization& GUI::getSelectedPlayer() {
    ui::screens::worldscreen::WorldScreen& ws = getWorldScreen();
    const RuntimeHooks hooks = getRuntimeHooks();
    if (!hooks.getWorldScreenSelectedCiv) {
        throw std::logic_error("GUI::RuntimeHooks::getWorldScreenSelectedCiv is not registered");
    }
    logic::civilization::Civilization* selectedCiv = hooks.getWorldScreenSelectedCiv(ws);
    if (!selectedCiv) {
        throw std::logic_error("WorldScreen::selectedCiv is null");
    }
    return *selectedCiv;
}

void GUI::clearUndoCheckpoints() {
    if (!UncivGame::isCurrentInitialized()) {
        return;
    }
    const auto ws = UncivGame::current().worldScreen();
    if (!ws) {
        return;
    }
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.clearWorldScreenUndoCheckpoints) {
        hooks.clearWorldScreenUndoCheckpoints(*ws);
    }
}

void GUI::openCivilopedia(const std::string& link) {
    if (!UncivGame::isCurrentInitialized()) {
        return;
    }
    const auto activeScreen = UncivGame::current().getScreen();
    if (!activeScreen) {
        return;
    }
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.openScreenCivilopedia) {
        hooks.openScreenCivilopedia(*activeScreen, link);
    }
}

bool GUI::keyboardAvailable() {
    std::function<bool()> probeHook;
    {
        std::lock_guard<std::mutex> lock(guiStateMutex());
        const auto& cache = keyboardAvailableCacheSlot();
        if (cache.has_value()) {
            return *cache;
        }
        // Defer decision if Gdx input is not yet initialized.
        if (!gdx::Gdx::isInitialized()) {
            return false;
        }
        probeHook = guiHooksSlot().isHardwareKeyboardAvailable;
    }

    const bool available = probeHook ? probeHook() : defaultHardwareKeyboardAvailable();

    std::lock_guard<std::mutex> lock(guiStateMutex());
    auto& cache = keyboardAvailableCacheSlot();
    if (!cache.has_value()) {
        cache = available;
    }
    return *cache;
}

void GUI::resetKeyboardAvailableCache() {
    std::lock_guard<std::mutex> lock(guiStateMutex());
    keyboardAvailableCacheSlot().reset();
}

void GUI::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(guiStateMutex());
    guiHooksSlot() = std::move(hooks);
}

GUI::RuntimeHooks GUI::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(guiStateMutex());
    return guiHooksSlot();
}

void GUI::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(guiStateMutex());
    guiHooksSlot() = RuntimeHooks{};
}

} // namespace unciv
