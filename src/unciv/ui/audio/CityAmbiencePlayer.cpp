#include "unciv/ui/audio/CityAmbiencePlayer.hpp"

#include "unciv/UncivGame.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/ui/audio/MusicController.hpp"

#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::ui::audio {

namespace {

std::mutex& cityAmbienceHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

CityAmbiencePlayer::RuntimeHooks& cityAmbienceHooksSlot() {
    static CityAmbiencePlayer::RuntimeHooks hooks;
    return hooks;
}

} // namespace

CityAmbiencePlayer::CityAmbiencePlayer(const view::CityView& cityView) {
    if (!UncivGame::isCurrentInitialized()) {
        return;
    }
    const float volume = UncivGame::current().settings.citySoundsVolume;
    if (volume > 0.0f) {
        const RuntimeHooks hooks = getRuntimeHooks();
        if (!hooks.getCitySound) {
            throw std::logic_error(
                "CityAmbiencePlayer::RuntimeHooks::getCitySound is not registered");
        }
        startAmbience(hooks.getCitySound(cityView));
    }
}

CityAmbiencePlayer::CityAmbiencePlayer(const logic::city::City& city) {
    if (!UncivGame::isCurrentInitialized()) {
        return;
    }
    const float volume = UncivGame::current().settings.citySoundsVolume;
    if (volume > 0.0f && city.civ != nullptr) {
        startAmbience(city.civ->getEra().citySound);
    }
}

CityAmbiencePlayer::CityAmbiencePlayer(const std::string& citySound) {
    startAmbience(citySound);
}

void CityAmbiencePlayer::startAmbience(const std::string& citySound) {
    if (!UncivGame::isCurrentInitialized()) {
        return;
    }
    UncivGame& game = UncivGame::current();
    const float volume = game.settings.citySoundsVolume;
    if (volume > 0.0f && game.musicController != nullptr) {
        game.musicController->playOverlay(
            citySound,
            "sounds",
            volume,
            true,
            true);
    }
}

void CityAmbiencePlayer::dispose() {
    if (UncivGame::isCurrentInitialized() && UncivGame::current().musicController != nullptr) {
        UncivGame::current().musicController->stopOverlay();
    }
}

void CityAmbiencePlayer::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(cityAmbienceHooksMutex());
    cityAmbienceHooksSlot() = std::move(hooks);
}

CityAmbiencePlayer::RuntimeHooks CityAmbiencePlayer::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(cityAmbienceHooksMutex());
    return cityAmbienceHooksSlot();
}

void CityAmbiencePlayer::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(cityAmbienceHooksMutex());
    cityAmbienceHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::audio
