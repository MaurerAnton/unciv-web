#pragma once

#include "unciv/ForwardDecls.hpp"

#include <functional>
#include <string>

// Forward declaration for higher-layer view wrapper not yet translated in its upstream package.
namespace unciv::view {
class CityView;
} // namespace unciv::view

namespace unciv::ui::audio {

/**
 * Must be [disposed][dispose].
 * Starts playing an ambience sound for the city when created.
 * Stops playing the ambience sound when [disposed][dispose].
 *
 * Mirrors `com.unciv.ui.audio.CityAmbiencePlayer : Disposable` 1:1.
 */
class CityAmbiencePlayer {
public:
    /**
     * Runtime hook decoupling `CityAmbiencePlayer` from the not-yet-translated
     * `unciv::view::CityView` class.
     */
    struct RuntimeHooks {
        /** Mirrors `cityView.owningCiv().getEra().citySound`. */
        std::function<std::string(const view::CityView& cityView)> getCitySound;
    };

    /**
     * Starts playing the city ambience sound resolved from [cityView] via `RuntimeHooks::getCitySound`.
     */
    explicit CityAmbiencePlayer(const view::CityView& cityView);

    /**
     * Direct engine overload when a `logic::city::City` is available without a `CityView` wrapper.
     */
    explicit CityAmbiencePlayer(const logic::city::City& city);

    /**
     * Direct sound-name overload mirroring the resolved `cityView.owningCiv().getEra().citySound`.
     */
    explicit CityAmbiencePlayer(const std::string& citySound);

    virtual ~CityAmbiencePlayer() = default;

    CityAmbiencePlayer(const CityAmbiencePlayer&) = delete;
    CityAmbiencePlayer& operator=(const CityAmbiencePlayer&) = delete;
    CityAmbiencePlayer(CityAmbiencePlayer&&) = default;
    CityAmbiencePlayer& operator=(CityAmbiencePlayer&&) = default;

    /** Stops playing the city ambience overlay sound (mirrors `Disposable.dispose()`). */
    virtual void dispose();

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static void startAmbience(const std::string& citySound);
};

} // namespace unciv::ui::audio
