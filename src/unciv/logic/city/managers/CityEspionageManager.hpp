#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::logic::city::managers {

/**
 * Reason why stationed spies are forced to flee from a city back to their hideout.
 *
 * Mirrors `com.unciv.logic.city.managers.SpyFleeReason` 1:1.
 */
enum class SpyFleeReason {
    CityDestroyed = 0,
    CityCaptured = 1,
    CityBought = 2,
    CityTakenOverByMarriage = 3,
    Other = 4
};

inline constexpr std::size_t SPY_FLEE_REASON_COUNT = 5;

/** Companion utilities and JSON serialization helpers for [SpyFleeReason]. */
class SpyFleeReasonUtil {
public:
    static const std::array<SpyFleeReason, SPY_FLEE_REASON_COUNT>& entries();
    static const std::array<SpyFleeReason, SPY_FLEE_REASON_COUNT>& values();
    static const std::string& name(SpyFleeReason reason);
    static int ordinal(SpyFleeReason reason);
    static SpyFleeReason valueOf(std::string_view reasonName);
    static std::optional<SpyFleeReason> safeValueOf(std::string_view reasonName);
    static bool isValid(std::string_view reasonName);
    static const gdx::OrderedSet<std::string>& names();
    static nlohmann::json toJson(SpyFleeReason reason);
    static SpyFleeReason fromJson(const nlohmann::json& j);
};

const std::string& spyFleeReasonName(SpyFleeReason reason);
SpyFleeReason spyFleeReasonValueOf(std::string_view reasonName);
std::optional<SpyFleeReason> spyFleeReasonSafeValueOf(std::string_view reasonName);
std::ostream& operator<<(std::ostream& os, SpyFleeReason reason);
void to_json(nlohmann::json& j, SpyFleeReason reason);
void from_json(const nlohmann::json& j, SpyFleeReason& reason);

/**
 * Transient per-city espionage helper querying stationed spies and evacuating them
 * when a city changes hands or is destroyed.
 *
 * Note: Instance lives in `City`, carries no persisted data (transient, not part of
 * GameInfo serialization).
 *
 * Mirrors `com.unciv.logic.city.managers.CityEspionageManager` 1:1.
 */
class CityEspionageManager {
public:
    /**
     * Optional runtime callbacks decoupling `CityEspionageManager` from complete `City`,
     * `Civilization`, `GameInfo`, `EspionageManager`, and `Spy` definitions so header
     * dependencies remain acyclic.
     *
     * Overlapping callbacks automatically fall back to `CityResources::RuntimeHooks`,
     * `Tile::RuntimeHooks`, `MapUnit::RuntimeHooks`, `Building::RuntimeHooks`, and
     * `GameContext::RuntimeHooks` when left unset here.
     */
    struct RuntimeHooks {
        // --- City ---
        /** Mirrors `city.civ`. */
        std::function<civilization::Civilization*(const City&)> getCityCiv;

        /** Mirrors `city.name`. */
        std::function<std::string(const City&)> getCityName;

        // --- Civilization & GameInfo ---
        /** Mirrors `civ.gameInfo`. */
        std::function<GameInfo*(const civilization::Civilization&)> getCivGameInfo;

        /** Mirrors `gameInfo.civilizations`. */
        std::function<std::vector<civilization::Civilization*>(const GameInfo&)>
            getGameInfoCivilizations;

        /** Mirrors `civInfo.espionageManager.spyList`. */
        std::function<std::vector<models::Spy*>(const civilization::Civilization&)> getCivSpyList;

        /** Mirrors `civInfo.espionageManager.getSpiesInCity(city)`. */
        std::function<std::vector<models::Spy*>(const civilization::Civilization&, const City&)>
            getCivSpiesInCity;

        // --- Spy ---
        /** Mirrors `spy.getCityOrNull()`. */
        std::function<City*(const models::Spy&)> getSpyCityOrNull;

        /** Mirrors `spy.name`. */
        std::function<std::string(const models::Spy&)> getSpyName;

        /** Mirrors `spy.addNotification(notificationString)`. */
        std::function<void(models::Spy&, const std::string& notificationString)> addSpyNotification;

        /** Mirrors `spy.moveTo(destination)`. */
        std::function<void(models::Spy&, City* destination)> moveSpyTo;
    };

    /** Transient back-pointer to the owning [City] (`@Transient lateinit var city: City`). */
    City* city = nullptr;

    CityEspionageManager() = default;
    CityEspionageManager(const CityEspionageManager&) = default;
    CityEspionageManager& operator=(const CityEspionageManager&) = default;
    CityEspionageManager(CityEspionageManager&&) noexcept = default;
    CityEspionageManager& operator=(CityEspionageManager&&) noexcept = default;
    ~CityEspionageManager() = default;

    void setTransients(City& cityRef) noexcept { city = &cityRef; }
    void setTransients(City* cityPtr) noexcept { city = cityPtr; }

    bool isCityInitialized() const noexcept { return city != nullptr; }
    City& getCity();
    const City& getCity() const;

    /** Mirrors `@Readonly fun hasSpyOf(civInfo: Civilization): Boolean`. */
    bool hasSpyOf(const civilization::Civilization& civInfo) const;

    /** Mirrors `@Readonly fun getAllStationedSpies(): List<Spy>`. */
    std::vector<models::Spy*> getAllStationedSpies() const;

    /**
     * Evacuates every stationed spy back to its hideout and notifies its owner with a
     * message describing [reason].
     * Mirrors `fun removeAllPresentSpies(reason: SpyFleeReason)`.
     */
    void removeAllPresentSpies(SpyFleeReason reason);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();
};

} // namespace unciv::logic::city::managers
