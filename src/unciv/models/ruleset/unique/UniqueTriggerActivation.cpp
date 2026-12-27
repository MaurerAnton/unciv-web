#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"

#include "unciv/models/stats/SubStat.hpp"
#include "unciv/models/translations/TranslationCache.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/models/translations/Translations.hpp"
#include "unciv/utils/CollectionExtensions.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <mutex>
#include <ostream>
#include <stdexcept>
#include <utility>

namespace unciv::models::ruleset::unique {

namespace {

// ============================================================================
// Constants mirrored from com.unciv.Constants, CivFlags, DiplomacyFlags, DiplomaticModifiers
// ============================================================================

constexpr std::string_view kThisUnit = "This Unit";
constexpr std::string_view kStringSplitCharacter = "\xE2\x90\x9F"; // U+241F Unit Separator
constexpr std::string_view kBarbarians = "Barbarians";
constexpr std::string_view kUppercaseAll = "All";
constexpr std::string_view kLowercaseAll = "all";
constexpr std::string_view kBarbarianEncampment = "Barbarian encampment";
constexpr std::string_view kAllRoad = "All Road";
constexpr std::string_view kRiver = "River";

constexpr std::string_view kCivFlagCityStateGreatPersonGift = "CityStateGreatPersonGift";
constexpr std::string_view kCivFlagTurnsTillNextDiplomaticVote = "TurnsTillNextDiplomaticVote";
constexpr std::string_view kDiplomacyFlagTilesStolen = "TilesStolen";
constexpr std::string_view kDiplomaticModifierStealingTerritory = "StealingTerritory";

constexpr std::string_view kRadiusTargetPlaceholder = "Every [] unit within [] tiles";

// ============================================================================
// Thread-safe runtime hook storage
// ============================================================================

std::mutex& activationHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

UniqueTriggerActivation::RuntimeHooks& activationHooksSlot() {
    static UniqueTriggerActivation::RuntimeHooks hooks;
    return hooks;
}

UniqueTriggerActivation::RuntimeHooks currentActivationHooks() {
    std::lock_guard<std::mutex> lock(activationHooksMutex());
    return activationHooksSlot();
}

// ============================================================================
// Parsing, math, and RNG helpers matching Kotlin stdlib semantics 1:1
// ============================================================================

int parseIntStrict(std::string_view text) {
    const auto parsed = gdx::str::toIntOrNull(text);
    if (!parsed.has_value()) {
        throw std::invalid_argument("Invalid integer parameter: " + std::string(text));
    }
    return *parsed;
}

float parseFloatStrict(std::string_view text) {
    const auto parsed = gdx::str::toFloatOrNull(text);
    if (!parsed.has_value()) {
        throw std::invalid_argument("Invalid float parameter: " + std::string(text));
    }
    return *parsed;
}

/** Exact mirror of Kotlin's `Double.roundToInt()` (Java `Math.round` / floor(x + 0.5)). */
int kotlinRoundToInt(double value) {
    if (std::isnan(value)) {
        throw std::invalid_argument("Cannot round NaN value to Int");
    }
    if (value > static_cast<double>(std::numeric_limits<int>::max())) {
        return std::numeric_limits<int>::max();
    }
    if (value < static_cast<double>(std::numeric_limits<int>::min())) {
        return std::numeric_limits<int>::min();
    }
    return static_cast<int>(std::floor(value + 0.5));
}

int randomInClosedRange(gdx::Random& rng, int minVal, int maxVal) {
    if (minVal >= maxVal) {
        return minVal;
    }
    if (maxVal < std::numeric_limits<int>::max()) {
        return rng.nextInt(minVal, maxVal + 1);
    }
    const std::uint64_t span =
        static_cast<std::uint64_t>(static_cast<std::int64_t>(maxVal) -
                                   static_cast<std::int64_t>(minVal)) +
        1ULL;
    const std::uint64_t raw = static_cast<std::uint64_t>(rng.nextLong());
    return static_cast<int>(static_cast<std::int64_t>(minVal) +
                            static_cast<std::int64_t>(raw % span));
}

bool isAllKeyword(std::string_view value) noexcept {
    return value == kUppercaseAll || value == kLowercaseAll;
}

// ============================================================================
// Safe hook resolution helpers with GameContext / Unique fallbacks
// ============================================================================

logic::GameInfo* resolveCivGameInfo(
    const logic::civilization::Civilization* civ,
    const UniqueTriggerActivation::RuntimeHooks& hooks) {
    if (civ == nullptr) return nullptr;
    if (hooks.getCivGameInfo) return hooks.getCivGameInfo(civ);
    const auto gcHooks = GameContext::getRuntimeHooks();
    if (gcHooks.getCivGameInfo) return gcHooks.getCivGameInfo(civ);
    return nullptr;
}

Ruleset* resolveCivRuleset(
    const logic::civilization::Civilization* civ,
    const UniqueTriggerActivation::RuntimeHooks& hooks) {
    logic::GameInfo* gi = resolveCivGameInfo(civ, hooks);
    if (gi == nullptr || !hooks.getGameInfoRuleset) return nullptr;
    return hooks.getGameInfoRuleset(gi);
}

logic::civilization::Civilization* resolveCityCiv(
    const logic::city::City* city,
    const UniqueTriggerActivation::RuntimeHooks& hooks) {
    if (city == nullptr) return nullptr;
    if (hooks.getCityCiv) return hooks.getCityCiv(city);
    const auto gcHooks = GameContext::getRuntimeHooks();
    if (gcHooks.getCityCiv) return gcHooks.getCityCiv(city);
    return nullptr;
}

logic::map::tile::Tile* resolveCityCenterTile(
    const logic::city::City* city,
    const UniqueTriggerActivation::RuntimeHooks& hooks) {
    if (city == nullptr) return nullptr;
    if (hooks.getCityCenterTile) return hooks.getCityCenterTile(city);
    const auto gcHooks = GameContext::getRuntimeHooks();
    if (gcHooks.getCityCenterTileOrNull) return gcHooks.getCityCenterTileOrNull(city);
    return nullptr;
}

logic::civilization::Civilization* resolveUnitCiv(
    const logic::map::mapunit::MapUnit* unit,
    const UniqueTriggerActivation::RuntimeHooks& hooks) {
    if (unit == nullptr) return nullptr;
    if (hooks.getUnitCiv) return hooks.getUnitCiv(unit);
    const auto gcHooks = GameContext::getRuntimeHooks();
    if (gcHooks.getUnitCiv) return gcHooks.getUnitCiv(unit);
    return nullptr;
}

logic::map::tile::Tile* resolveUnitCurrentTile(
    const logic::map::mapunit::MapUnit* unit,
    const UniqueTriggerActivation::RuntimeHooks& hooks) {
    if (unit == nullptr) return nullptr;
    if (hooks.getUnitCurrentTile) return hooks.getUnitCurrentTile(unit);
    const auto gcHooks = GameContext::getRuntimeHooks();
    if (gcHooks.getUnitTile) {
        if (!gcHooks.unitHasTile || gcHooks.unitHasTile(unit)) {
            return gcHooks.getUnitTile(unit);
        }
    }
    return nullptr;
}

logic::city::City* resolveTileCity(
    const logic::map::tile::Tile* tile,
    const UniqueTriggerActivation::RuntimeHooks& hooks) {
    if (tile == nullptr) return nullptr;
    if (hooks.getTileCity) return hooks.getTileCity(tile);
    const auto gcHooks = GameContext::getRuntimeHooks();
    if (gcHooks.getTileCity) return gcHooks.getTileCity(tile);
    return nullptr;
}

logic::city::City* resolveTileOwningCity(
    const logic::map::tile::Tile* tile,
    const UniqueTriggerActivation::RuntimeHooks& hooks) {
    if (tile == nullptr) return nullptr;
    if (hooks.getTileOwningCity) return hooks.getTileOwningCity(tile);
    return resolveTileCity(tile, hooks);
}

std::string resolveCivId(
    const logic::civilization::Civilization* civ,
    const UniqueTriggerActivation::RuntimeHooks& hooks) {
    if (civ == nullptr) return "";
    if (hooks.getCivId) return hooks.getCivId(civ);
    const auto gcHooks = GameContext::getRuntimeHooks();
    if (gcHooks.getCivId) {
        if (auto id = gcHooks.getCivId(civ)) return *id;
    }
    if (hooks.getCivName) return hooks.getCivName(civ);
    return "";
}

std::string resolveCityId(
    const logic::city::City* city,
    const UniqueTriggerActivation::RuntimeHooks& hooks) {
    if (city == nullptr) return "";
    if (hooks.getCityId) return hooks.getCityId(city);
    const auto gcHooks = GameContext::getRuntimeHooks();
    if (gcHooks.getCityId) {
        if (auto id = gcHooks.getCityId(city)) return *id;
    }
    return "";
}

std::string resolveUnitName(
    const logic::map::mapunit::MapUnit* unit,
    const UniqueTriggerActivation::RuntimeHooks& hooks) {
    if (unit == nullptr) return "";
    if (hooks.getUnitName) return hooks.getUnitName(unit);
    const auto gcHooks = GameContext::getRuntimeHooks();
    if (gcHooks.getUnitName) return gcHooks.getUnitName(unit);
    return "";
}

int resolveUnitId(
    const logic::map::mapunit::MapUnit* unit,
    const UniqueTriggerActivation::RuntimeHooks& hooks) {
    if (unit == nullptr || !hooks.getUnitId) return TriggerNotificationAction::NO_UNIT_ID;
    return hooks.getUnitId(unit);
}

TriggerHexCoord resolveTilePosition(
    const logic::map::tile::Tile* tile,
    const UniqueTriggerActivation::RuntimeHooks& hooks) {
    if (tile != nullptr && hooks.getTilePosition) {
        return hooks.getTilePosition(tile);
    }
    return TriggerHexCoord{};
}

TriggerHexCoord resolveCityLocation(
    const logic::city::City* city,
    const UniqueTriggerActivation::RuntimeHooks& hooks) {
    if (city != nullptr) {
        if (hooks.getCityLocation) {
            return hooks.getCityLocation(city);
        }
        if (auto* centerTile = resolveCityCenterTile(city, hooks)) {
            return resolveTilePosition(centerTile, hooks);
        }
    }
    return TriggerHexCoord{};
}

std::int32_t resolveTilePositionHash(
    const logic::map::tile::Tile* tile,
    const UniqueTriggerActivation::RuntimeHooks& hooks) {
    if (tile == nullptr) return 0;
    if (hooks.getTilePositionHash) {
        if (auto h = hooks.getTilePositionHash(tile)) return *h;
    }
    const auto gcHooks = GameContext::getRuntimeHooks();
    if (gcHooks.getTilePositionHash) {
        if (auto h = gcHooks.getTilePositionHash(tile)) return *h;
    }
    if (hooks.getTilePosition) {
        return hooks.getTilePosition(tile).hashCode();
    }
    const auto addr = reinterpret_cast<std::uintptr_t>(tile);
    const auto u64 = static_cast<std::uint64_t>(addr);
    return static_cast<std::int32_t>(u64 ^ (u64 >> 32U));
}

GameContext resolveUnitState(
    logic::map::mapunit::MapUnit* unit,
    const UniqueTriggerActivation::RuntimeHooks& hooks) {
    if (unit != nullptr && hooks.getUnitState) {
        return hooks.getUnitState(unit);
    }
    return GameContext(unit);
}

GameContext resolveCivState(
    logic::civilization::Civilization* civ,
    const UniqueTriggerActivation::RuntimeHooks& hooks) {
    if (civ != nullptr && hooks.getCivState) {
        return hooks.getCivState(civ);
    }
    return GameContext(civ);
}

GameContext resolveCityState(
    logic::city::City* city,
    const UniqueTriggerActivation::RuntimeHooks& hooks) {
    if (city != nullptr && hooks.getCityState) {
        return hooks.getCityState(city);
    }
    return GameContext(city);
}

const stats::GameResource* resolveGameResource(
    const Ruleset* ruleset,
    const std::string& resourceName,
    const UniqueTriggerActivation::RuntimeHooks& hooks) {
    if (hooks.getRulesetGameResource) {
        return hooks.getRulesetGameResource(ruleset, resourceName);
    }
    if (auto stat = stats::StatUtil::safeValueOf(resourceName)) {
        return &stats::GameResource::fromStat(*stat);
    }
    if (auto subStat = stats::SubStatUtil::safeValueOf(resourceName)) {
        return &stats::GameResource::fromSubStat(*subStat);
    }
    return nullptr;
}

bool resolveIsGameResourceStockpiled(
    const Ruleset* ruleset,
    const stats::GameResource* resource,
    const std::string& resourceName,
    const UniqueTriggerActivation::RuntimeHooks& hooks) {
    if (resource == nullptr) return false;
    if (!resource->isTileResource()) return true;
    if (hooks.isGameResourceStockpiled) {
        return hooks.isGameResourceStockpiled(resource);
    }
    if (hooks.getRulesetTileResource && hooks.isTileResourceStockpiled) {
        if (const auto* tileRes = hooks.getRulesetTileResource(ruleset, resourceName)) {
            return hooks.isTileResourceStockpiled(tileRes);
        }
    }
    return false;
}

std::optional<int> resolveCountableAmount(
    std::string_view parameter,
    const GameContext& gameContext,
    const UniqueTriggerActivation::RuntimeHooks& hooks) {
    if (hooks.getCountableAmount) {
        return hooks.getCountableAmount(parameter, gameContext);
    }
    const auto uHooks = Unique::getRuntimeHooks();
    if (uHooks.getCountableAmount) {
        return uHooks.getCountableAmount(parameter, gameContext);
    }
    return std::nullopt;
}

float resolveSpeedStatCostModifier(
    const logic::civilization::Civilization* civ,
    stats::Stat stat,
    const UniqueTriggerActivation::RuntimeHooks& hooks) {
    if (hooks.getSpeedStatCostModifier) {
        return hooks.getSpeedStatCostModifier(civ, stat);
    }
    return 1.0f;
}

float resolveSpeedModifier(
    const logic::civilization::Civilization* civ,
    const UniqueTriggerActivation::RuntimeHooks& hooks) {
    if (hooks.getSpeedModifier) {
        return hooks.getSpeedModifier(civ);
    }
    return 1.0f;
}

TriggerNotificationAction makeMapUnitAction(
    const logic::map::mapunit::MapUnit* unit,
    const UniqueTriggerActivation::RuntimeHooks& hooks) {
    const logic::map::tile::Tile* unitTile = resolveUnitCurrentTile(unit, hooks);
    return TriggerNotificationAction::makeMapUnit(
        resolveTilePosition(unitTile, hooks),
        resolveUnitId(unit, hooks));
}

std::vector<TriggerNotificationAction> makeMapUnitActions(
    const std::vector<logic::map::mapunit::MapUnit*>& units,
    const UniqueTriggerActivation::RuntimeHooks& hooks) {
    std::vector<TriggerNotificationAction> actions;
    actions.reserve(units.size());
    for (const auto* u : units) {
        if (u != nullptr) {
            actions.push_back(makeMapUnitAction(u, hooks));
        }
    }
    return actions;
}

std::vector<TriggerNotificationAction> makeTileLocationActions(
    const logic::map::tile::Tile* tile,
    const UniqueTriggerActivation::RuntimeHooks& hooks) {
    std::vector<TriggerNotificationAction> actions;
    if (tile != nullptr) {
        actions.push_back(TriggerNotificationAction::makeLocation(resolveTilePosition(tile, hooks)));
    }
    return actions;
}

std::vector<TriggerNotificationAction> makeCityLocationActions(
    const std::vector<logic::city::City*>& cities,
    const UniqueTriggerActivation::RuntimeHooks& hooks) {
    std::vector<TriggerNotificationAction> actions;
    actions.reserve(cities.size());
    for (const auto* c : cities) {
        if (c != nullptr) {
            actions.push_back(
                TriggerNotificationAction::makeLocation(resolveCityLocation(c, hooks)));
        }
    }
    return actions;
}

void sendNotification(
    logic::civilization::Civilization* civ,
    const std::string& text,
    const std::vector<TriggerNotificationAction>& actions,
    TriggerNotificationCategory category,
    const std::vector<std::string>& icons,
    const UniqueTriggerActivation::RuntimeHooks& hooks) {
    if (civ != nullptr && hooks.addNotification) {
        hooks.addNotification(civ, text, actions, category, icons);
    }
}

std::optional<int> computeMaxNumberBuildableLimit(
    const unit::BaseUnit* civUnit,
    const UniqueTriggerActivation::RuntimeHooks& hooks) {
    if (civUnit == nullptr || !hooks.getBaseUnitMatchingUniques) {
        return std::nullopt;
    }
    const auto uniques = hooks.getBaseUnitMatchingUniques(
        civUnit, UniqueType::MaxNumberBuildable, GameContext::emptyState());
    std::optional<int> minLimit;
    for (const auto& u : uniques) {
        if (u.params.empty()) continue;
        const int val = parseIntStrict(u.params[0]);
        if (!minLimit.has_value() || val < *minLimit) {
            minLimit = val;
        }
    }
    return minLimit;
}

int countCivUnitsByName(
    const logic::civilization::Civilization* civ,
    const std::string& targetName,
    const UniqueTriggerActivation::RuntimeHooks& hooks) {
    if (civ == nullptr || !hooks.getCivUnits) return 0;
    int count = 0;
    for (const auto* u : hooks.getCivUnits(civ)) {
        if (u != nullptr && resolveUnitName(u, hooks) == targetName) {
            ++count;
        }
    }
    return count;
}

logic::map::mapunit::MapUnit* placeFreeUnitForCiv(
    logic::civilization::Civilization* civ,
    const unit::BaseUnit* civUnit,
    logic::city::City* relevantCity,
    logic::city::City* chosenCity,
    logic::map::tile::Tile* tilePtr,
    const UniqueTriggerActivation::RuntimeHooks& hooks) {
    const bool hasCities = hooks.getCivCities && !hooks.getCivCities(civ).empty();
    if (relevantCity != nullptr || (tilePtr == nullptr && hasCities)) {
        return hooks.addUnitToCiv ? hooks.addUnitToCiv(civ, civUnit, chosenCity) : nullptr;
    }
    if (tilePtr != nullptr) {
        return hooks.placeUnitNearTileForCiv
            ? hooks.placeUnitNearTileForCiv(civ, resolveTilePosition(tilePtr, hooks), civUnit)
            : nullptr;
    }
    if (hooks.getCivUnits) {
        const auto units = hooks.getCivUnits(civ);
        if (!units.empty() && units.front() != nullptr) {
            const auto* firstTile = resolveUnitCurrentTile(units.front(), hooks);
            return hooks.placeUnitNearTileForCiv
                ? hooks.placeUnitNearTileForCiv(
                      civ, resolveTilePosition(firstTile, hooks), civUnit)
                : nullptr;
        }
    }
    return nullptr;
}

std::vector<logic::city::City*> computeApplicableCities(
    logic::civilization::Civilization* civ,
    logic::city::City* relevantCity,
    const std::string& cityFilter,
    const UniqueTriggerActivation::RuntimeHooks& hooks) {
    std::vector<logic::city::City*> result;
    if (cityFilter == "in this city") {
        if (relevantCity != nullptr) {
            result.push_back(relevantCity);
        }
        return result;
    }
    if (civ != nullptr && hooks.getCivCities && hooks.cityMatchesInFilter) {
        for (auto* c : hooks.getCivCities(civ)) {
            if (c != nullptr && hooks.cityMatchesInFilter(c, cityFilter)) {
                result.push_back(c);
            }
        }
    }
    return result;
}

bool checkHasRulesetPromotion(
    const Ruleset* ruleset,
    const std::string& promotionName,
    const UniqueTriggerActivation::RuntimeHooks& hooks) {
    if (ruleset == nullptr) return false;
    if (hooks.hasRulesetPromotion) {
        return hooks.hasRulesetPromotion(ruleset, promotionName);
    }
    if (hooks.getRulesetPromotion) {
        return hooks.getRulesetPromotion(ruleset, promotionName) != nullptr;
    }
    return false;
}

bool checkHasRulesetTechnology(
    const Ruleset* ruleset,
    const std::string& techName,
    const UniqueTriggerActivation::RuntimeHooks& hooks) {
    if (ruleset == nullptr) return false;
    if (hooks.hasRulesetTechnology) {
        return hooks.hasRulesetTechnology(ruleset, techName);
    }
    if (hooks.getRulesetTechnologies && hooks.getTechName) {
        for (const auto* t : hooks.getRulesetTechnologies(ruleset)) {
            if (t != nullptr && hooks.getTechName(t) == techName) {
                return true;
            }
        }
    }
    return false;
}

UniqueTriggerExecutors::RuntimeHooks buildEffectiveExecutorHooks(
    const UniqueTriggerActivation::RuntimeHooks& actHooks) {
    UniqueTriggerExecutors::RuntimeHooks eff = UniqueTriggerExecutors::getRuntimeHooks();
    if (!eff.getCivGameInfo) eff.getCivGameInfo = actHooks.getCivGameInfo;
    if (!eff.getCivilizations) eff.getCivilizations = actHooks.getCivilizations;
    if (!eff.isMajorCiv) eff.isMajorCiv = actHooks.isMajorCiv;
    if (!eff.getKnownCivs) eff.getKnownCivs = actHooks.getCivKnownCivs;
    if (!eff.knowsCiv) eff.knowsCiv = actHooks.civKnowsCiv;
    if (!eff.getCivName) eff.getCivName = actHooks.getCivName;
    if (!eff.addNotification) eff.addNotification = actHooks.addNotification;
    return eff;
}

} // namespace

// ============================================================================
// Companion enum utilities
// ============================================================================

const std::string& triggerAlertTypeName(TriggerAlertType type) {
    static const std::string kEvent = "Event";
    static const std::string kTilesStolen = "TilesStolen";
    switch (type) {
        case TriggerAlertType::Event: return kEvent;
        case TriggerAlertType::TilesStolen: return kTilesStolen;
    }
    return kEvent;
}

std::ostream& operator<<(std::ostream& os, TriggerAlertType type) {
    return os << triggerAlertTypeName(type);
}

const std::string& triggerEventPresentationName(TriggerEventPresentation presentation) {
    static const std::string kNone = "None";
    static const std::string kAlert = "Alert";
    static const std::string kFloating = "Floating";
    switch (presentation) {
        case TriggerEventPresentation::None: return kNone;
        case TriggerEventPresentation::Alert: return kAlert;
        case TriggerEventPresentation::Floating: return kFloating;
    }
    return kAlert;
}

std::ostream& operator<<(std::ostream& os, TriggerEventPresentation presentation) {
    return os << triggerEventPresentationName(presentation);
}

const std::string& triggerMusicTrackChooserFlagName(TriggerMusicTrackChooserFlag flag) {
    static const std::string kPrefixMustMatch = "PrefixMustMatch";
    static const std::string kSuffixMustMatch = "SuffixMustMatch";
    static const std::string kSlowFade = "SlowFade";
    static const std::string kPlaySingle = "PlaySingle";
    static const std::string kPlayDefaultFile = "PlayDefaultFile";
    switch (flag) {
        case TriggerMusicTrackChooserFlag::PrefixMustMatch: return kPrefixMustMatch;
        case TriggerMusicTrackChooserFlag::SuffixMustMatch: return kSuffixMustMatch;
        case TriggerMusicTrackChooserFlag::SlowFade: return kSlowFade;
        case TriggerMusicTrackChooserFlag::PlaySingle: return kPlaySingle;
        case TriggerMusicTrackChooserFlag::PlayDefaultFile: return kPlayDefaultFile;
    }
    return kPrefixMustMatch;
}

std::optional<TriggerMusicTrackChooserFlag> triggerMusicTrackChooserFlagFromStringIgnoreCase(
    std::string_view name) {
    if (gdx::str::equalsIgnoreCase(name, "PrefixMustMatch")) {
        return TriggerMusicTrackChooserFlag::PrefixMustMatch;
    }
    if (gdx::str::equalsIgnoreCase(name, "SuffixMustMatch")) {
        return TriggerMusicTrackChooserFlag::SuffixMustMatch;
    }
    if (gdx::str::equalsIgnoreCase(name, "SlowFade")) {
        return TriggerMusicTrackChooserFlag::SlowFade;
    }
    if (gdx::str::equalsIgnoreCase(name, "PlaySingle")) {
        return TriggerMusicTrackChooserFlag::PlaySingle;
    }
    if (gdx::str::equalsIgnoreCase(name, "PlayDefaultFile")) {
        return TriggerMusicTrackChooserFlag::PlayDefaultFile;
    }
    return std::nullopt;
}

std::ostream& operator<<(std::ostream& os, TriggerMusicTrackChooserFlag flag) {
    return os << triggerMusicTrackChooserFlagName(flag);
}

const std::string& triggerBeliefTypeName(TriggerBeliefType type) {
    static const std::string kNone = "None";
    static const std::string kPantheon = "Pantheon";
    static const std::string kFounder = "Founder";
    static const std::string kFollower = "Follower";
    static const std::string kEnhancer = "Enhancer";
    static const std::string kAny = "Any";
    switch (type) {
        case TriggerBeliefType::None: return kNone;
        case TriggerBeliefType::Pantheon: return kPantheon;
        case TriggerBeliefType::Founder: return kFounder;
        case TriggerBeliefType::Follower: return kFollower;
        case TriggerBeliefType::Enhancer: return kEnhancer;
        case TriggerBeliefType::Any: return kAny;
    }
    return kNone;
}

std::optional<TriggerBeliefType> triggerBeliefTypeSafeValueOf(std::string_view name) {
    if (name == "None") return TriggerBeliefType::None;
    if (name == "Pantheon") return TriggerBeliefType::Pantheon;
    if (name == "Founder") return TriggerBeliefType::Founder;
    if (name == "Follower") return TriggerBeliefType::Follower;
    if (name == "Enhancer") return TriggerBeliefType::Enhancer;
    if (name == "Any") return TriggerBeliefType::Any;
    return std::nullopt;
}

TriggerBeliefType triggerBeliefTypeValueOf(std::string_view name) {
    if (auto parsed = triggerBeliefTypeSafeValueOf(name)) {
        return *parsed;
    }
    throw std::invalid_argument("No enum constant BeliefType." + std::string(name));
}

std::ostream& operator<<(std::ostream& os, TriggerBeliefType type) {
    return os << triggerBeliefTypeName(type);
}

const std::string& triggerReligionStateName(TriggerReligionState state) {
    static const std::string kNone = "None";
    static const std::string kPantheon = "Pantheon";
    static const std::string kFoundingReligion = "FoundingReligion";
    static const std::string kReligion = "Religion";
    static const std::string kEnhancingReligion = "EnhancingReligion";
    static const std::string kEnhancedReligion = "EnhancedReligion";
    switch (state) {
        case TriggerReligionState::None: return kNone;
        case TriggerReligionState::Pantheon: return kPantheon;
        case TriggerReligionState::FoundingReligion: return kFoundingReligion;
        case TriggerReligionState::Religion: return kReligion;
        case TriggerReligionState::EnhancingReligion: return kEnhancingReligion;
        case TriggerReligionState::EnhancedReligion: return kEnhancedReligion;
    }
    return kNone;
}

std::ostream& operator<<(std::ostream& os, TriggerReligionState state) {
    return os << triggerReligionStateName(state);
}

// ============================================================================
// RuntimeHooks management
// ============================================================================

void UniqueTriggerActivation::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(activationHooksMutex());
    activationHooksSlot() = std::move(hooks);
}

UniqueTriggerActivation::RuntimeHooks UniqueTriggerActivation::getRuntimeHooks() {
    return currentActivationHooks();
}

void UniqueTriggerActivation::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(activationHooksMutex());
    activationHooksSlot() = RuntimeHooks{};
}

// ============================================================================
// triggerUnique overloads
// ============================================================================

bool UniqueTriggerActivation::triggerUnique(
    const Unique& unique,
    logic::city::City& city,
    const std::optional<std::string>& notification,
    const std::optional<std::string>& triggerNotificationText) {
    const auto hooks = currentActivationHooks();
    logic::civilization::Civilization* civ = resolveCityCiv(&city, hooks);
    if (civ == nullptr) {
        return false;
    }
    logic::map::tile::Tile* centerTile = resolveCityCenterTile(&city, hooks);
    return triggerUnique(
        unique,
        *civ,
        &city,
        nullptr,
        std::optional<logic::map::tile::Tile*>(centerTile),
        notification,
        triggerNotificationText);
}

bool UniqueTriggerActivation::triggerUnique(
    const Unique& unique,
    logic::city::City* city,
    const std::optional<std::string>& notification,
    const std::optional<std::string>& triggerNotificationText) {
    if (city == nullptr) {
        return false;
    }
    return triggerUnique(unique, *city, notification, triggerNotificationText);
}

bool UniqueTriggerActivation::triggerUnique(
    const Unique& unique,
    logic::map::mapunit::MapUnit& unit,
    const std::optional<std::string>& notification,
    const std::optional<std::string>& triggerNotificationText) {
    const auto hooks = currentActivationHooks();
    logic::civilization::Civilization* civ = resolveUnitCiv(&unit, hooks);
    if (civ == nullptr) {
        return false;
    }
    logic::map::tile::Tile* currentTile = resolveUnitCurrentTile(&unit, hooks);
    return triggerUnique(
        unique,
        *civ,
        nullptr,
        &unit,
        std::optional<logic::map::tile::Tile*>(currentTile),
        notification,
        triggerNotificationText);
}

bool UniqueTriggerActivation::triggerUnique(
    const Unique& unique,
    logic::map::mapunit::MapUnit* unit,
    const std::optional<std::string>& notification,
    const std::optional<std::string>& triggerNotificationText) {
    if (unit == nullptr) {
        return false;
    }
    return triggerUnique(unique, *unit, notification, triggerNotificationText);
}

bool UniqueTriggerActivation::triggerUnique(
    const Unique& unique,
    logic::civilization::Civilization& civInfo,
    logic::city::City* city,
    logic::map::mapunit::MapUnit* unit,
    std::optional<logic::map::tile::Tile*> tile,
    const std::optional<std::string>& notification,
    const std::optional<std::string>& triggerNotificationText) {
    TriggerFunction fn = getTriggerFunction(
        unique, civInfo, city, unit, tile, notification, triggerNotificationText);
    if (!fn) {
        return false;
    }
    return fn();
}

bool UniqueTriggerActivation::triggerUnique(
    const Unique& unique,
    logic::civilization::Civilization* civInfo,
    logic::city::City* city,
    logic::map::mapunit::MapUnit* unit,
    std::optional<logic::map::tile::Tile*> tile,
    const std::optional<std::string>& notification,
    const std::optional<std::string>& triggerNotificationText) {
    if (civInfo == nullptr) {
        return false;
    }
    return triggerUnique(unique, *civInfo, city, unit, tile, notification, triggerNotificationText);
}

bool UniqueTriggerActivation::triggerUnique(
    const Unique& unique,
    logic::civilization::Civilization& civInfo,
    const TriggerParams& params) {
    return triggerUnique(
        unique,
        civInfo,
        params.city,
        params.unit,
        params.tile,
        params.notification,
        params.triggerNotificationText);
}

// ============================================================================
// getTriggerFunction overloads
// ============================================================================

UniqueTriggerActivation::TriggerFunction UniqueTriggerActivation::getTriggerFunction(
    const Unique& unique,
    logic::civilization::Civilization* civInfo,
    logic::city::City* city,
    logic::map::mapunit::MapUnit* unit,
    std::optional<logic::map::tile::Tile*> tile,
    const std::optional<std::string>& notification,
    const std::optional<std::string>& triggerNotificationText) {
    if (civInfo == nullptr) {
        return {};
    }
    return getTriggerFunction(
        unique, *civInfo, city, unit, tile, notification, triggerNotificationText);
}

UniqueTriggerActivation::TriggerFunction UniqueTriggerActivation::getTriggerFunction(
    const Unique& unique,
    logic::civilization::Civilization& civInfo,
    const TriggerParams& params) {
    return getTriggerFunction(
        unique,
        civInfo,
        params.city,
        params.unit,
        params.tile,
        params.notification,
        params.triggerNotificationText);
}

UniqueTriggerActivation::TriggerFunction UniqueTriggerActivation::getTriggerFunction(
    const Unique& unique,
    logic::civilization::Civilization& civInfo,
    logic::city::City* city,
    logic::map::mapunit::MapUnit* unit,
    std::optional<logic::map::tile::Tile*> tile,
    const std::optional<std::string>& notification,
    const std::optional<std::string>& triggerNotificationText) {
    const RuntimeHooks hooks = currentActivationHooks();
    logic::civilization::Civilization* const civPtr = &civInfo;

    // Default tile resolution matching Kotlin `tile: Tile? = city?.getCenterTile() ?: unit?.currentTile`.
    logic::map::tile::Tile* tilePtr = nullptr;
    if (tile.has_value()) {
        tilePtr = *tile;
    } else {
        if (city != nullptr) {
            tilePtr = resolveCityCenterTile(city, hooks);
        }
        if (tilePtr == nullptr && unit != nullptr) {
            tilePtr = resolveUnitCurrentTile(unit, hooks);
        }
    }

    // Lazy relevantCity (`city ?: tile?.getCity()`).
    std::optional<logic::city::City*> relevantCityCache;
    auto getRelevantCity = [&]() -> logic::city::City* {
        if (!relevantCityCache.has_value()) {
            if (city != nullptr) {
                relevantCityCache = city;
            } else if (tilePtr != nullptr) {
                relevantCityCache = resolveTileCity(tilePtr, hooks);
            } else {
                relevantCityCache = nullptr;
            }
        }
        return *relevantCityCache;
    };

    // Timed unique handling (`<for [N] turns>` ConditionalTimedUnique modifier).
    const auto& timingConditionals = unique.getModifiers(UniqueType::ConditionalTimedUnique);
    if (!timingConditionals.empty()) {
        const Unique timingConditional = timingConditionals.front();
        if (timingConditional.params.empty()) {
            return {};
        }
        const Unique uniqueCopy = unique;
        return [civPtr, uniqueCopy, timingConditional, hooks]() -> bool {
            const int turns = parseIntStrict(timingConditional.params[0]);
            TemporaryUnique tempUnique = TemporaryUnique::fromUnique(uniqueCopy, turns);
            if (hooks.addCivTemporaryUnique) {
                hooks.addCivTemporaryUnique(civPtr, std::move(tempUnique));
            }
            if (uniqueCopy.type.has_value() &&
                (*uniqueCopy.type == UniqueType::ProvidesResources ||
                 *uniqueCopy.type == UniqueType::ConsumesResources ||
                 *uniqueCopy.type == UniqueType::StatPercentFromObjectToResource)) {
                if (hooks.updateCivResources) {
                    hooks.updateCivResources(civPtr);
                }
            }
            return true;
        };
    }

    GameContext gameContext(GameContext::Params{
        .civInfo = civPtr,
        .city = city,
        .unit = unit,
        .tile = tilePtr
    });
    gdx::Random rng = gameContext.stateBasedRandom(
        "UniqueTriggerActivation.getTriggerFunction",
        GameContext::javaStringHashCode(unique.text));

    logic::city::City* chosenCity = getRelevantCity();
    if (chosenCity == nullptr && hooks.getCivCities && hooks.isCityCapital) {
        for (auto* c : hooks.getCivCities(civPtr)) {
            if (c != nullptr && hooks.isCityCapital(c)) {
                chosenCity = c;
                break;
            }
        }
    }

    gdx::Random tileBasedRandom(
        tilePtr != nullptr
            ? static_cast<std::int64_t>(resolveTilePositionHash(tilePtr, hooks))
            : static_cast<std::int64_t>(-550)); // Deterministic fallback seed matching Kotlin

    logic::GameInfo* const gameInfo = resolveCivGameInfo(civPtr, hooks);
    Ruleset* const ruleset = (gameInfo != nullptr && hooks.getGameInfoRuleset)
        ? hooks.getGameInfoRuleset(gameInfo)
        : nullptr;

    // Expand the "Every [mapUnitFilter] unit within [nonNegativeAmount] tiles" target form.
    if (unit != nullptr &&
        !unique.params.empty() &&
        isUnitTriggerTargetRadiusForm(std::string_view(unique.params.front()))) {
        const auto targetUnits = getUnitsInRadiusForTrigger(*unit, unique.params.front());
        if (targetUnits.empty()) {
            return {};
        }

        std::string keptModifiers;
        for (const auto& mod : unique.modifiers) {
            keptModifiers += "<";
            keptModifiers += mod.text;
            keptModifiers += ">";
        }

        std::vector<std::string> replacementParams;
        replacementParams.reserve(unique.params.size());
        replacementParams.emplace_back(kThisUnit);
        for (std::size_t i = 1; i < unique.params.size(); ++i) {
            replacementParams.push_back(unique.params[i]);
        }
        const std::string baseUniqueButWithThisUnit =
            translations::fillPlaceholders(unique.placeholderText, replacementParams);
        const Unique derivedUnique(
            baseUniqueButWithThisUnit + keptModifiers,
            unique.sourceObjectType,
            unique.sourceObjectName);

        std::vector<TriggerFunction> functions;
        functions.reserve(targetUnits.size());
        for (auto* targetUnit : targetUnits) {
            if (targetUnit == nullptr) continue;
            logic::map::tile::Tile* targetTile = resolveUnitCurrentTile(targetUnit, hooks);
            TriggerFunction fn = getTriggerFunction(
                derivedUnique,
                civInfo,
                city,
                targetUnit,
                std::optional<logic::map::tile::Tile*>(targetTile),
                notification,
                triggerNotificationText);
            if (fn) {
                functions.push_back(std::move(fn));
            }
        }
        if (functions.empty()) {
            return {};
        }
        return [functions = std::move(functions)]() -> bool {
            for (const auto& fn : functions) {
                fn();
            }
            return true;
        };
    }

    if (!unique.type.has_value()) {
        return {};
    }

    switch (*unique.type) {
        case UniqueType::TriggerEvent: {
            if (unique.params.empty() || !hooks.getRulesetEvent || !hooks.getEventMatchingChoices) {
                return {};
            }
            const Event* event = hooks.getRulesetEvent(ruleset, unique.params[0]);
            if (event == nullptr) return {};
            const auto choicesOpt = hooks.getEventMatchingChoices(event, gameContext);
            if (!choicesOpt.has_value() || choicesOpt->empty()) return {};

            const TriggerEventPresentation presentation = hooks.getEventPresentation
                ? hooks.getEventPresentation(event)
                : TriggerEventPresentation::Alert;
            const bool isAi = hooks.isCivAI ? hooks.isCivAI(civPtr) : false;

            if (isAi || presentation == TriggerEventPresentation::None) {
                const auto choices = *choicesOpt;
                return [choices, rng, gameContext, civPtr, unit, hooks]() mutable -> bool {
                    const EventChoice* choice = utils::randomWeighted(
                        choices,
                        rng,
                        [&](const EventChoice* c) -> float {
                            return hooks.getEventChoiceWeightForAiDecision
                                ? hooks.getEventChoiceWeightForAiDecision(c, gameContext)
                                : 1.0f;
                        });
                    return hooks.triggerEventChoice
                        ? hooks.triggerEventChoice(choice, civPtr, unit)
                        : false;
                };
            }
            if (presentation == TriggerEventPresentation::Alert) {
                const std::string eventName = hooks.getEventName
                    ? hooks.getEventName(event)
                    : unique.params[0];
                return [eventName, unit, civPtr, hooks]() -> bool {
                    // Format matches AlertPopup.addEvent deserialization of unitId context.
                    std::string eventText = eventName;
                    if (unit != nullptr) {
                        eventText += std::string(kStringSplitCharacter);
                        eventText += "unitId=";
                        eventText += std::to_string(resolveUnitId(unit, hooks));
                    }
                    if (hooks.addCivPopupAlert) {
                        hooks.addCivPopupAlert(civPtr, TriggerAlertType::Event, eventText);
                    }
                    return true;
                };
            }

            const std::string eventName = hooks.getEventName
                ? hooks.getEventName(event)
                : unique.params[0];
            throw std::logic_error(
                "Event " + eventName + " has presentation type " +
                triggerEventPresentationName(presentation) +
                " which is not implemented for use via TriggerEvent");
        }

        case UniqueType::MarkTutorialComplete: {
            if (unique.params.empty()) return {};
            const std::string tutorialTask = unique.params[0];
            return [tutorialTask, hooks]() -> bool {
                if (hooks.addCompletedTutorialTask) {
                    hooks.addCompletedTutorialTask(tutorialTask);
                }
                return true;
            };
        }

        case UniqueType::PlaySound: {
            if (hooks.isCivAIOrAutoPlaying && hooks.isCivAIOrAutoPlaying(civPtr)) return {};
            if (unique.params.empty()) return {};
            const std::string& soundName = unique.params[0];
            if (soundName.empty()) return {};
            const UncivSound sound(soundName);
            if (!hooks.hasSound || !hooks.hasSound(sound)) return {};
            return [sound, hooks]() -> bool {
                if (hooks.playSound) {
                    hooks.playSound(sound);
                }
                return true;
            };
        }

        case UniqueType::ChooseMusic: {
            if (hooks.isCivAIOrAutoPlaying && hooks.isCivAIOrAutoPlaying(civPtr)) return {};
            if (unique.params.size() < 3) return {};
            const std::string prefix = gdx::str::equalsIgnoreCase(unique.params[0], "this civ")
                ? resolveCivId(civPtr, hooks)
                : unique.params[0];

            std::vector<std::string> suffixes;
            for (const auto& part : gdx::str::split(unique.params[1], ',')) {
                suffixes.push_back(gdx::str::trim(part));
            }

            gdx::OrderedSet<TriggerMusicTrackChooserFlag> flags;
            for (const auto& part : gdx::str::split(unique.params[2], ',')) {
                if (auto parsed = triggerMusicTrackChooserFlagFromStringIgnoreCase(
                        gdx::str::trim(part))) {
                    flags.insert(*parsed);
                }
            }

            return [prefix, suffixes, flags, hooks]() -> bool {
                if (hooks.chooseMusicTrack) {
                    hooks.chooseMusicTrack(prefix, suffixes, flags);
                }
                return true;
            };
        }

        case UniqueType::GetLeaderTitle: {
            if (!hooks.isMajorCiv || !hooks.isMajorCiv(civPtr)) return {};
            if (unique.params.empty()) return {};
            const std::string leaderTitle = unique.params[0];
            return [civPtr, leaderTitle, notification, hooks]() -> bool {
                if (hooks.setCivLeaderTitle) {
                    hooks.setCivLeaderTitle(civPtr, leaderTitle);
                }
                if (notification.has_value()) {
                    sendNotification(
                        civPtr,
                        *notification,
                        {},
                        TriggerNotificationCategory::Diplomacy,
                        {std::string(TriggerNotificationIcon::Diplomacy)},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::OneTimeFreeUnit: {
            if (unique.params.empty() || !hooks.getRulesetUnit) return {};
            const unit::BaseUnit* baseUnit = hooks.getRulesetUnit(ruleset, unique.params[0]);
            if (baseUnit == nullptr) return {};
            const unit::BaseUnit* civUnit = hooks.getCivEquivalentUnit
                ? hooks.getCivEquivalentUnit(civPtr, baseUnit)
                : baseUnit;
            if (civUnit == nullptr) return {};

            const bool isCityFounder =
                hooks.isBaseUnitCityFounder && hooks.isBaseUnitCityFounder(civUnit);
            const bool isOcc =
                hooks.isCivOneCityChallenger && hooks.isCivOneCityChallenger(civPtr);
            if (isCityFounder && isOcc) return {};

            const std::string civUnitName = hooks.getBaseUnitName
                ? hooks.getBaseUnitName(civUnit)
                : unique.params[0];
            const auto limit = computeMaxNumberBuildableLimit(civUnit, hooks);
            if (limit.has_value() && *limit <= countCivUnitsByName(civPtr, civUnitName, hooks)) {
                return {};
            }

            logic::city::City* const relevantCityPtr = getRelevantCity();
            return [civPtr, civUnit, civUnitName, relevantCityPtr, chosenCity, tilePtr,
                    notification, triggerNotificationText, hooks]() -> bool {
                logic::map::mapunit::MapUnit* placedUnit = placeFreeUnitForCiv(
                    civPtr, civUnit, relevantCityPtr, chosenCity, tilePtr, hooks);
                if (placedUnit == nullptr) return false;

                const auto notificationText = getNotificationText(
                    notification,
                    triggerNotificationText,
                    "Gained [1] [" + civUnitName + "] unit(s)");
                if (notificationText.has_value()) {
                    sendNotification(
                        civPtr,
                        *notificationText,
                        {makeMapUnitAction(placedUnit, hooks)},
                        TriggerNotificationCategory::Units,
                        {resolveUnitName(placedUnit, hooks)},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::OneTimeAmountFreeUnits: {
            if (unique.params.size() < 2 || !hooks.getRulesetUnit) return {};
            const unit::BaseUnit* baseUnit = hooks.getRulesetUnit(ruleset, unique.params[1]);
            if (baseUnit == nullptr) return {};
            const unit::BaseUnit* civUnit = hooks.getCivEquivalentUnit
                ? hooks.getCivEquivalentUnit(civPtr, baseUnit)
                : baseUnit;
            if (civUnit == nullptr) return {};

            const bool isCityFounder =
                hooks.isBaseUnitCityFounder && hooks.isBaseUnitCityFounder(civUnit);
            const bool isOcc =
                hooks.isCivOneCityChallenger && hooks.isCivOneCityChallenger(civPtr);
            if (isCityFounder && isOcc) return {};

            const std::string civUnitName = hooks.getBaseUnitName
                ? hooks.getBaseUnitName(civUnit)
                : unique.params[1];
            const auto limit = computeMaxNumberBuildableLimit(civUnit, hooks);
            const int unitCount = countCivUnitsByName(civPtr, civUnitName, hooks);
            const int amountFromTriggerable = parseIntStrict(unique.params[0]);
            const int actualAmount = !limit.has_value()
                ? amountFromTriggerable
                : (amountFromTriggerable + unitCount > *limit ? (*limit - unitCount)
                                                              : amountFromTriggerable);
            if (actualAmount <= 0) return {};

            logic::city::City* const relevantCityPtr = getRelevantCity();
            return [civPtr, civUnit, civUnitName, actualAmount, relevantCityPtr, chosenCity,
                    tilePtr, notification, triggerNotificationText, hooks]() -> bool {
                std::vector<logic::map::mapunit::MapUnit*> placedUnits;
                placedUnits.reserve(static_cast<std::size_t>(actualAmount));
                for (int i = 0; i < actualAmount; ++i) {
                    if (auto* placed = placeFreeUnitForCiv(
                            civPtr, civUnit, relevantCityPtr, chosenCity, tilePtr, hooks)) {
                        placedUnits.push_back(placed);
                    }
                }
                if (placedUnits.empty()) return false;

                const auto notificationText = getNotificationText(
                    notification,
                    triggerNotificationText,
                    "Gained [" + std::to_string(placedUnits.size()) + "] [" + civUnitName +
                        "] unit(s)");
                if (notificationText.has_value()) {
                    sendNotification(
                        civPtr,
                        *notificationText,
                        makeMapUnitActions(placedUnits, hooks),
                        TriggerNotificationCategory::Units,
                        {civUnitName},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::OneTimeRebel: {
            if (unique.params.empty() || !hooks.getCivilizationOrNull || !hooks.getRulesetUnit) {
                return {};
            }
            logic::civilization::Civilization* barbarians =
                hooks.getCivilizationOrNull(gameInfo, std::string(kBarbarians));
            if (barbarians == nullptr) return {}; // Barbs can be deselected as new-game option

            const unit::BaseUnit* baseUnit = hooks.getRulesetUnit(ruleset, unique.params[0]);
            if (baseUnit == nullptr) return {};
            const unit::BaseUnit* civUnit = hooks.getCivEquivalentUnit
                ? hooks.getCivEquivalentUnit(civPtr, baseUnit)
                : baseUnit;
            if (civUnit == nullptr) return {};

            const bool isCityFounder =
                hooks.isBaseUnitCityFounder && hooks.isBaseUnitCityFounder(civUnit);
            const bool isOcc =
                hooks.isCivOneCityChallenger && hooks.isCivOneCityChallenger(civPtr);
            if (isCityFounder && isOcc) return {};

            logic::city::City* placementCity = getRelevantCity();
            if (placementCity == nullptr && hooks.getCivCities) {
                const auto cities = hooks.getCivCities(civPtr);
                if (!cities.empty()) placementCity = cities.front();
            }
            if (placementCity == nullptr) return {};

            const std::string civUnitName = hooks.getBaseUnitName
                ? hooks.getBaseUnitName(civUnit)
                : unique.params[0];

            return [civPtr, gameInfo, placementCity, baseUnit, barbarians, civUnitName,
                    notification, triggerNotificationText, hooks]() -> bool {
                if (!hooks.placeUnitNearTileOnMap) return false;
                const auto* centerTile = resolveCityCenterTile(placementCity, hooks);
                logic::map::mapunit::MapUnit* placedUnit = hooks.placeUnitNearTileOnMap(
                    gameInfo,
                    resolveTilePosition(centerTile, hooks),
                    baseUnit,
                    barbarians);
                if (placedUnit == nullptr) return false;

                const auto notificationText = getNotificationText(
                    notification,
                    triggerNotificationText,
                    "[1] [" + civUnitName + "] has rebelled against us!");
                if (notificationText.has_value()) {
                    sendNotification(
                        civPtr,
                        *notificationText,
                        {makeMapUnitAction(placedUnit, hooks)},
                        TriggerNotificationCategory::Units,
                        {resolveUnitName(placedUnit, hooks)},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::OneTimeAmountRebels: {
            if (unique.params.size() < 2 || !hooks.getCivilizationOrNull || !hooks.getRulesetUnit) {
                return {};
            }
            logic::civilization::Civilization* barbarians =
                hooks.getCivilizationOrNull(gameInfo, std::string(kBarbarians));
            if (barbarians == nullptr) return {}; // Barbs can be deselected as new-game option

            const unit::BaseUnit* baseUnit = hooks.getRulesetUnit(ruleset, unique.params[1]);
            if (baseUnit == nullptr) return {};
            const unit::BaseUnit* civUnit = hooks.getCivEquivalentUnit
                ? hooks.getCivEquivalentUnit(civPtr, baseUnit)
                : baseUnit;
            if (civUnit == nullptr) return {};

            const bool isCityFounder =
                hooks.isBaseUnitCityFounder && hooks.isBaseUnitCityFounder(civUnit);
            const bool isOcc =
                hooks.isCivOneCityChallenger && hooks.isCivOneCityChallenger(civPtr);
            if (isCityFounder && isOcc) return {};

            const std::string civUnitName = hooks.getBaseUnitName
                ? hooks.getBaseUnitName(civUnit)
                : unique.params[1];
            const auto limit = computeMaxNumberBuildableLimit(civUnit, hooks);
            const int unitCount = countCivUnitsByName(civPtr, civUnitName, hooks);
            const int amountFromTriggerable = parseIntStrict(unique.params[0]);
            const int actualAmount = !limit.has_value()
                ? amountFromTriggerable
                : (amountFromTriggerable + unitCount > *limit ? (*limit - unitCount)
                                                              : amountFromTriggerable);
            if (actualAmount <= 0) return {};

            logic::city::City* placementCity = getRelevantCity();
            if (placementCity == nullptr && hooks.getCivCities) {
                const auto cities = hooks.getCivCities(civPtr);
                if (!cities.empty()) placementCity = cities.front();
            }
            if (placementCity == nullptr) return {};

            return [civPtr, gameInfo, placementCity, baseUnit, barbarians, civUnitName,
                    actualAmount, notification, triggerNotificationText, hooks]() -> bool {
                if (!hooks.placeUnitNearTileOnMap) return false;
                std::vector<logic::map::mapunit::MapUnit*> placedUnits;
                placedUnits.reserve(static_cast<std::size_t>(actualAmount));
                for (int i = 0; i < actualAmount; ++i) {
                    const auto* centerTile = resolveCityCenterTile(placementCity, hooks);
                    if (auto* placed = hooks.placeUnitNearTileOnMap(
                            gameInfo,
                            resolveTilePosition(centerTile, hooks),
                            baseUnit,
                            barbarians)) {
                        placedUnits.push_back(placed);
                    }
                }
                if (placedUnits.empty()) return false;

                const auto notificationText = getNotificationText(
                    notification,
                    triggerNotificationText,
                    "[" + std::to_string(placedUnits.size()) + "] [" + civUnitName +
                        "] unit(s) have rebelled against us!");
                if (notificationText.has_value()) {
                    sendNotification(
                        civPtr,
                        *notificationText,
                        makeMapUnitActions(placedUnits, hooks),
                        TriggerNotificationCategory::Units,
                        {civUnitName},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::OneTimeFreeUnitRuins: {
            if (unique.params.empty() || !hooks.getRulesetUnit) return {};
            const std::string requestedUnitParam = unique.params[0];
            const unit::BaseUnit* baseUnit = hooks.getRulesetUnit(ruleset, requestedUnitParam);
            if (baseUnit == nullptr) return {};
            const unit::BaseUnit* civUnit = hooks.getCivEquivalentUnit
                ? hooks.getCivEquivalentUnit(civPtr, baseUnit)
                : baseUnit;
            if (civUnit == nullptr) return {};

            const bool isCityFounder =
                hooks.isBaseUnitCityFounder && hooks.isBaseUnitCityFounder(civUnit);
            const bool isOcc =
                hooks.isCivOneCityChallenger && hooks.isCivOneCityChallenger(civPtr);
            if (isCityFounder && isOcc) {
                const unit::BaseUnit* replacementUnit = nullptr;
                if (hooks.getRulesetUnits && hooks.getBaseUnitMatchingUniques) {
                    for (const auto* candidate : hooks.getRulesetUnits(ruleset)) {
                        if (candidate == nullptr) continue;
                        const auto buildUniques = hooks.getBaseUnitMatchingUniques(
                            candidate,
                            UniqueType::BuildImprovements,
                            GameContext::ignoreConditionalsContext());
                        const bool buildsLand = gdx::any(buildUniques, [](const Unique& u) {
                            return !u.params.empty() && u.params[0] == "Land";
                        });
                        if (buildsLand) {
                            replacementUnit = candidate;
                            break;
                        }
                    }
                }
                if (replacementUnit == nullptr) return {};

                const std::string replacementName = hooks.getBaseUnitName
                    ? hooks.getBaseUnitName(replacementUnit)
                    : "";
                if (hooks.getCivEquivalentUnitByName) {
                    civUnit = hooks.getCivEquivalentUnitByName(civPtr, replacementName);
                } else if (hooks.getCivEquivalentUnit) {
                    civUnit = hooks.getCivEquivalentUnit(civPtr, replacementUnit);
                } else {
                    civUnit = replacementUnit;
                }
                if (civUnit == nullptr) return {};
            }

            const std::string civUnitName = hooks.getBaseUnitName
                ? hooks.getBaseUnitName(civUnit)
                : requestedUnitParam;

            return [civPtr, unit, tilePtr, civUnit, civUnitName, requestedUnitParam,
                    notification, hooks]() -> bool {
                const GameContext stateForRng = unit != nullptr
                    ? resolveUnitState(unit, hooks)
                    : resolveCivState(civPtr, hooks);
                gdx::Random ruinsRng = stateForRng.stateBasedRandom(
                    "UniqueTriggerActivation.getTriggerFunction");

                logic::map::tile::Tile* placingTile = tilePtr;
                if (placingTile == nullptr) {
                    if (!hooks.getCivCities) return false;
                    const auto cities = hooks.getCivCities(civPtr);
                    if (cities.empty()) return false;
                    logic::city::City* randomCity = ruinsRng.random(cities);
                    placingTile = resolveCityCenterTile(randomCity, hooks);
                    if (placingTile == nullptr) return false;
                }

                logic::map::mapunit::MapUnit* placedUnit = nullptr;
                const TriggerHexCoord placingPos = resolveTilePosition(placingTile, hooks);
                if (hooks.placeUnitNearTileByNameForCiv) {
                    placedUnit = hooks.placeUnitNearTileByNameForCiv(civPtr, placingPos, civUnitName);
                } else if (hooks.placeUnitNearTileForCiv) {
                    placedUnit = hooks.placeUnitNearTileForCiv(civPtr, placingPos, civUnit);
                }

                if (notification.has_value() && placedUnit != nullptr) {
                    const std::string notificationText =
                        translations::hasPlaceholderParameters(*notification)
                            ? translations::fillPlaceholders(*notification, {requestedUnitParam})
                            : *notification;

                    std::vector<TriggerNotificationAction> actions;
                    actions.push_back(makeMapUnitAction(placedUnit, hooks));
                    if (tilePtr != nullptr) {
                        actions.push_back(TriggerNotificationAction::makeLocation(
                            resolveTilePosition(tilePtr, hooks)));
                    }

                    sendNotification(
                        civPtr,
                        notificationText,
                        actions,
                        TriggerNotificationCategory::Units,
                        {resolveUnitName(placedUnit, hooks)},
                        hooks);
                }
                return placedUnit != nullptr;
            };
        }

        case UniqueType::OneTimeFreePolicy: {
            // Spectators receive all techs at game start; granting free policies would lock the picker.
            if (hooks.isCivSpectator && hooks.isCivSpectator(civPtr)) return {};
            return [civPtr, notification, triggerNotificationText, hooks]() -> bool {
                if (hooks.addCivFreePolicies) {
                    hooks.addCivFreePolicies(civPtr, 1);
                }
                const auto notificationText = getNotificationText(
                    notification,
                    triggerNotificationText,
                    "You may choose a free Policy");
                if (notificationText.has_value()) {
                    sendNotification(
                        civPtr,
                        *notificationText,
                        {TriggerNotificationAction::makePolicy()},
                        TriggerNotificationCategory::General,
                        {std::string(TriggerNotificationIcon::Culture)},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::OneTimeAmountFreePolicies: {
            if (hooks.isCivSpectator && hooks.isCivSpectator(civPtr)) return {};
            if (unique.params.empty()) return {};
            const int newFreePolicies = parseIntStrict(unique.params[0]);
            return [civPtr, newFreePolicies, notification, triggerNotificationText, hooks]() -> bool {
                if (hooks.addCivFreePolicies) {
                    hooks.addCivFreePolicies(civPtr, newFreePolicies);
                }
                const auto notificationText = getNotificationText(
                    notification,
                    triggerNotificationText,
                    "You may choose [" + std::to_string(newFreePolicies) + "] free Policies");
                if (notificationText.has_value()) {
                    sendNotification(
                        civPtr,
                        *notificationText,
                        {TriggerNotificationAction::makePolicy()},
                        TriggerNotificationCategory::General,
                        {std::string(TriggerNotificationIcon::Culture)},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::OneTimeAdoptPolicyOrBelief: {
            if (unique.params.empty()) return {};
            const std::string name = unique.params[0];
            const Policy* policy = hooks.getRulesetPolicy
                ? hooks.getRulesetPolicy(ruleset, name)
                : nullptr;
            const Belief* belief = hooks.getRulesetBelief
                ? hooks.getRulesetBelief(ruleset, name)
                : nullptr;

            const bool policyAlreadyAdopted =
                hooks.isPolicyAdopted && hooks.isPolicyAdopted(civPtr, name);
            if (policy != nullptr && !policyAlreadyAdopted) {
                return [civPtr, policy, name, notification, triggerNotificationText, hooks]() -> bool {
                    if (hooks.addCivFreePolicies) {
                        hooks.addCivFreePolicies(civPtr, 1);
                    }
                    if (hooks.adoptPolicy) {
                        hooks.adoptPolicy(civPtr, policy);
                    }
                    if (const auto text = getNotificationText(
                            notification,
                            triggerNotificationText,
                            "You gain the [" + name + "] Policy")) {
                        sendNotification(
                            civPtr,
                            *text,
                            {TriggerNotificationAction::makePolicy(name)},
                            TriggerNotificationCategory::General,
                            {std::string(TriggerNotificationIcon::Culture)},
                            hooks);
                    }
                    return true;
                };
            }

            // Mirrors `civInfo.religionManager.religion?.hasBelief(name) == false`
            // (false if religion is null).
            const bool canAdoptBelief =
                belief != nullptr &&
                hooks.civReligionDoesNotHaveBelief &&
                hooks.civReligionDoesNotHaveBelief(civPtr, name);
            if (canAdoptBelief) {
                return [civPtr, belief, name, notification, triggerNotificationText, hooks]() -> bool {
                    if (hooks.chooseReligionBeliefs) {
                        hooks.chooseReligionBeliefs(civPtr, {belief});
                    }
                    if (const auto text = getNotificationText(
                            notification,
                            triggerNotificationText,
                            "You gain the [" + name + "] Belief")) {
                        sendNotification(
                            civPtr,
                            *text,
                            {},
                            TriggerNotificationCategory::Religion,
                            {std::string(TriggerNotificationIcon::Faith)},
                            hooks);
                    }
                    return true;
                };
            }
            return {};
        }

        case UniqueType::OneTimeRemovePolicy: {
            if (unique.params.empty() || !hooks.getAdoptedPoliciesMatching) return {};
            const std::string policyFilter = unique.params[0];
            const auto policiesToRemove = hooks.getAdoptedPoliciesMatching(
                civPtr, policyFilter, gameContext, /*forRemoval=*/true);
            if (policiesToRemove.empty()) return {};

            return [civPtr, policiesToRemove, notification, triggerNotificationText, hooks]() -> bool {
                for (const Policy* policy : policiesToRemove) {
                    if (policy == nullptr) continue;
                    if (hooks.removePolicy) {
                        hooks.removePolicy(civPtr, policy, /*assumeWasFree=*/false);
                    }
                    const std::string policyName = hooks.getPolicyName
                        ? hooks.getPolicyName(policy)
                        : "";
                    const auto notificationText = getNotificationText(
                        notification,
                        triggerNotificationText,
                        "You lose the [" + policyName + "] Policy");
                    if (notificationText.has_value()) {
                        sendNotification(
                            civPtr,
                            *notificationText,
                            {TriggerNotificationAction::makePolicy(policyName)},
                            TriggerNotificationCategory::General,
                            {std::string(TriggerNotificationIcon::Culture)},
                            hooks);
                    }
                }
                return true;
            };
        }

        case UniqueType::OneTimeRemovePolicyRefund: {
            if (unique.params.size() < 2 ||
                !hooks.getAdoptedPoliciesMatching ||
                !hooks.getCultureRefundMap) {
                return {};
            }
            const std::string policyFilter = unique.params[0];
            const auto policiesToRemove = hooks.getAdoptedPoliciesMatching(
                civPtr, policyFilter, gameContext, /*forRemoval=*/true);
            if (policiesToRemove.empty()) return {};

            const int refundPercentage = parseIntStrict(unique.params[1]);
            const auto policiesToRemoveMap = hooks.getCultureRefundMap(
                civPtr, policiesToRemove, refundPercentage);

            return [civPtr, policiesToRemoveMap, notification, triggerNotificationText,
                    hooks]() -> bool {
                for (const auto& [policy, refundValue] : policiesToRemoveMap) {
                    if (policy == nullptr) continue;
                    const std::string policyName = hooks.getPolicyName
                        ? hooks.getPolicyName(policy)
                        : "";
                    std::string effectNotificationText;
                    if (refundValue == FREE_POLICY_MARKER) {
                        if (hooks.removePolicy) {
                            hooks.removePolicy(civPtr, policy, /*assumeWasFree=*/true);
                        }
                        if (hooks.addCivFreePolicies) {
                            hooks.addCivFreePolicies(civPtr, 1);
                        }
                        effectNotificationText =
                            "You lose the [" + policyName +
                            "] Policy. A free policy has been refunded";
                    } else {
                        if (hooks.removePolicy) {
                            hooks.removePolicy(civPtr, policy, /*assumeWasFree=*/false);
                        }
                        if (hooks.addCivCulture) {
                            hooks.addCivCulture(civPtr, refundValue);
                        }
                        effectNotificationText =
                            "You lose the [" + policyName + "] Policy. [" +
                            std::to_string(refundValue) + "] Culture has been refunded";
                    }
                    const auto notificationText = getNotificationText(
                        notification, triggerNotificationText, effectNotificationText);
                    if (notificationText.has_value()) {
                        sendNotification(
                            civPtr,
                            *notificationText,
                            {TriggerNotificationAction::makePolicy(policyName)},
                            TriggerNotificationCategory::General,
                            {std::string(TriggerNotificationIcon::Culture)},
                            hooks);
                    }
                }
                return true;
            };
        }

        case UniqueType::OneTimeEnterGoldenAge:
        case UniqueType::OneTimeEnterGoldenAgeTurns: {
            const bool hasExplicitTurns = (*unique.type == UniqueType::OneTimeEnterGoldenAgeTurns);
            if (hasExplicitTurns && unique.params.empty()) return {};
            const std::optional<std::string> turnsParam = hasExplicitTurns
                ? std::optional<std::string>(unique.params[0])
                : std::nullopt;
            return [civPtr, turnsParam, notification, triggerNotificationText, hooks]() -> bool {
                if (hooks.enterGoldenAge) {
                    if (turnsParam.has_value()) {
                        hooks.enterGoldenAge(civPtr, parseIntStrict(*turnsParam));
                    } else {
                        hooks.enterGoldenAge(civPtr, std::nullopt);
                    }
                }
                const auto notificationText = getNotificationText(
                    notification, triggerNotificationText, "You enter a Golden Age");
                if (notificationText.has_value()) {
                    sendNotification(
                        civPtr,
                        *notificationText,
                        {},
                        TriggerNotificationCategory::General,
                        {std::string(TriggerNotificationIcon::Happiness)},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::OneTimeFreeGreatPerson: {
            if (hooks.isCivSpectator && hooks.isCivSpectator(civPtr)) return {};
            return [civPtr, notification, hooks]() -> bool {
                if (hooks.addCivFreeGreatPeople) {
                    hooks.addCivFreeGreatPeople(civPtr, 1);
                }
                if (notification.has_value()) {
                    sendNotification(
                        civPtr,
                        *notification,
                        {},
                        TriggerNotificationCategory::General,
                        {},
                        hooks);
                }
                const bool isAi = hooks.isCivAI && hooks.isCivAI(civPtr);
                const bool isAutoAi = hooks.isFullAutoPlayAI && hooks.isFullAutoPlayAI();
                if (isAi || isAutoAi) {
                    if (hooks.chooseGreatPersonForAI) {
                        hooks.chooseGreatPersonForAI(civPtr);
                    }
                }
                return true;
            };
        }

        case UniqueType::OneTimeGainPopulation: {
            if (unique.params.size() < 2) return {};
            const std::string amountParam = unique.params[0];
            const std::string cityFilter = unique.params[1];
            logic::city::City* const relevantCityPtr = getRelevantCity();
            const auto initialCities =
                computeApplicableCities(civPtr, relevantCityPtr, cityFilter, hooks);
            if (initialCities.empty()) return {};

            return [civPtr, relevantCityPtr, amountParam, cityFilter, notification, hooks]() -> bool {
                const auto applicableCities =
                    computeApplicableCities(civPtr, relevantCityPtr, cityFilter, hooks);
                const int amount = parseIntStrict(amountParam);
                for (auto* applicableCity : applicableCities) {
                    if (applicableCity != nullptr && hooks.addCityPopulation) {
                        hooks.addCityPopulation(applicableCity, amount);
                    }
                }
                if (notification.has_value()) {
                    sendNotification(
                        civPtr,
                        *notification,
                        makeCityLocationActions(applicableCities, hooks),
                        TriggerNotificationCategory::Cities,
                        {std::string(TriggerNotificationIcon::Population)},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::OneTimeGainPopulationRandomCity: {
            if (unique.params.empty() || !hooks.getCivCities || hooks.getCivCities(civPtr).empty()) {
                return {};
            }
            const std::string amountParam = unique.params[0];
            return [civPtr, tilePtr, tileBasedRandom, amountParam, notification, hooks]() mutable -> bool {
                const auto cities = hooks.getCivCities(civPtr);
                if (cities.empty()) return false;
                logic::city::City* randomCity = tileBasedRandom.random(cities);
                if (randomCity == nullptr) return false;
                if (hooks.addCityPopulation) {
                    hooks.addCityPopulation(randomCity, parseIntStrict(amountParam));
                }
                if (notification.has_value()) {
                    const std::string cityName = hooks.getCityName
                        ? hooks.getCityName(randomCity)
                        : "";
                    const std::string notificationText =
                        translations::hasPlaceholderParameters(*notification)
                            ? translations::fillPlaceholders(*notification, {cityName})
                            : *notification;

                    std::vector<TriggerNotificationAction> actions;
                    actions.push_back(TriggerNotificationAction::makeLocation(
                        resolveCityLocation(randomCity, hooks)));
                    if (tilePtr != nullptr) {
                        actions.push_back(TriggerNotificationAction::makeLocation(
                            resolveTilePosition(tilePtr, hooks)));
                    }

                    sendNotification(
                        civPtr,
                        notificationText,
                        actions,
                        TriggerNotificationCategory::Cities,
                        {std::string(TriggerNotificationIcon::Population)},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::OneTimeFreeTech: {
            if (hooks.isCivSpectator && hooks.isCivSpectator(civPtr)) return {};
            return [civPtr, notification, hooks]() -> bool {
                if (hooks.addCivFreeTechs) {
                    hooks.addCivFreeTechs(civPtr, 1);
                }
                if (notification.has_value()) {
                    sendNotification(
                        civPtr,
                        *notification,
                        {},
                        TriggerNotificationCategory::General,
                        {std::string(TriggerNotificationIcon::Science)},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::OneTimeAmountFreeTechs: {
            if (hooks.isCivSpectator && hooks.isCivSpectator(civPtr)) return {};
            if (unique.params.empty()) return {};
            const std::string amountParam = unique.params[0];
            return [civPtr, amountParam, notification, hooks]() -> bool {
                if (hooks.addCivFreeTechs) {
                    hooks.addCivFreeTechs(civPtr, parseIntStrict(amountParam));
                }
                if (notification.has_value()) {
                    sendNotification(
                        civPtr,
                        *notification,
                        {},
                        TriggerNotificationCategory::General,
                        {std::string(TriggerNotificationIcon::Science)},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::OneTimeFreeTechRuins: {
            if (unique.params.size() < 2 ||
                !hooks.getRulesetTechnologies ||
                !hooks.techEraMatchesFilter ||
                !hooks.canCivResearchTech ||
                !hooks.getTechName) {
                return {};
            }

            std::vector<const tech::Technology*> researchableTechsFromThatEra;
            for (const auto* tech : hooks.getRulesetTechnologies(ruleset)) {
                if (tech == nullptr) continue;
                const std::string techName = hooks.getTechName(tech);
                if (hooks.techEraMatchesFilter(tech, ruleset, unique.params[1], gameContext) &&
                    hooks.canCivResearchTech(civPtr, techName)) {
                    researchableTechsFromThatEra.push_back(tech);
                }
            }
            if (researchableTechsFromThatEra.empty()) return {};

            const std::string amountParam = unique.params[0];
            return [civPtr, tilePtr, tileBasedRandom, researchableTechsFromThatEra, amountParam,
                    notification, hooks]() mutable -> bool {
                auto shuffled = researchableTechsFromThatEra;
                tileBasedRandom.shuffle(shuffled);
                const int requestedCount = parseIntStrict(amountParam);
                const std::size_t takeCount = requestedCount > 0
                    ? std::min<std::size_t>(static_cast<std::size_t>(requestedCount), shuffled.size())
                    : 0u;
                shuffled.resize(takeCount);

                std::vector<std::string> techNames;
                techNames.reserve(shuffled.size());
                for (const auto* tech : shuffled) {
                    const std::string techName = hooks.getTechName(tech);
                    techNames.push_back(techName);
                    if (hooks.addCivTechnology) {
                        hooks.addCivTechnology(civPtr, techName);
                    }
                }

                if (notification.has_value()) {
                    const std::string notificationText =
                        translations::hasPlaceholderParameters(*notification)
                            ? translations::fillPlaceholders(*notification, techNames)
                            : *notification;

                    // Notification click for first tech only, matching upstream behavior.
                    std::vector<TriggerNotificationAction> actions =
                        makeTileLocationActions(tilePtr, hooks);
                    if (!techNames.empty()) {
                        actions.push_back(TriggerNotificationAction::makeTech(techNames.front()));
                    }
                    sendNotification(
                        civPtr,
                        notificationText,
                        actions,
                        TriggerNotificationCategory::General,
                        {std::string(TriggerNotificationIcon::Science)},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::OneTimeDiscoverTech: {
            if (unique.params.empty()) return {};
            const std::string techName = unique.params[0];
            if (hooks.isTechResearched && hooks.isTechResearched(civPtr, techName)) return {};

            return [civPtr, techName, notification, triggerNotificationText, hooks]() -> bool {
                if (hooks.addCivTechnology) {
                    hooks.addCivTechnology(civPtr, techName);
                }
                const auto notificationText = getNotificationText(
                    notification,
                    triggerNotificationText,
                    "You have discovered the secrets of [" + techName + "]");
                if (notificationText.has_value()) {
                    sendNotification(
                        civPtr,
                        *notificationText,
                        {TriggerNotificationAction::makeTech(techName)},
                        TriggerNotificationCategory::General,
                        {std::string(TriggerNotificationIcon::Science)},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::OneTimeProvideResources: {
            if (unique.params.size() < 2 || !hooks.getRulesetTileResource) return {};
            const std::string amountParam = unique.params[0];
            const std::string resourceName = unique.params[1];
            const tile::TileResource* resource =
                hooks.getRulesetTileResource(ruleset, resourceName);
            if (resource == nullptr) return {};
            if (!hooks.isTileResourceStockpiled || !hooks.isTileResourceStockpiled(resource)) {
                return {};
            }

            return [civPtr, city, resource, amountParam, resourceName, notification,
                    triggerNotificationText, hooks]() -> bool {
                const int amount = parseIntStrict(amountParam);
                if (city != nullptr) {
                    if (hooks.cityGainStockpiledResource) {
                        hooks.cityGainStockpiledResource(city, resource, amount);
                    }
                } else {
                    if (hooks.civGainStockpiledResource) {
                        hooks.civGainStockpiledResource(civPtr, resource, amount);
                    }
                }

                const auto notificationText = getNotificationText(
                    notification,
                    triggerNotificationText,
                    "You have gained [" + std::to_string(amount) + "] [" + resourceName + "]");
                if (notificationText.has_value()) {
                    sendNotification(
                        civPtr,
                        *notificationText,
                        {},
                        TriggerNotificationCategory::General,
                        {resourceName},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::OneTimeConsumeResources: {
            if (unique.params.size() < 2 || !hooks.getRulesetTileResource) return {};
            const std::string amountParam = unique.params[0];
            const std::string resourceName = unique.params[1];
            const tile::TileResource* resource =
                hooks.getRulesetTileResource(ruleset, resourceName);
            if (resource == nullptr) return {};
            if (!hooks.isTileResourceStockpiled || !hooks.isTileResourceStockpiled(resource)) {
                return {};
            }

            return [civPtr, city, resource, amountParam, resourceName, notification,
                    triggerNotificationText, hooks]() -> bool {
                const int amount = parseIntStrict(amountParam);
                if (city != nullptr) {
                    if (hooks.cityGainStockpiledResource) {
                        hooks.cityGainStockpiledResource(city, resource, -amount);
                    }
                } else {
                    if (hooks.civGainStockpiledResource) {
                        hooks.civGainStockpiledResource(civPtr, resource, -amount);
                    }
                }

                const auto notificationText = getNotificationText(
                    notification,
                    triggerNotificationText,
                    "You have lost [" + std::to_string(amount) + "] [" + resourceName + "]");
                if (notificationText.has_value()) {
                    sendNotification(
                        civPtr,
                        *notificationText,
                        {},
                        TriggerNotificationCategory::General,
                        {resourceName},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::OneTimeGainResource: {
            if (unique.params.size() < 2) return {};
            const std::string amountParam = unique.params[0];
            const std::string resourceName = unique.params[1];
            const stats::GameResource* resource = resolveGameResource(ruleset, resourceName, hooks);
            if (resource == nullptr) return {};
            if (resource->isTileResource() &&
                !resolveIsGameResourceStockpiled(ruleset, resource, resourceName, hooks)) {
                return {};
            }

            const bool modifiedByGameSpeed = unique.isModifiedByGameSpeed();
            return [civPtr, city, resource, amountParam, resourceName, modifiedByGameSpeed,
                    notification, triggerNotificationText, hooks]() -> bool {
                int amount = parseIntStrict(amountParam);
                if (modifiedByGameSpeed) {
                    if (const auto stat = resource->asStat()) {
                        amount = kotlinRoundToInt(
                            static_cast<double>(amount) *
                            static_cast<double>(resolveSpeedStatCostModifier(civPtr, *stat, hooks)));
                    } else {
                        amount = kotlinRoundToInt(
                            static_cast<double>(amount) *
                            static_cast<double>(resolveSpeedModifier(civPtr, hooks)));
                    }
                }
                if (city != nullptr) {
                    if (hooks.cityAddGameResource) {
                        hooks.cityAddGameResource(city, resource, amount);
                    }
                } else {
                    if (hooks.civAddGameResource) {
                        hooks.civAddGameResource(civPtr, resource, amount);
                    }
                }

                const auto notificationText = getNotificationText(
                    notification,
                    triggerNotificationText,
                    "You have gained [" + std::to_string(amount) + "] [" + resourceName + "]");
                if (notificationText.has_value()) {
                    sendNotification(
                        civPtr,
                        *notificationText,
                        {},
                        TriggerNotificationCategory::General,
                        {resourceName},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::OneTimeSetStockpile: {
            if (unique.params.size() < 2) return {};
            const std::string resourceName = unique.params[0];
            const stats::GameResource* resource = resolveGameResource(ruleset, resourceName, hooks);
            if (resource == nullptr) return {};
            if (resource->isTileResource() &&
                !resolveIsGameResourceStockpiled(ruleset, resource, resourceName, hooks)) {
                return {};
            }

            const GameContext stockpileContext(GameContext::Params{
                .civInfo = civPtr,
                .city = city
            });
            const auto countableResult =
                resolveCountableAmount(unique.params[1], stockpileContext, hooks);
            if (!countableResult.has_value()) return {};

            const int baseRequired = *countableResult;
            const bool modifiedByGameSpeed = unique.isModifiedByGameSpeed();
            return [civPtr, city, resource, resourceName, baseRequired, modifiedByGameSpeed,
                    notification, triggerNotificationText, hooks]() -> bool {
                int amountRequired = baseRequired;
                if (modifiedByGameSpeed) {
                    if (const auto stat = resource->asStat()) {
                        amountRequired = kotlinRoundToInt(
                            static_cast<double>(amountRequired) *
                            static_cast<double>(resolveSpeedStatCostModifier(civPtr, *stat, hooks)));
                    } else {
                        amountRequired = kotlinRoundToInt(
                            static_cast<double>(amountRequired) *
                            static_cast<double>(resolveSpeedModifier(civPtr, hooks)));
                    }
                }
                if (city != nullptr) {
                    const int currentAmount = hooks.cityGetGameResource
                        ? hooks.cityGetGameResource(city, resource)
                        : 0;
                    const int missingAmount = amountRequired - currentAmount;
                    if (hooks.cityAddGameResource) {
                        hooks.cityAddGameResource(city, resource, missingAmount);
                    }
                } else {
                    const int currentAmount = hooks.civGetGameResource
                        ? hooks.civGetGameResource(civPtr, resource)
                        : 0;
                    const int missingAmount = amountRequired - currentAmount;
                    if (hooks.civAddGameResource) {
                        hooks.civAddGameResource(civPtr, resource, missingAmount);
                    }
                }

                const auto notificationText = getNotificationText(
                    notification,
                    triggerNotificationText,
                    "[" + resourceName + "] has been set to [" +
                        std::to_string(amountRequired) + "]");
                if (notificationText.has_value()) {
                    sendNotification(
                        civPtr,
                        *notificationText,
                        {},
                        TriggerNotificationCategory::General,
                        {resourceName},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::UnitsGainPromotion: {
            if (unique.params.size() < 2 || !hooks.getRulesetPromotion || !hooks.getCivUnits) {
                return {};
            }
            const std::string& filter = unique.params[0];
            const std::string promotionName = unique.params[1];
            const unit::Promotion* promotion = hooks.getRulesetPromotion(ruleset, promotionName);
            if (promotion == nullptr) return {};

            const std::vector<std::string> promotionUnitTypes = hooks.getPromotionUnitTypes
                ? hooks.getPromotionUnitTypes(promotion)
                : std::vector<std::string>{};

            std::vector<logic::map::mapunit::MapUnit*> unitsToPromote;
            for (auto* civUnit : hooks.getCivUnits(civPtr)) {
                if (civUnit == nullptr) continue;
                const bool matchesFilter = hooks.unitMatchesFilter &&
                    hooks.unitMatchesFilter(civUnit, filter, std::nullopt);
                const bool matchesType = promotionUnitTypes.empty() ||
                    (hooks.getUnitTypeName &&
                     gdx::contains(promotionUnitTypes, hooks.getUnitTypeName(civUnit)));
                if (matchesFilter && matchesType) {
                    unitsToPromote.push_back(civUnit);
                }
            }
            if (unitsToPromote.empty()) return {};

            return [civPtr, unitsToPromote, promotionName, notification, hooks]() -> bool {
                std::vector<logic::map::mapunit::MapUnit*> promotedUnits;
                for (auto* civUnit : unitsToPromote) {
                    if (civUnit == nullptr) continue;
                    if (hooks.unitHasPromotion && hooks.unitHasPromotion(civUnit, promotionName)) {
                        continue;
                    }
                    if (hooks.addUnitPromotion) {
                        hooks.addUnitPromotion(civUnit, promotionName, /*isFree=*/true);
                    }
                    promotedUnits.push_back(civUnit);
                }

                if (notification.has_value()) {
                    sendNotification(
                        civPtr,
                        *notification,
                        makeMapUnitActions(promotedUnits, hooks),
                        TriggerNotificationCategory::Units,
                        {promotionName},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::CityStateCanGiftGreatPeople: {
            // Sets initial city-state great person gift timer to half of its normal duration.
            return [civPtr, notification, hooks]() -> bool {
                const int halfTurns = hooks.getTurnsForGreatPersonFromCityState
                    ? (hooks.getTurnsForGreatPersonFromCityState(civPtr) / 2)
                    : 0;
                if (hooks.addCivFlag) {
                    hooks.addCivFlag(civPtr, std::string(kCivFlagCityStateGreatPersonGift), halfTurns);
                }
                if (notification.has_value()) {
                    sendNotification(
                        civPtr,
                        *notification,
                        {},
                        TriggerNotificationCategory::Diplomacy,
                        {std::string(TriggerNotificationIcon::CityState)},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::OneTimeGainStat: {
            if (unique.params.size() < 2) return {};
            const auto stat = stats::StatUtil::safeValueOf(unique.params[1]);
            const auto amountOpt = gdx::str::toIntOrNull(unique.params[0]);
            if (!stat.has_value() ||
                !stats::StatUtil::hasCivWideField(*stat) ||
                !amountOpt.has_value()) {
                return {};
            }

            const stats::Stat resolvedStat = *stat;
            const int baseAmount = *amountOpt;
            const bool modifiedByGameSpeed = unique.isModifiedByGameSpeed();

            return [civPtr, tilePtr, resolvedStat, baseAmount, modifiedByGameSpeed,
                    notification, triggerNotificationText, hooks]() -> bool {
                int statAmount = baseAmount;
                if (modifiedByGameSpeed) {
                    statAmount = kotlinRoundToInt(
                        static_cast<double>(statAmount) *
                        static_cast<double>(
                            resolveSpeedStatCostModifier(civPtr, resolvedStat, hooks)));
                }

                stats::Stats gainedStats;
                gainedStats.add(resolvedStat, static_cast<float>(statAmount));
                if (hooks.addCivStats) {
                    hooks.addCivStats(civPtr, gainedStats);
                }

                std::optional<std::string> filledNotification = notification;
                if (notification.has_value() &&
                    translations::hasPlaceholderParameters(*notification)) {
                    filledNotification = translations::fillPlaceholders(
                        *notification, {translations::tr(statAmount)});
                }

                const auto notificationText = getNotificationText(
                    filledNotification,
                    triggerNotificationText,
                    "Gained [" + gainedStats.toStringForNotifications() + "]");
                if (notificationText.has_value()) {
                    sendNotification(
                        civPtr,
                        *notificationText,
                        makeTileLocationActions(tilePtr, hooks),
                        TriggerNotificationCategory::General,
                        {stats::StatUtil::notificationIcon(resolvedStat)},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::OneTimeGainStatRange: {
            if (unique.params.size() < 3) return {};
            const auto stat = stats::StatUtil::safeValueOf(unique.params[2]);
            const auto firstOpt = gdx::str::toIntOrNull(unique.params[0]);
            const auto secondOpt = gdx::str::toIntOrNull(unique.params[1]);
            if (!stat.has_value() ||
                !stats::StatUtil::hasCivWideField(*stat) ||
                !firstOpt.has_value() ||
                !secondOpt.has_value()) {
                return {};
            }

            const stats::Stat resolvedStat = *stat;
            const int randomValue = randomInClosedRange(
                tileBasedRandom,
                std::min(*firstOpt, *secondOpt),
                std::max(*firstOpt, *secondOpt));
            const int finalStatAmount = unique.isModifiedByGameSpeed()
                ? kotlinRoundToInt(
                      static_cast<double>(randomValue) *
                      static_cast<double>(
                          resolveSpeedStatCostModifier(civPtr, resolvedStat, hooks)))
                : randomValue;

            return [civPtr, tilePtr, resolvedStat, finalStatAmount,
                    notification, triggerNotificationText, hooks]() -> bool {
                stats::Stats gainedStats;
                gainedStats.add(resolvedStat, static_cast<float>(finalStatAmount));
                if (hooks.addCivStats) {
                    hooks.addCivStats(civPtr, gainedStats);
                }

                std::optional<std::string> filledNotification = notification;
                if (notification.has_value() &&
                    translations::hasPlaceholderParameters(*notification)) {
                    filledNotification = translations::fillPlaceholders(
                        *notification, {translations::tr(finalStatAmount)});
                }

                const auto notificationText = getNotificationText(
                    filledNotification,
                    triggerNotificationText,
                    "Gained [" + gainedStats.toStringForNotifications() + "]");
                if (notificationText.has_value()) {
                    sendNotification(
                        civPtr,
                        *notificationText,
                        makeTileLocationActions(tilePtr, hooks),
                        TriggerNotificationCategory::General,
                        {stats::StatUtil::notificationIcon(resolvedStat)},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::OneTimeGainPantheon: {
            if (!hooks.getCivReligionState ||
                hooks.getCivReligionState(civPtr) != TriggerReligionState::None) {
                return {};
            }
            const int gainedFaith = hooks.getFaithForPantheon
                ? hooks.getFaithForPantheon(civPtr, 2)
                : 0;
            if (gainedFaith == 0) return {};

            return [civPtr, tilePtr, gainedFaith, notification, hooks]() -> bool {
                if (hooks.addCivStat) {
                    hooks.addCivStat(civPtr, stats::Stat::Faith, gainedFaith);
                }
                if (notification.has_value()) {
                    const std::string notificationText =
                        translations::hasPlaceholderParameters(*notification)
                            ? translations::fillPlaceholders(
                                  *notification, {translations::tr(gainedFaith)})
                            : *notification;
                    sendNotification(
                        civPtr,
                        notificationText,
                        makeTileLocationActions(tilePtr, hooks),
                        TriggerNotificationCategory::Religion,
                        {std::string(TriggerNotificationIcon::Faith)},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::OneTimeGainProphet: {
            if (unique.params.empty() ||
                !hooks.hasGreatProphetEquivalent ||
                !hooks.hasGreatProphetEquivalent(civPtr)) {
                return {};
            }
            const int faithForNext = hooks.getFaithForNextGreatProphet
                ? hooks.getFaithForNextGreatProphet(civPtr)
                : 0;
            const int gainedFaith = static_cast<int>(
                static_cast<float>(faithForNext) * (parseFloatStrict(unique.params[0]) / 100.0f));
            if (gainedFaith == 0) return {};

            return [civPtr, tilePtr, gainedFaith, notification, hooks]() -> bool {
                if (hooks.addCivStat) {
                    hooks.addCivStat(civPtr, stats::Stat::Faith, gainedFaith);
                }
                if (notification.has_value()) {
                    const std::string notificationText =
                        translations::hasPlaceholderParameters(*notification)
                            ? translations::fillPlaceholders(
                                  *notification, {translations::tr(gainedFaith)})
                            : *notification;
                    sendNotification(
                        civPtr,
                        notificationText,
                        makeTileLocationActions(tilePtr, hooks),
                        TriggerNotificationCategory::Religion,
                        {std::string(TriggerNotificationIcon::Faith)},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::OneTimeGainTechPercent: {
            if (unique.params.size() < 2) return {};
            const std::string tech = unique.params[1];
            const auto amount = gdx::str::toFloatOrNull(unique.params[0]);
            const bool researched = hooks.isTechResearched && hooks.isTechResearched(civPtr, tech);
            if (!amount.has_value() ||
                !checkHasRulesetTechnology(ruleset, tech, hooks) ||
                researched) {
                return {};
            }

            const int techCost = hooks.getTechCost ? hooks.getTechCost(civPtr, tech) : 0;
            const int scienceGain = kotlinRoundToInt(
                static_cast<double>(techCost) * static_cast<double>(*amount) / 100.0);
            if (scienceGain == 0) return {};

            return [civPtr, tilePtr, tech, scienceGain, notification, triggerNotificationText,
                    hooks]() -> bool {
                if (hooks.addCivTechProgress) {
                    hooks.addCivTechProgress(civPtr, tech, scienceGain);
                }

                std::optional<std::string> filledNotification = notification;
                if (notification.has_value() &&
                    translations::hasPlaceholderParameters(*notification)) {
                    filledNotification = translations::fillPlaceholders(
                        *notification, {translations::tr(scienceGain)});
                }

                const auto notificationText = getNotificationText(
                    filledNotification,
                    triggerNotificationText,
                    "You have gained [" + std::to_string(scienceGain) +
                        "] Science towards researching [" + tech + "]");
                if (notificationText.has_value()) {
                    sendNotification(
                        civPtr,
                        *notificationText,
                        makeTileLocationActions(tilePtr, hooks),
                        TriggerNotificationCategory::General,
                        {std::string(TriggerNotificationIcon::Science)},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::OneTimeFreeBelief: {
            if (unique.params.empty() || !hooks.isMajorCiv || !hooks.isMajorCiv(civPtr)) {
                return {};
            }
            const TriggerBeliefType beliefType = triggerBeliefTypeValueOf(unique.params[0]);
            const TriggerReligionState religionState = hooks.getCivReligionState
                ? hooks.getCivReligionState(civPtr)
                : TriggerReligionState::None;

            // Cannot add a formal religion belief to a civ that has not founded a religion.
            if ((beliefType != TriggerBeliefType::Pantheon &&
                 beliefType != TriggerBeliefType::Any) &&
                static_cast<int>(religionState) <=
                    static_cast<int>(TriggerReligionState::Pantheon)) {
                return {};
            }
            const int availableCount = hooks.getNumberOfBeliefsAvailable
                ? hooks.getNumberOfBeliefsAvailable(civPtr, beliefType)
                : 0;
            if (availableCount == 0) return {};

            return [civPtr, beliefType, notification, hooks]() -> bool {
                std::string religionIcon = triggerBeliefTypeName(beliefType);
                const TriggerReligionState currentState = hooks.getCivReligionState
                    ? hooks.getCivReligionState(civPtr)
                    : TriggerReligionState::None;
                if (beliefType == TriggerBeliefType::Any &&
                    static_cast<int>(currentState) <=
                        static_cast<int>(TriggerReligionState::Pantheon)) {
                    if (hooks.addFreeBeliefs) {
                        hooks.addFreeBeliefs(
                            civPtr, triggerBeliefTypeName(TriggerBeliefType::Pantheon), 1);
                    }
                    religionIcon = triggerBeliefTypeName(TriggerBeliefType::Pantheon);
                } else {
                    if (hooks.addFreeBeliefs) {
                        hooks.addFreeBeliefs(civPtr, triggerBeliefTypeName(beliefType), 1);
                    }
                }

                if (notification.has_value()) {
                    sendNotification(
                        civPtr,
                        *notification,
                        {},
                        TriggerNotificationCategory::Religion,
                        {std::string(TriggerNotificationIcon::Faith),
                         "ReligionIcons/" + religionIcon},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::OneTimeRevealEntireMap: {
            return [civPtr, gameInfo, tilePtr, notification, hooks]() -> bool {
                if (notification.has_value()) {
                    sendNotification(
                        civPtr,
                        *notification,
                        makeTileLocationActions(tilePtr, hooks),
                        TriggerNotificationCategory::General,
                        {std::string(TriggerNotificationIcon::Scout)},
                        hooks);
                }
                if (hooks.getAllMapTiles) {
                    const auto tiles = hooks.getAllMapTiles(gameInfo);
                    if (hooks.setTileExplored) {
                        for (auto* t : tiles) {
                            if (t != nullptr) {
                                hooks.setTileExplored(t, civPtr, true);
                            }
                        }
                    }
                    const bool isBarbarian = hooks.isCivBarbarian && hooks.isCivBarbarian(civPtr);
                    if (!isBarbarian && hooks.discoverNaturalWonders) {
                        hooks.discoverNaturalWonders(civPtr, tiles);
                    }
                }
                return true;
            };
        }

        case UniqueType::OneTimeRevealSpecificMapTiles: {
            if (tilePtr == nullptr || unique.params.size() < 3 || !hooks.getTilesInDistance) {
                return {};
            }
            // "Reveal up to [amount/'all'] [tileFilter] within a [amount] tile radius"
            const std::string& amount = unique.params[0];
            const std::string filter = unique.params[1];
            const int radius = parseIntStrict(unique.params[2]);
            const bool isAll = isAllKeyword(amount);

            std::vector<logic::map::tile::Tile*> explorableTiles;
            for (auto* candidate : hooks.getTilesInDistance(tilePtr, radius)) {
                if (candidate == nullptr) continue;
                const bool explored =
                    hooks.isTileExplored && hooks.isTileExplored(candidate, civPtr);
                const bool matches =
                    hooks.tileMatchesFilter && hooks.tileMatchesFilter(candidate, filter, civPtr);
                if (!explored && matches) {
                    explorableTiles.push_back(candidate);
                }
            }
            if (explorableTiles.empty()) return {};

            if (!isAll) {
                tileBasedRandom.shuffle(explorableTiles);
                const int limitCount = parseIntStrict(amount);
                const std::size_t keep = limitCount > 0
                    ? std::min<std::size_t>(
                          static_cast<std::size_t>(limitCount), explorableTiles.size())
                    : 0u;
                explorableTiles.resize(keep);
            }

            return [civPtr, explorableTiles, filter, notification, hooks]() -> bool {
                std::vector<TriggerNotificationAction> actions;
                actions.reserve(explorableTiles.size());
                for (auto* explorableTile : explorableTiles) {
                    if (explorableTile == nullptr) continue;
                    if (hooks.setTileExplored) {
                        hooks.setTileExplored(explorableTile, civPtr, true);
                    }
                    const TriggerHexCoord pos = resolveTilePosition(explorableTile, hooks);
                    if (hooks.setCivLastSeenImprovement) {
                        const auto imp = hooks.getTileImprovementName
                            ? hooks.getTileImprovementName(explorableTile)
                            : std::nullopt;
                        hooks.setCivLastSeenImprovement(civPtr, pos, imp);
                    }
                    actions.push_back(TriggerNotificationAction::makeLocation(pos));
                }

                if (notification.has_value()) {
                    const std::string icon = (filter == kBarbarianEncampment)
                        ? std::string(TriggerNotificationIcon::Barbarians)
                        : std::string(TriggerNotificationIcon::Scout);
                    sendNotification(
                        civPtr,
                        *notification,
                        actions,
                        TriggerNotificationCategory::War,
                        {icon},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::OneTimeRevealCrudeMap: {
            if (tilePtr == nullptr || unique.params.size() < 3 || !hooks.getTilesAtDistance) {
                return {};
            }
            // "From a randomly chosen tile [amount] tiles away from the ruins,
            // reveal tiles up to [amount] tiles away with [amount]% chance"
            const int distance = parseIntStrict(unique.params[0]);
            const int radius = parseIntStrict(unique.params[1]);
            const float chance = parseFloatStrict(unique.params[2]) / 100.0f;

            std::vector<logic::map::tile::Tile*> candidates;
            for (auto* candidate : hooks.getTilesAtDistance(tilePtr, distance)) {
                if (candidate == nullptr) continue;
                const bool explored =
                    hooks.isTileExplored && hooks.isTileExplored(candidate, civPtr);
                if (!explored) {
                    candidates.push_back(candidate);
                }
            }
            if (candidates.empty()) return {};

            logic::map::tile::Tile* revealCenter = tileBasedRandom.random(candidates);
            if (revealCenter == nullptr) return {};

            return [civPtr, tilePtr, revealCenter, radius, chance, tileBasedRandom,
                    notification, hooks]() mutable -> bool {
                if (hooks.getTilesInDistance && hooks.setTileExplored) {
                    for (auto* t : hooks.getTilesInDistance(revealCenter, radius)) {
                        if (t != nullptr && tileBasedRandom.nextFloat() < chance) {
                            hooks.setTileExplored(t, civPtr, true);
                        }
                    }
                }
                if (hooks.updateCivViewableTiles) {
                    hooks.updateCivViewableTiles(civPtr);
                }
                if (notification.has_value()) {
                    sendNotification(
                        civPtr,
                        *notification,
                        {TriggerNotificationAction::makeLocation(
                            resolveTilePosition(tilePtr, hooks))},
                        TriggerNotificationCategory::General,
                        {std::string(TriggerNotificationIcon::Ruins)},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::OneTimeTriggerVoting: {
            return [civPtr, gameInfo, notification, hooks]() -> bool {
                const int turnsBetweenVotes = hooks.getTurnsBetweenDiplomaticVotes
                    ? hooks.getTurnsBetweenDiplomaticVotes(civPtr)
                    : 0;
                if (hooks.getCivilizations && hooks.addCivFlag) {
                    for (auto* civ : hooks.getCivilizations(gameInfo)) {
                        if (civ == nullptr) continue;
                        const bool isBarb = hooks.isCivBarbarian && hooks.isCivBarbarian(civ);
                        const bool isSpec = hooks.isCivSpectator && hooks.isCivSpectator(civ);
                        if (!isBarb && !isSpec) {
                            hooks.addCivFlag(
                                civ,
                                std::string(kCivFlagTurnsTillNextDiplomaticVote),
                                turnsBetweenVotes);
                        }
                    }
                }
                if (notification.has_value()) {
                    sendNotification(
                        civPtr,
                        *notification,
                        {},
                        TriggerNotificationCategory::General,
                        {std::string(TriggerNotificationIcon::Diplomacy)},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::OneTimeGlobalSpiesWhenEnteringEra: {
            if (!hooks.isMajorCiv || !hooks.isMajorCiv(civPtr)) return {};
            if (!hooks.isEspionageEnabled || !hooks.isEspionageEnabled(gameInfo)) return {};

            return [civPtr, gameInfo, hooks]() -> bool {
                const std::string currentEra = hooks.getCivEraName
                    ? hooks.getCivEraName(civPtr)
                    : "";
                if (!hooks.getAliveMajorCivs) return true;
                for (auto* otherCiv : hooks.getAliveMajorCivs(gameInfo)) {
                    if (otherCiv == nullptr) continue;
                    const bool alreadyEarned =
                        hooks.hasEraSpyEarnedFor && hooks.hasEraSpyEarnedFor(otherCiv, currentEra);
                    if (!alreadyEarned) {
                        Spy* spy = hooks.addCivSpy ? hooks.addCivSpy(otherCiv) : nullptr;
                        if (hooks.markEraSpyEarnedFor) {
                            hooks.markEraSpyEarnedFor(otherCiv, currentEra);
                        }
                        if (spy != nullptr && hooks.addSpyNotification) {
                            const std::string spyName =
                                hooks.getSpyName ? hooks.getSpyName(spy) : "";
                            const bool knowsSource = (otherCiv == civPtr) ||
                                (hooks.civKnowsCiv && hooks.civKnowsCiv(otherCiv, civPtr));
                            if (knowsSource) {
                                hooks.addSpyNotification(
                                    spy, "We have recruited [" + spyName + "] as a spy!");
                            } else {
                                hooks.addSpyNotification(
                                    spy,
                                    "After [an unknown civilization] entered the [" + currentEra +
                                        "], we have recruited [" + spyName + "] as a spy!");
                            }
                        }
                    }
                }
                return true;
            };
        }

        case UniqueType::OneTimeSpiesLevelUp: {
            if (!hooks.isMajorCiv || !hooks.isMajorCiv(civPtr)) return {};
            if (!hooks.isEspionageEnabled || !hooks.isEspionageEnabled(gameInfo)) return {};
            if (unique.params.empty()) return {};

            const std::string amountParam = unique.params[0];
            return [civPtr, amountParam, hooks]() -> bool {
                if (hooks.getCivSpies && hooks.levelUpSpy) {
                    const int amount = parseIntStrict(amountParam);
                    for (auto* spy : hooks.getCivSpies(civPtr)) {
                        if (spy != nullptr) {
                            hooks.levelUpSpy(spy, amount);
                        }
                    }
                }
                return true;
            };
        }

        case UniqueType::OneTimeGainSpy: {
            if (!hooks.isMajorCiv || !hooks.isMajorCiv(civPtr)) return {};
            if (!hooks.isEspionageEnabled || !hooks.isEspionageEnabled(gameInfo)) return {};

            return [civPtr, hooks]() -> bool {
                if (hooks.addCivSpy) {
                    Spy* spy = hooks.addCivSpy(civPtr);
                    if (spy != nullptr && hooks.addSpyNotification) {
                        const std::string spyName = hooks.getSpyName ? hooks.getSpyName(spy) : "";
                        hooks.addSpyNotification(
                            spy, "We have recruited [" + spyName + "] as a spy!");
                    }
                }
                return true;
            };
        }

        case UniqueType::OneTimeTakeOverTilesInCity: {
            if (unique.params.size() < 2 || !hooks.chooseNewTileToOwn) return {};
            const std::string amountParam = unique.params[0];
            const std::string cityFilter = unique.params[1];
            logic::city::City* const relevantCityPtr = getRelevantCity();
            const auto initialCities =
                computeApplicableCities(civPtr, relevantCityPtr, cityFilter, hooks);
            if (initialCities.empty()) return {};
            const bool anyHasTile = gdx::any(initialCities, [&](logic::city::City* c) {
                return c != nullptr && hooks.chooseNewTileToOwn(c) != nullptr;
            });
            if (!anyHasTile) return {};

            return [civPtr, relevantCityPtr, amountParam, cityFilter, notification, hooks]() -> bool {
                const auto applicableCities =
                    computeApplicableCities(civPtr, relevantCityPtr, cityFilter, hooks);
                const int positiveAmount = parseIntStrict(amountParam);
                for (auto* applicableCity : applicableCities) {
                    if (applicableCity == nullptr) continue;
                    for (int i = 0; i < positiveAmount; ++i) {
                        logic::map::tile::Tile* tileToOwn = hooks.chooseNewTileToOwn(applicableCity);
                        if (tileToOwn == nullptr) break;
                        if (hooks.cityTakeOwnership) {
                            hooks.cityTakeOwnership(applicableCity, tileToOwn);
                        }
                    }
                }
                if (notification.has_value()) {
                    sendNotification(
                        civPtr,
                        *notification,
                        makeCityLocationActions(applicableCities, hooks),
                        TriggerNotificationCategory::Cities,
                        {std::string(TriggerNotificationIcon::City)},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::GainFreeBuildings: {
            if (unique.params.size() < 2 || !hooks.getCivEquivalentBuilding) return {};
            const Building* freeBuilding = hooks.getCivEquivalentBuilding(civPtr, unique.params[0]);
            if (freeBuilding == nullptr) return {};
            const std::string cityFilter = unique.params[1];
            logic::city::City* const relevantCityPtr = getRelevantCity();
            const auto initialCities =
                computeApplicableCities(civPtr, relevantCityPtr, cityFilter, hooks);
            if (initialCities.empty()) return {};

            const std::string freeBuildingName = hooks.getBuildingName
                ? hooks.getBuildingName(freeBuilding)
                : unique.params[0];

            return [civPtr, relevantCityPtr, cityFilter, freeBuilding, freeBuildingName,
                    hooks]() -> bool {
                const auto applicableCities =
                    computeApplicableCities(civPtr, relevantCityPtr, cityFilter, hooks);
                for (auto* applicableCity : applicableCities) {
                    if (applicableCity == nullptr) continue;
                    if (hooks.addFreeBuildingProvidedFromCity) {
                        hooks.addFreeBuildingProvidedFromCity(
                            applicableCity, resolveCityId(applicableCity, hooks), freeBuildingName);
                    }
                    if (hooks.cityContainsBuildingOrEquivalent &&
                        hooks.cityContainsBuildingOrEquivalent(applicableCity, freeBuildingName)) {
                        continue;
                    }
                    if (hooks.completeCityConstruction) {
                        hooks.completeCityConstruction(applicableCity, freeBuilding);
                    }
                }
                return true;
            };
        }

        case UniqueType::FreeStatBuildings: {
            if (unique.params.size() < 2) return {};
            const auto stat = stats::StatUtil::safeValueOf(unique.params[0]);
            if (!stat.has_value()) return {};
            const stats::Stat resolvedStat = *stat;
            const std::string amountParam = unique.params[1];

            return [civPtr, resolvedStat, amountParam, hooks]() -> bool {
                if (hooks.addCivFreeStatBuildings) {
                    hooks.addCivFreeStatBuildings(civPtr, resolvedStat, parseIntStrict(amountParam));
                }
                return true;
            };
        }

        case UniqueType::FreeSpecificBuildings: {
            if (unique.params.size() < 2 || !hooks.getRulesetBuilding) return {};
            const Building* building = hooks.getRulesetBuilding(ruleset, unique.params[0]);
            if (building == nullptr) return {};
            const std::string amountParam = unique.params[1];

            return [civPtr, building, amountParam, hooks]() -> bool {
                if (hooks.addCivFreeBuildings) {
                    hooks.addCivFreeBuildings(civPtr, building, parseIntStrict(amountParam));
                }
                return true;
            };
        }

        case UniqueType::RemoveBuilding: {
            if (unique.params.size() < 2) return {};
            const std::string buildingFilter = unique.params[0];
            const std::string cityFilter = unique.params[1];
            logic::city::City* const relevantCityPtr = getRelevantCity();
            const auto initialCities =
                computeApplicableCities(civPtr, relevantCityPtr, cityFilter, hooks);
            if (initialCities.empty()) return {};

            return [civPtr, relevantCityPtr, buildingFilter, cityFilter, notification,
                    hooks]() -> bool {
                const auto applicableCities =
                    computeApplicableCities(civPtr, relevantCityPtr, cityFilter, hooks);
                for (auto* applicableCity : applicableCities) {
                    if (applicableCity == nullptr || !hooks.getCityBuiltBuildings) continue;
                    const GameContext cityState = resolveCityState(applicableCity, hooks);
                    std::vector<const Building*> buildingsToRemove;
                    for (const auto* b : hooks.getCityBuiltBuildings(applicableCity)) {
                        if (b != nullptr && hooks.buildingMatchesFilter &&
                            hooks.buildingMatchesFilter(b, buildingFilter, cityState)) {
                            buildingsToRemove.push_back(b);
                        }
                    }
                    if (hooks.removeCityBuilding) {
                        for (const auto* building : buildingsToRemove) {
                            hooks.removeCityBuilding(applicableCity, building);
                        }
                    }
                }
                if (notification.has_value()) {
                    sendNotification(
                        civPtr,
                        *notification,
                        makeCityLocationActions(applicableCities, hooks),
                        TriggerNotificationCategory::Cities,
                        {std::string(TriggerNotificationIcon::Construction)},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::OneTimeSellBuilding: {
            if (unique.params.size() < 2) return {};
            const std::string buildingFilter = unique.params[0];
            const std::string cityFilter = unique.params[1];
            logic::city::City* const relevantCityPtr = getRelevantCity();
            const auto initialCities =
                computeApplicableCities(civPtr, relevantCityPtr, cityFilter, hooks);
            if (initialCities.empty()) return {};

            return [civPtr, relevantCityPtr, buildingFilter, cityFilter, notification,
                    hooks]() -> bool {
                const auto applicableCities =
                    computeApplicableCities(civPtr, relevantCityPtr, cityFilter, hooks);
                for (auto* applicableCity : applicableCities) {
                    if (applicableCity == nullptr || !hooks.getCityBuiltBuildings) continue;
                    const GameContext cityState = resolveCityState(applicableCity, hooks);
                    std::vector<const Building*> buildingsToSell;
                    for (const auto* b : hooks.getCityBuiltBuildings(applicableCity)) {
                        if (b != nullptr &&
                            hooks.buildingMatchesFilter &&
                            hooks.buildingMatchesFilter(b, buildingFilter, cityState) &&
                            hooks.isBuildingSellable &&
                            hooks.isBuildingSellable(b)) {
                            buildingsToSell.push_back(b);
                        }
                    }
                    if (hooks.sellCityBuilding) {
                        for (const auto* building : buildingsToSell) {
                            hooks.sellCityBuilding(applicableCity, building);
                        }
                    }
                }
                if (notification.has_value()) {
                    sendNotification(
                        civPtr,
                        *notification,
                        makeCityLocationActions(applicableCities, hooks),
                        TriggerNotificationCategory::Cities,
                        {std::string(TriggerNotificationIcon::Gold)},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::OneTimeUnitHeal: {
            if (unit == nullptr || unique.params.size() < 2) return {};
            if (hooks.getUnitHealth && hooks.getUnitHealth(unit) == 100) return {};
            const std::string amountParam = unique.params[1];
            return [unit, civPtr, amountParam, notification, hooks]() -> bool {
                if (hooks.healUnitBy) {
                    hooks.healUnitBy(unit, parseIntStrict(amountParam));
                }
                if (notification.has_value()) {
                    logic::civilization::Civilization* unitCiv = resolveUnitCiv(unit, hooks);
                    sendNotification(
                        unitCiv != nullptr ? unitCiv : civPtr,
                        *notification,
                        {makeMapUnitAction(unit, hooks)},
                        TriggerNotificationCategory::Units,
                        {resolveUnitName(unit, hooks), "Heal Instantly"},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::OneTimeUnitDamage: {
            if (unit == nullptr || unique.params.size() < 2) return {};
            const std::string amountParam = unique.params[1];
            return [unit, civPtr, amountParam, notification, hooks]() -> bool {
                if (hooks.unitTakeDamage) {
                    hooks.unitTakeDamage(unit, parseIntStrict(amountParam));
                }
                if (notification.has_value()) {
                    logic::civilization::Civilization* unitCiv = resolveUnitCiv(unit, hooks);
                    sendNotification(
                        unitCiv != nullptr ? unitCiv : civPtr,
                        *notification,
                        {makeMapUnitAction(unit, hooks)},
                        TriggerNotificationCategory::Units,
                        {resolveUnitName(unit, hooks)},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::OneTimeUnitGainXP: {
            if (unit == nullptr || unique.params.size() < 2) return {};
            const std::string amountParam = unique.params[1];
            return [unit, civPtr, amountParam, notification, hooks]() -> bool {
                if (hooks.addUnitXP) {
                    hooks.addUnitXP(unit, parseIntStrict(amountParam));
                }
                if (notification.has_value()) {
                    logic::civilization::Civilization* unitCiv = resolveUnitCiv(unit, hooks);
                    sendNotification(
                        unitCiv != nullptr ? unitCiv : civPtr,
                        *notification,
                        {makeMapUnitAction(unit, hooks)},
                        TriggerNotificationCategory::Units,
                        {resolveUnitName(unit, hooks), "UnitActionIcons/Promote"},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::OneTimeUnitGainMovement:
        case UniqueType::OneTimeUnitLoseMovement: {
            if (unit == nullptr || unique.params.size() < 2) return {};
            const bool isLose = (*unique.type == UniqueType::OneTimeUnitLoseMovement);
            const std::string amountParam = unique.params[1];
            return [unit, civPtr, isLose, amountParam, notification, hooks]() -> bool {
                const float rawAmount = parseFloatStrict(amountParam);
                const float movementToUse = isLose ? rawAmount : -rawAmount;
                if (hooks.unitUseMovementPoints) {
                    hooks.unitUseMovementPoints(unit, movementToUse);
                }
                if (notification.has_value()) {
                    logic::civilization::Civilization* unitCiv = resolveUnitCiv(unit, hooks);
                    sendNotification(
                        unitCiv != nullptr ? unitCiv : civPtr,
                        *notification,
                        {makeMapUnitAction(unit, hooks)},
                        TriggerNotificationCategory::Units,
                        {resolveUnitName(unit, hooks)},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::OneTimeUnitGainStatus: {
            if (unit == nullptr || unique.params.size() < 3) return {};
            logic::civilization::Civilization* unitCiv = resolveUnitCiv(unit, hooks);
            Ruleset* unitRuleset =
                unitCiv != nullptr ? resolveCivRuleset(unitCiv, hooks) : ruleset;
            if (unitRuleset == nullptr) unitRuleset = ruleset;
            const std::string statusName = unique.params[1];
            if (!checkHasRulesetPromotion(unitRuleset, statusName, hooks)) return {};

            const std::string turnsParam = unique.params[2];
            return [unit, civPtr, statusName, turnsParam, notification, hooks]() -> bool {
                if (hooks.unitSetStatus) {
                    hooks.unitSetStatus(unit, statusName, parseIntStrict(turnsParam));
                }
                if (notification.has_value()) {
                    logic::civilization::Civilization* notifyCiv = resolveUnitCiv(unit, hooks);
                    sendNotification(
                        notifyCiv != nullptr ? notifyCiv : civPtr,
                        *notification,
                        {makeMapUnitAction(unit, hooks)},
                        TriggerNotificationCategory::Units,
                        {resolveUnitName(unit, hooks), statusName},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::OneTimeUnitLoseStatus: {
            if (unit == nullptr || unique.params.size() < 2) return {};
            const std::string statusName = unique.params[1];
            if (!hooks.unitHasStatus || !hooks.unitHasStatus(unit, statusName)) return {};

            return [unit, civPtr, statusName, notification, hooks]() -> bool {
                if (hooks.unitRemoveStatus) {
                    hooks.unitRemoveStatus(unit, statusName);
                }
                if (notification.has_value()) {
                    logic::civilization::Civilization* notifyCiv = resolveUnitCiv(unit, hooks);
                    sendNotification(
                        notifyCiv != nullptr ? notifyCiv : civPtr,
                        *notification,
                        {makeMapUnitAction(unit, hooks)},
                        TriggerNotificationCategory::Units,
                        {resolveUnitName(unit, hooks), statusName},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::OneTimeUnitDestroyed: {
            if (unit == nullptr) return {};
            return [unit, civPtr, notification, hooks]() -> bool {
                if (notification.has_value()) {
                    logic::civilization::Civilization* notifyCiv = resolveUnitCiv(unit, hooks);
                    const logic::map::tile::Tile* unitTile = resolveUnitCurrentTile(unit, hooks);
                    sendNotification(
                        notifyCiv != nullptr ? notifyCiv : civPtr,
                        *notification,
                        {TriggerNotificationAction::makeLocation(
                            resolveTilePosition(unitTile, hooks))},
                        TriggerNotificationCategory::Units,
                        {resolveUnitName(unit, hooks), "OtherIcons/DisbandUnit"},
                        hooks);
                }
                if (hooks.destroyUnit) {
                    hooks.destroyUnit(unit);
                }
                return true;
            };
        }

        case UniqueType::OneTimeUnitUpgrade:
        case UniqueType::OneTimeUnitSpecialUpgrade: {
            if (unit == nullptr || !hooks.getUnitUpgradesOfKind || !hooks.canUnitPerformUpgrade) {
                return {};
            }
            const bool isSpecial = (*unique.type == UniqueType::OneTimeUnitSpecialUpgrade);
            const auto candidates = hooks.getUnitUpgradesOfKind(unit, isSpecial);
            std::optional<UnitUpgradeCandidate> bestUpgrade;
            for (const auto& candidate : candidates) {
                if (!hooks.canUnitPerformUpgrade(unit, candidate, /*isFree=*/true)) continue;
                if (!bestUpgrade.has_value() ||
                    candidate.upgradedUnitCost < bestUpgrade->upgradedUnitCost) {
                    bestUpgrade = candidate;
                }
            }
            if (!bestUpgrade.has_value()) return {};

            const UnitUpgradeCandidate chosenUpgrade = *bestUpgrade;
            return [unit, civPtr, chosenUpgrade, notification, hooks]() -> bool {
                if (hooks.performUnitUpgrade) {
                    hooks.performUnitUpgrade(unit, chosenUpgrade, /*isFree=*/true);
                }
                if (notification.has_value()) {
                    logic::civilization::Civilization* notifyCiv = resolveUnitCiv(unit, hooks);
                    sendNotification(
                        notifyCiv != nullptr ? notifyCiv : civPtr,
                        *notification,
                        {makeMapUnitAction(unit, hooks)},
                        TriggerNotificationCategory::Units,
                        {resolveUnitName(unit, hooks), "UnitActionIcons/Upgrade"},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::OneTimeUnitGainPromotion: {
            if (unit == nullptr || unique.params.size() < 2) return {};
            logic::civilization::Civilization* unitCiv = resolveUnitCiv(unit, hooks);
            Ruleset* unitRuleset =
                unitCiv != nullptr ? resolveCivRuleset(unitCiv, hooks) : ruleset;
            if (unitRuleset == nullptr) unitRuleset = ruleset;
            const std::string promotion = unique.params[1];
            if (!checkHasRulesetPromotion(unitRuleset, promotion, hooks)) return {};

            return [unit, civPtr, promotion, notification, hooks]() -> bool {
                if (hooks.addUnitPromotion) {
                    hooks.addUnitPromotion(unit, promotion, /*isFree=*/true);
                }
                if (notification.has_value()) {
                    logic::civilization::Civilization* notifyCiv = resolveUnitCiv(unit, hooks);
                    sendNotification(
                        notifyCiv != nullptr ? notifyCiv : civPtr,
                        *notification,
                        {makeMapUnitAction(unit, hooks)},
                        TriggerNotificationCategory::Units,
                        {resolveUnitName(unit, hooks), promotion},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::OneTimeUnitRemovePromotion: {
            if (unit == nullptr || unique.params.size() < 2) return {};
            logic::civilization::Civilization* unitCiv = resolveUnitCiv(unit, hooks);
            Ruleset* unitRuleset =
                unitCiv != nullptr ? resolveCivRuleset(unitCiv, hooks) : ruleset;
            if (unitRuleset == nullptr) unitRuleset = ruleset;
            const std::string promotion = unique.params[1];
            if (!checkHasRulesetPromotion(unitRuleset, promotion, hooks)) return {};

            return [unit, civPtr, promotion, notification, hooks]() -> bool {
                if (hooks.removeUnitPromotion) {
                    hooks.removeUnitPromotion(unit, promotion);
                }
                if (notification.has_value()) {
                    logic::civilization::Civilization* notifyCiv = resolveUnitCiv(unit, hooks);
                    sendNotification(
                        notifyCiv != nullptr ? notifyCiv : civPtr,
                        *notification,
                        {makeMapUnitAction(unit, hooks)},
                        TriggerNotificationCategory::Units,
                        {resolveUnitName(unit, hooks), promotion},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::OneTimeRemoveResourcesFromTile: {
            if (tilePtr == nullptr || unique.params.empty() || !hooks.getTileResource) {
                return {};
            }
            const tile::TileResource* resource = hooks.getTileResource(tilePtr);
            if (resource == nullptr) return {};
            const std::string& resourceFilter = unique.params[0];
            if (!hooks.tileResourceMatchesFilter ||
                !hooks.tileResourceMatchesFilter(resource, resourceFilter)) {
                return {};
            }

            return [tilePtr, hooks]() -> bool {
                if (hooks.clearTileResource) {
                    hooks.clearTileResource(tilePtr);
                }
                return true;
            };
        }

        case UniqueType::OneTimeRemoveImprovementsFromTile: {
            if (tilePtr == nullptr || unique.params.empty() || !hooks.getTileImprovement) {
                return {};
            }
            const tile::TileImprovement* tileImprovement = hooks.getTileImprovement(tilePtr);
            if (tileImprovement == nullptr) return {};
            const std::string improvementFilter = unique.params[0];
            if (!hooks.tileImprovementMatchesFilter ||
                !hooks.tileImprovementMatchesFilter(tileImprovement, improvementFilter)) {
                return {};
            }

            return [tilePtr, improvementFilter, hooks]() -> bool {
                // Do not remove the improvement if only removing roads.
                if (improvementFilter != kAllRoad) {
                    if (hooks.removeTileImprovement) {
                        hooks.removeTileImprovement(tilePtr);
                    }
                }
                // Remove roads if desired.
                if (improvementFilter == kUppercaseAll || improvementFilter == kAllRoad) {
                    if (hooks.removeTileRoad) {
                        hooks.removeTileRoad(tilePtr);
                    }
                }
                return true;
            };
        }

        case UniqueType::OneTimeChangeTerrain: {
            if (tilePtr == nullptr || unique.params.empty() || !hooks.getRulesetTerrain) {
                return {};
            }
            const tile::Terrain* terrain = hooks.getRulesetTerrain(ruleset, unique.params[0]);
            if (terrain == nullptr) return {};

            const std::string terrainName = hooks.getTerrainName
                ? hooks.getTerrainName(terrain)
                : unique.params[0];
            if (terrainName == kRiver) {
                return getOneTimeChangeRiverTriggerFunction(tilePtr);
            }

            const tile::TerrainType terrainType = hooks.getTerrainType
                ? hooks.getTerrainType(terrain)
                : tile::TerrainType::Land;
            if (tile::isBaseTerrain(terrainType) &&
                hooks.getTileBaseTerrainName &&
                hooks.getTileBaseTerrainName(tilePtr) == terrainName) {
                return {};
            }
            if (hooks.isTileCityCenter &&
                hooks.isTileCityCenter(tilePtr) &&
                terrainType != tile::TerrainType::Land) {
                return {};
            }
            if (hooks.tileHasTerrainFeature && hooks.tileHasTerrainFeature(tilePtr, terrainName)) {
                return {};
            }
            if (terrainType == tile::TerrainType::TerrainFeature) {
                const std::string lastTerrainName = hooks.getTileLastTerrainName
                    ? hooks.getTileLastTerrainName(tilePtr)
                    : "";
                if (!hooks.terrainOccursOn || !hooks.terrainOccursOn(terrain, lastTerrainName)) {
                    return {};
                }
            }

            return [tilePtr, ruleset, terrain, terrainName, terrainType, hooks]() -> bool {
                switch (terrainType) {
                    case tile::TerrainType::Land:
                    case tile::TerrainType::Water:
                        if (hooks.setTileBaseTerrain) {
                            hooks.setTileBaseTerrain(tilePtr, terrain);
                        }
                        break;
                    case tile::TerrainType::TerrainFeature:
                        if (hooks.addTileTerrainFeature) {
                            hooks.addTileTerrainFeature(tilePtr, terrainName);
                        }
                        break;
                    case tile::TerrainType::NaturalWonder:
                        if (hooks.placeNaturalWonderOnTile) {
                            hooks.placeNaturalWonderOnTile(terrain, tilePtr);
                        }
                        break;
                }
                if (hooks.normalizeTileToRuleset) {
                    hooks.normalizeTileToRuleset(tilePtr, ruleset);
                }
                if (hooks.getTileUnits && hooks.canUnitPassThroughTile &&
                    hooks.teleportUnitToClosestMoveableTile) {
                    std::vector<logic::map::mapunit::MapUnit*> unitsToTeleport;
                    for (auto* tileUnit : hooks.getTileUnits(tilePtr)) {
                        if (tileUnit != nullptr && !hooks.canUnitPassThroughTile(tileUnit, tilePtr)) {
                            unitsToTeleport.push_back(tileUnit);
                        }
                    }
                    for (auto* tileUnit : unitsToTeleport) {
                        hooks.teleportUnitToClosestMoveableTile(tileUnit);
                    }
                }
                return true;
            };
        }

        case UniqueType::OneTimeAddResource: {
            if (tilePtr == nullptr || unique.params.empty() || !hooks.getRulesetTileResource) {
                return {};
            }
            const std::string& resourceName = unique.params[0];
            const tile::TileResource* resource =
                hooks.getRulesetTileResource(ruleset, resourceName);
            if (resource == nullptr) return {};

            const std::string baseTerrain = hooks.getTileBaseTerrainName
                ? hooks.getTileBaseTerrainName(tilePtr)
                : "";
            const auto allowedTerrains = hooks.getTileResourceTerrainsCanBeFoundOn
                ? hooks.getTileResourceTerrainsCanBeFoundOn(resource)
                : std::vector<std::string>{};
            const bool canBeFoundHere = gdx::any(allowedTerrains, [&](const std::string& t) {
                return t == baseTerrain ||
                    (hooks.tileHasTerrainFeature && hooks.tileHasTerrainFeature(tilePtr, t));
            });
            if (!canBeFoundHere) return {};

            return [tilePtr, ruleset, resource, hooks]() -> bool {
                // Remove any original resource first.
                if (hooks.getTileResource && hooks.getTileResource(tilePtr) != nullptr) {
                    if (hooks.clearTileResource) {
                        hooks.clearTileResource(tilePtr);
                    }
                }
                // Place resource as minor deposit (matches place resource command).
                if (hooks.setTileResource) {
                    hooks.setTileResource(tilePtr, resource, /*majorDeposit=*/false);
                }
                if (hooks.getTileOwner && hooks.updateCivResources) {
                    if (auto* owner = hooks.getTileOwner(tilePtr)) {
                        hooks.updateCivResources(owner);
                    }
                }
                if (hooks.normalizeTileToRuleset) {
                    hooks.normalizeTileToRuleset(tilePtr, ruleset);
                }
                return true;
            };
        }

        case UniqueType::OneTimeTakeOverTilesInRadius: {
            if (tilePtr == nullptr || unique.params.size() < 2 || !hooks.getCivCities ||
                !hooks.getTilesInDistance) {
                return {};
            }
            const auto civCities = hooks.getCivCities(civPtr);
            if (civCities.empty()) return {};

            const std::string& tileFilter = unique.params[0];
            const int radius = parseIntStrict(unique.params[1]);
            if (radius < 0) return {};

            std::vector<logic::map::tile::Tile*> tilesToTakeOver;
            for (auto* candidate : hooks.getTilesInDistance(tilePtr, radius)) {
                if (candidate == nullptr) continue;
                const bool isCenter = hooks.isTileCityCenter && hooks.isTileCityCenter(candidate);
                const bool matches = hooks.tileMatchesFilter &&
                    hooks.tileMatchesFilter(candidate, tileFilter, nullptr);
                const auto* owner = hooks.getTileOwner ? hooks.getTileOwner(candidate) : nullptr;
                if (!isCenter && matches && owner != civPtr) {
                    tilesToTakeOver.push_back(candidate);
                }
            }
            if (tilesToTakeOver.empty()) return {};

            // Lower priority score is better.
            auto cityPriority = [&](const logic::city::City* c) -> int {
                const auto* center = resolveCityCenterTile(c, hooks);
                const int distance = (center != nullptr && hooks.getTileAerialDistance)
                    ? hooks.getTileAerialDistance(center, tilePtr)
                    : 0;
                const int razePenalty = (hooks.isCityBeingRazed && hooks.isCityBeingRazed(c)) ? 5 : 0;
                return distance + razePenalty;
            };

            gdx::OrderedSet<logic::city::City*> citiesWithAdjacentTiles;
            for (auto* t : tilesToTakeOver) {
                if (hooks.getTileNeighbors) {
                    for (auto* neighbor : hooks.getTileNeighbors(t)) {
                        if (auto* owning = resolveTileOwningCity(neighbor, hooks)) {
                            if (resolveCityCiv(owning, hooks) == civPtr) {
                                citiesWithAdjacentTiles.insert(owning);
                            }
                        }
                    }
                }
                if (auto* owning = resolveTileOwningCity(t, hooks)) {
                    if (resolveCityCiv(owning, hooks) == civPtr) {
                        citiesWithAdjacentTiles.insert(owning);
                    }
                }
            }

            logic::city::City* cityToAddTo = nullptr;
            int bestPriority = std::numeric_limits<int>::max();
            if (!citiesWithAdjacentTiles.empty()) {
                for (auto* c : citiesWithAdjacentTiles) {
                    const int prio = cityPriority(c);
                    if (cityToAddTo == nullptr || prio < bestPriority) {
                        cityToAddTo = c;
                        bestPriority = prio;
                    }
                }
            } else {
                for (auto* c : civCities) {
                    if (c == nullptr) continue;
                    const int prio = cityPriority(c);
                    if (cityToAddTo == nullptr || prio < bestPriority) {
                        cityToAddTo = c;
                        bestPriority = prio;
                    }
                }
            }
            if (cityToAddTo == nullptr) return {};

            return [civPtr, tilePtr, tilesToTakeOver, cityToAddTo, hooks]() -> bool {
                gdx::OrderedSet<logic::civilization::Civilization*> civsToNotify;
                for (auto* tileToTakeOver : tilesToTakeOver) {
                    logic::civilization::Civilization* otherCiv = hooks.getTileOwner
                        ? hooks.getTileOwner(tileToTakeOver)
                        : nullptr;
                    if (otherCiv != nullptr) {
                        // Decrease relations by -10 points per tile.
                        if (hooks.addDiplomaticModifierOrMeet) {
                            hooks.addDiplomaticModifierOrMeet(
                                otherCiv,
                                civPtr,
                                std::string(kDiplomaticModifierStealingTerritory),
                                -10.0f);
                        }
                        civsToNotify.insert(otherCiv);
                    }
                    // Check if civ has stolen a tile from a city-state.
                    if (otherCiv != nullptr && hooks.isCivCityState &&
                        hooks.isCivCityState(otherCiv)) {
                        if (hooks.addCityStateInfluenceOrMeet) {
                            hooks.addCityStateInfluenceOrMeet(otherCiv, civPtr, -15.0f);
                        }
                        const bool alreadyFlagged = hooks.diplomacyHasFlagOrMeet &&
                            hooks.diplomacyHasFlagOrMeet(
                                otherCiv, civPtr, std::string(kDiplomacyFlagTilesStolen));
                        if (!alreadyFlagged) {
                            if (hooks.addCivPopupAlert) {
                                hooks.addCivPopupAlert(
                                    civPtr,
                                    TriggerAlertType::TilesStolen,
                                    resolveCivId(otherCiv, hooks));
                            }
                            if (hooks.diplomacySetFlagOrMeet) {
                                hooks.diplomacySetFlagOrMeet(
                                    otherCiv, civPtr, std::string(kDiplomacyFlagTilesStolen), 1);
                            }
                        }
                    }
                    if (hooks.cityTakeOwnership) {
                        hooks.cityTakeOwnership(cityToAddTo, tileToTakeOver);
                    }
                }

                // `[$civInfo]` mirrors Kotlin `Civilization.toString() = civID`.
                const std::string civIdText = resolveCivId(civPtr, hooks);
                const std::string civIconName = hooks.getCivName
                    ? hooks.getCivName(civPtr)
                    : civIdText;
                const TriggerHexCoord tilePos = resolveTilePosition(tilePtr, hooks);
                for (auto* otherCiv : civsToNotify) {
                    sendNotification(
                        otherCiv,
                        "Your territory has been stolen by [" + civIdText + "]!",
                        {TriggerNotificationAction::makeLocation(tilePos)},
                        TriggerNotificationCategory::Cities,
                        {civIconName, std::string(TriggerNotificationIcon::War)},
                        hooks);
                }
                return true;
            };
        }

        case UniqueType::OneTimeUnitTakeOverCityState: {
            if (unit == nullptr) return {};
            logic::map::tile::Tile* unitTile = resolveUnitCurrentTile(unit, hooks);
            logic::city::City* owningCity = resolveTileOwningCity(unitTile, hooks);
            logic::civilization::Civilization* ownerCiv = resolveCityCiv(owningCity, hooks);
            logic::civilization::Civilization* unitCiv = resolveUnitCiv(unit, hooks);

            const bool canHostileTakeover =
                ownerCiv != nullptr &&
                hooks.isCivCityState && hooks.isCivCityState(ownerCiv) &&
                ownerCiv != unitCiv &&
                !(hooks.isCivAtWarWith && hooks.isCivAtWarWith(ownerCiv, unitCiv));
            if (!canHostileTakeover) return {};

            return [unit, hooks]() -> bool {
                logic::map::tile::Tile* currentTile = resolveUnitCurrentTile(unit, hooks);
                logic::city::City* currentOwningCity = resolveTileOwningCity(currentTile, hooks);
                logic::civilization::Civilization* takeOverVictim =
                    resolveCityCiv(currentOwningCity, hooks);
                logic::civilization::Civilization* takingCiv = resolveUnitCiv(unit, hooks);
                if (takeOverVictim != nullptr && hooks.hostileTakeoverCityState) {
                    hooks.hostileTakeoverCityState(takeOverVictim, takingCiv);
                }
                return true;
            };
        }

        case UniqueType::OneTimeUnitGetsName: {
            if (unit == nullptr || unique.params.size() < 2 || !hooks.getRulesetUnitNameGroups) {
                return {};
            }
            const std::string& unitNameGroupParam = unique.params[1];
            const GameContext unitState = resolveUnitState(unit, hooks);

            std::vector<std::pair<std::string, const unit::UnitNameGroup*>> candidatePairs;
            for (const auto* group : hooks.getRulesetUnitNameGroups(ruleset)) {
                if (group == nullptr) continue;
                const bool nameMatches =
                    hooks.getUnitNameGroupName &&
                    hooks.getUnitNameGroupName(group) == unitNameGroupParam;
                const bool tagMatches =
                    hooks.unitNameGroupHasTagUnique &&
                    hooks.unitNameGroupHasTagUnique(group, unitNameGroupParam, unitState);
                if (!nameMatches && !tagMatches) continue;

                // Validate availability against OnlyAvailable and Unavailable uniques.
                bool isAvailable = true;
                if (hooks.getUnitNameGroupMatchingUniques) {
                    const auto onlyAvailableUniques = hooks.getUnitNameGroupMatchingUniques(
                        group, UniqueType::OnlyAvailable, GameContext::ignoreConditionalsContext());
                    for (const auto& u : onlyAvailableUniques) {
                        if (!u.conditionalsApply(unitState)) {
                            isAvailable = false;
                            break;
                        }
                    }
                    if (isAvailable) {
                        const auto unavailableUniques = hooks.getUnitNameGroupMatchingUniques(
                            group,
                            UniqueType::Unavailable,
                            GameContext::ignoreConditionalsContext());
                        for (const auto& u : unavailableUniques) {
                            if (u.conditionalsApply(unitState)) {
                                isAvailable = false;
                                break;
                            }
                        }
                    }
                }
                if (!isAvailable) continue;

                if (hooks.getUnitNameGroupNames) {
                    for (const std::string& candidateName : hooks.getUnitNameGroupNames(group)) {
                        const bool taken =
                            hooks.isUnitNameTaken && hooks.isUnitNameTaken(gameInfo, candidateName);
                        if (!taken) {
                            candidatePairs.emplace_back(candidateName, group);
                        }
                    }
                }
            }

            if (candidatePairs.empty()) return {};
            rng.shuffle(candidatePairs);
            const std::string chosenName = candidatePairs.front().first;
            const unit::UnitNameGroup* chosenGroup = candidatePairs.front().second;

            return [unit, gameInfo, chosenName, chosenGroup, hooks]() -> bool {
                if (hooks.setUnitInstanceName) {
                    hooks.setUnitInstanceName(unit, chosenName);
                }
                if (hooks.addUnitNameTaken) {
                    hooks.addUnitNameTaken(gameInfo, chosenName);
                }
                if (hooks.addUnitPromotion) {
                    hooks.addUnitPromotion(unit, chosenName, /*isFree=*/true);
                }
                if (hooks.getUnitNameGroupUniqueObjects) {
                    const GameContext latestState = resolveUnitState(unit, hooks);
                    for (const auto& groupUnique : hooks.getUnitNameGroupUniqueObjects(chosenGroup)) {
                        if (groupUnique.isTriggerable &&
                            !groupUnique.hasTriggerConditional() &&
                            groupUnique.conditionalsApply(latestState)) {
                            triggerUnique(groupUnique, *unit);
                        }
                    }
                }
                return true;
            };
        }

        case UniqueType::OneTimeGlobalAlert: {
            if (!triggerNotificationText.has_value() || unique.params.empty()) return {};
            const std::string alertText = unique.params[0];
            const std::string triggerText = *triggerNotificationText;
            const auto executorHooks = buildEffectiveExecutorHooks(hooks);
            return [civPtr, alertText, triggerText, executorHooks]() -> bool {
                return UniqueTriggerExecutors::triggerGlobalAlerts(
                    *civPtr, alertText, triggerText, executorHooks);
            };
        }

        default:
            return {};
    }
}

// ============================================================================
// Radius-form unit trigger helpers
// ============================================================================

bool UniqueTriggerActivation::isUnitTriggerTargetRadiusForm(
    const std::optional<std::string>& param) {
    return param.has_value() && isUnitTriggerTargetRadiusForm(std::string_view(*param));
}

bool UniqueTriggerActivation::isUnitTriggerTargetRadiusForm(std::string_view param) {
    return translations::equalsPlaceholderText(param, kRadiusTargetPlaceholder);
}

std::vector<logic::map::mapunit::MapUnit*> UniqueTriggerActivation::getUnitsInRadiusForTrigger(
    logic::map::mapunit::MapUnit& unit,
    const std::string& targetParam) {
    const RuntimeHooks hooks = currentActivationHooks();
    const std::vector<std::string> subParams =
        translations::getPlaceholderParameters(targetParam);
    if (subParams.size() < 2) {
        return {};
    }

    const std::string& filter = subParams[0];
    const int radius = parseIntStrict(subParams[1]);

    logic::map::tile::Tile* currentTile = resolveUnitCurrentTile(&unit, hooks);
    if (currentTile == nullptr || !hooks.getTilesInDistance || !hooks.getTileUnits) {
        return {};
    }

    const GameContext unitState = resolveUnitState(&unit, hooks);
    std::vector<logic::map::mapunit::MapUnit*> result;
    for (auto* tileInRadius : hooks.getTilesInDistance(currentTile, radius)) {
        if (tileInRadius == nullptr) continue;
        for (auto* candidateUnit : hooks.getTileUnits(tileInRadius)) {
            if (candidateUnit == nullptr) continue;
            if (hooks.unitMatchesFilter &&
                hooks.unitMatchesFilter(candidateUnit, filter, unitState)) {
                result.push_back(candidateUnit);
            }
        }
    }
    return result;
}

std::vector<logic::map::mapunit::MapUnit*> UniqueTriggerActivation::getUnitsInRadiusForTrigger(
    logic::map::mapunit::MapUnit* unit,
    const std::string& targetParam) {
    if (unit == nullptr) {
        return {};
    }
    return getUnitsInRadiusForTrigger(*unit, targetParam);
}

// ============================================================================
// Notification text & river helper
// ============================================================================

std::optional<std::string> UniqueTriggerActivation::getNotificationText(
    const std::optional<std::string>& notification,
    const std::optional<std::string>& triggerNotificationText,
    const std::string& effectNotificationText) {
    if (notification.has_value() && !notification->empty()) {
        return notification;
    }
    if (triggerNotificationText.has_value()) {
        const RuntimeHooks hooks = currentActivationHooks();
        const bool effectBeforeCause = hooks.triggerNotificationEffectBeforeCause
            ? hooks.triggerNotificationEffectBeforeCause()
            : translations::Translations::current().triggerNotificationEffectBeforeCause(
                  translations::TranslationCache::language());
        if (effectBeforeCause) {
            return "{" + effectNotificationText + "}{ }{" + *triggerNotificationText + "}";
        }
        return "{" + *triggerNotificationText + "}{ }{" + effectNotificationText + "}";
    }
    return std::nullopt;
}

UniqueTriggerActivation::TriggerFunction
UniqueTriggerActivation::getOneTimeChangeRiverTriggerFunction(logic::map::tile::Tile* tile) {
    if (tile == nullptr) {
        return {};
    }
    const RuntimeHooks hooks = currentActivationHooks();
    if (!hooks.getTileNeighbors || !hooks.isTileLand || !hooks.isTileConnectedByRiver) {
        return {};
    }

    const auto neighbors = hooks.getTileNeighbors(tile);
    const bool hasAvailableEdge = gdx::any(neighbors, [&](logic::map::tile::Tile* neighbor) {
        return neighbor != nullptr &&
            hooks.isTileLand(neighbor) &&
            !hooks.isTileConnectedByRiver(tile, neighbor);
    });
    if (!hasAvailableEdge) {
        return {}; // No place for another river
    }

    return [tile, hooks]() -> bool {
        return hooks.continueRiverOnTile ? hooks.continueRiverOnTile(tile) : false;
    };
}

} // namespace unciv::models::ruleset::unique
