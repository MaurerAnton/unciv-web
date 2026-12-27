#include "unciv/models/ruleset/unique/GameContext.hpp"

#include "unciv/utils/Randomness.hpp"

#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <utility>

namespace unciv::models::ruleset::unique {

namespace {

std::mutex& hooksMutex() {
    static std::mutex mtx;
    return mtx;
}

GameContext::RuntimeHooks& hooksSlot() {
    static GameContext::RuntimeHooks hooks;
    return hooks;
}

GameContext::RuntimeHooks currentHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    return hooksSlot();
}

/** Exact Java/Kotlin Float.hashCode() (IEEE-754 floatToIntBits with canonical NaN). */
std::int32_t javaFloatHashCode(float value) noexcept {
    if (std::isnan(value)) {
        return 0x7fc00000;
    }
    return static_cast<std::int32_t>(std::bit_cast<std::uint32_t>(value));
}

/** Exact Java/Kotlin Long.hashCode() = (int)(value ^ (value >>> 32)). */
constexpr std::int32_t javaLongHashCode(std::int64_t value) noexcept {
    const auto u = static_cast<std::uint64_t>(value);
    return static_cast<std::int32_t>(u ^ (u >> 32U));
}

/** Exact Java/Kotlin Boolean.hashCode() = value ? 1231 : 1237. */
constexpr std::int32_t javaBoolHashCode(bool value) noexcept {
    return value ? 1231 : 1237;
}

/** Exact LibGDX Rectangle.hashCode() using floatToRawIntBits in height/width/x/y order. */
std::int32_t gdxRectangleHashCode(const gdx::Rectangle& rect) noexcept {
    constexpr std::uint32_t prime = 31U;
    std::uint32_t result = 1U;
    result = prime * result + std::bit_cast<std::uint32_t>(rect.height);
    result = prime * result + std::bit_cast<std::uint32_t>(rect.width);
    result = prime * result + std::bit_cast<std::uint32_t>(rect.x);
    result = prime * result + std::bit_cast<std::uint32_t>(rect.y);
    return static_cast<std::int32_t>(result);
}

/** Deterministic fallback hash for a non-null pointer when no hook is registered. */
std::int32_t pointerFallbackHash(const void* ptr) noexcept {
    const auto addr = reinterpret_cast<std::uintptr_t>(ptr);
    const auto u64 = static_cast<std::uint64_t>(addr);
    return static_cast<std::int32_t>(u64 ^ (u64 >> 32U));
}

/** Decodes next UTF-8 code point and updates Java UTF-16 rolling String.hashCode(). */
void feedUtf16Hash(std::uint32_t& hash, std::uint32_t codePoint) noexcept {
    if (codePoint <= 0xFFFFU) {
        hash = hash * 31U + codePoint;
    } else {
        const std::uint32_t adjusted = codePoint - 0x10000U;
        const std::uint32_t highSurrogate = 0xD800U + (adjusted >> 10U);
        const std::uint32_t lowSurrogate = 0xDC00U + (adjusted & 0x3FFU);
        hash = hash * 31U + highSurrogate;
        hash = hash * 31U + lowSurrogate;
    }
}

} // namespace

// Companion constants matching GameContext.kt
const GameContext GameContext::IgnoreConditionals = GameContext::makeIgnoreConditionals();
const GameContext GameContext::EmptyState = GameContext();
const GameContext GameContext::IgnoreMultiplicationForCaching =
    GameContext::makeIgnoreConditionals();

GameContext GameContext::makeIgnoreConditionals() noexcept {
    GameContext ctx;
    ctx.ignoreConditionals = true;
    return ctx;
}

const GameContext& GameContext::ignoreConditionalsContext() {
    static const GameContext kInstance = makeIgnoreConditionals();
    return kInstance;
}

const GameContext& GameContext::emptyState() {
    static const GameContext kInstance;
    return kInstance;
}

const GameContext& GameContext::ignoreMultiplicationForCaching() {
    static const GameContext kInstance = makeIgnoreConditionals();
    return kInstance;
}

void GameContext::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = std::move(hooks);
}

GameContext::RuntimeHooks GameContext::getRuntimeHooks() {
    return currentHooks();
}

void GameContext::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = RuntimeHooks{};
}

std::int32_t GameContext::javaStringHashCode(std::string_view text) noexcept {
    std::uint32_t hash = 0U;
    std::size_t i = 0;
    const std::size_t len = text.size();
    while (i < len) {
        const auto c0 = static_cast<std::uint8_t>(text[i]);
        if (c0 < 0x80U) {
            hash = hash * 31U + c0;
            ++i;
        } else if ((c0 & 0xE0U) == 0xC0U && i + 1 < len) {
            const auto c1 = static_cast<std::uint8_t>(text[i + 1]);
            if ((c1 & 0xC0U) == 0x80U) {
                const std::uint32_t cp =
                    ((static_cast<std::uint32_t>(c0 & 0x1FU)) << 6U) |
                    static_cast<std::uint32_t>(c1 & 0x3FU);
                feedUtf16Hash(hash, cp);
                i += 2;
            } else {
                hash = hash * 31U + c0;
                ++i;
            }
        } else if ((c0 & 0xF0U) == 0xE0U && i + 2 < len) {
            const auto c1 = static_cast<std::uint8_t>(text[i + 1]);
            const auto c2 = static_cast<std::uint8_t>(text[i + 2]);
            if ((c1 & 0xC0U) == 0x80U && (c2 & 0xC0U) == 0x80U) {
                const std::uint32_t cp =
                    ((static_cast<std::uint32_t>(c0 & 0x0FU)) << 12U) |
                    ((static_cast<std::uint32_t>(c1 & 0x3FU)) << 6U) |
                    static_cast<std::uint32_t>(c2 & 0x3FU);
                feedUtf16Hash(hash, cp);
                i += 3;
            } else {
                hash = hash * 31U + c0;
                ++i;
            }
        } else if ((c0 & 0xF8U) == 0xF0U && i + 3 < len) {
            const auto c1 = static_cast<std::uint8_t>(text[i + 1]);
            const auto c2 = static_cast<std::uint8_t>(text[i + 2]);
            const auto c3 = static_cast<std::uint8_t>(text[i + 3]);
            if ((c1 & 0xC0U) == 0x80U && (c2 & 0xC0U) == 0x80U && (c3 & 0xC0U) == 0x80U) {
                const std::uint32_t cp =
                    ((static_cast<std::uint32_t>(c0 & 0x07U)) << 18U) |
                    ((static_cast<std::uint32_t>(c1 & 0x3FU)) << 12U) |
                    ((static_cast<std::uint32_t>(c2 & 0x3FU)) << 6U) |
                    static_cast<std::uint32_t>(c3 & 0x3FU);
                feedUtf16Hash(hash, cp);
                i += 4;
            } else {
                hash = hash * 31U + c0;
                ++i;
            }
        } else {
            hash = hash * 31U + c0;
            ++i;
        }
    }
    return static_cast<std::int32_t>(hash);
}

GameContext::GameContext(const Params& params)
    : civInfo(params.civInfo),
      city(params.city),
      unit(params.unit),
      tile(params.tile),
      ourCombatant(params.ourCombatant),
      theirCombatant(params.theirCombatant),
      attackedTile(params.attackedTile),
      combatAction(params.combatAction),
      otherCiv(params.otherCiv),
      region(params.region),
      gameInfo(params.gameInfo),
      ignoreConditionals(params.ignoreConditionals) {
    if (params.deduceGameInfo) {
        deduceGameInfoIfNull();
    }
}

GameContext::GameContext(logic::civilization::Civilization* civInfoVal,
                         logic::city::City* cityVal,
                         logic::map::mapunit::MapUnit* unitVal,
                         logic::map::tile::Tile* tileVal,
                         logic::battle::ICombatant* ourCombatantVal,
                         logic::battle::ICombatant* theirCombatantVal,
                         logic::map::tile::Tile* attackedTileVal,
                         std::optional<logic::battle::CombatAction> combatActionVal,
                         logic::civilization::Civilization* otherCivVal,
                         logic::map::mapgenerator::mapregions::Region* regionVal,
                         logic::GameInfo* gameInfoVal,
                         bool ignoreConditionalsVal,
                         bool deduceGameInfo)
    : civInfo(civInfoVal),
      city(cityVal),
      unit(unitVal),
      tile(tileVal),
      ourCombatant(ourCombatantVal),
      theirCombatant(theirCombatantVal),
      attackedTile(attackedTileVal),
      combatAction(combatActionVal),
      otherCiv(otherCivVal),
      region(regionVal),
      gameInfo(gameInfoVal),
      ignoreConditionals(ignoreConditionalsVal) {
    if (deduceGameInfo) {
        deduceGameInfoIfNull();
    }
}

GameContext::GameContext(logic::city::City* cityPtr) {
    initFromCity(cityPtr);
}

GameContext::GameContext(logic::city::City& cityRef) {
    initFromCity(&cityRef);
}

GameContext::GameContext(logic::map::mapunit::MapUnit* unitPtr) {
    initFromUnit(unitPtr);
}

GameContext::GameContext(logic::map::mapunit::MapUnit& unitRef) {
    initFromUnit(&unitRef);
}

GameContext::GameContext(logic::civilization::Civilization* civPtr,
                         logic::civilization::Civilization* civ2Ptr) {
    initFromCiv(civPtr, civ2Ptr);
}

GameContext::GameContext(logic::civilization::Civilization& civRef,
                         logic::civilization::Civilization* civ2Ptr) {
    initFromCiv(&civRef, civ2Ptr);
}

GameContext::GameContext(logic::battle::ICombatant* ourCombatantPtr,
                         logic::battle::ICombatant* theirCombatantPtr,
                         logic::map::tile::Tile* attackedTilePtr,
                         std::optional<logic::battle::CombatAction> combatActionVal) {
    initFromCombatant(ourCombatantPtr, theirCombatantPtr, attackedTilePtr, combatActionVal);
}

GameContext::GameContext(logic::battle::ICombatant& ourCombatantRef,
                         logic::battle::ICombatant* theirCombatantPtr,
                         logic::map::tile::Tile* attackedTilePtr,
                         std::optional<logic::battle::CombatAction> combatActionVal) {
    initFromCombatant(&ourCombatantRef, theirCombatantPtr, attackedTilePtr, combatActionVal);
}

void GameContext::initFromCity(logic::city::City* cityPtr) {
    city = cityPtr;
    if (cityPtr == nullptr) {
        return;
    }
    const auto hooks = currentHooks();
    if (hooks.getCityCiv) {
        civInfo = hooks.getCityCiv(cityPtr);
    }
    if (hooks.getCityCenterTileOrNull) {
        tile = hooks.getCityCenterTileOrNull(cityPtr);
    }
    if (civInfo != nullptr && hooks.getCivGameInfo) {
        gameInfo = hooks.getCivGameInfo(civInfo);
    }
}

void GameContext::initFromUnit(logic::map::mapunit::MapUnit* unitPtr) {
    unit = unitPtr;
    if (unitPtr == nullptr) {
        return;
    }
    const auto hooks = currentHooks();
    if (hooks.getUnitCiv) {
        civInfo = hooks.getUnitCiv(unitPtr);
    }
    if (hooks.unitHasTile && hooks.getUnitTile && hooks.unitHasTile(unitPtr)) {
        tile = hooks.getUnitTile(unitPtr);
    }
    if (civInfo != nullptr && hooks.getCivGameInfo) {
        gameInfo = hooks.getCivGameInfo(civInfo);
    }
}

void GameContext::initFromCiv(logic::civilization::Civilization* civPtr,
                              logic::civilization::Civilization* civ2Ptr) {
    civInfo = civPtr;
    otherCiv = civ2Ptr;
    if (civPtr == nullptr) {
        return;
    }
    const auto hooks = currentHooks();
    if (hooks.getCivGameInfo) {
        gameInfo = hooks.getCivGameInfo(civPtr);
    }
}

void GameContext::initFromCombatant(logic::battle::ICombatant* ourCombatantPtr,
                                    logic::battle::ICombatant* theirCombatantPtr,
                                    logic::map::tile::Tile* attackedTilePtr,
                                    std::optional<logic::battle::CombatAction> combatActionVal) {
    ourCombatant = ourCombatantPtr;
    theirCombatant = theirCombatantPtr;
    attackedTile = attackedTilePtr;
    combatAction = combatActionVal;
    if (ourCombatantPtr == nullptr) {
        deduceGameInfoIfNull();
        return;
    }
    const auto hooks = currentHooks();
    if (hooks.getCombatantCivInfo) {
        civInfo = hooks.getCombatantCivInfo(ourCombatantPtr);
    }
    if (hooks.asCityCombatantCity) {
        city = hooks.asCityCombatantCity(ourCombatantPtr);
    }
    if (hooks.asMapUnitCombatantUnit) {
        unit = hooks.asMapUnitCombatantUnit(ourCombatantPtr);
    }
    if (hooks.getCombatantTile) {
        tile = hooks.getCombatantTile(ourCombatantPtr);
    }
    if (theirCombatantPtr != nullptr && hooks.getCombatantCivInfo) {
        otherCiv = hooks.getCombatantCivInfo(theirCombatantPtr);
    }
    if (civInfo != nullptr && hooks.getCivGameInfo) {
        gameInfo = hooks.getCivGameInfo(civInfo);
    }
}

void GameContext::deduceGameInfoIfNull() {
    if (gameInfo != nullptr) {
        return;
    }
    // Fast path: avoid locking hooks mutex when no candidate source is set.
    if (civInfo == nullptr && city == nullptr && unit == nullptr &&
        ourCombatant == nullptr && theirCombatant == nullptr &&
        attackedTile == nullptr && otherCiv == nullptr) {
        return;
    }

    // Exact deduction priority mirroring GameContext.kt:
    // (civInfo?.gameInfo) ?: (city?.civ?.gameInfo) ?: (unit?.civ?.gameInfo) ?:
    // (ourCombatant?.getCivInfo()?.gameInfo) ?: (theirCombatant?.getCivInfo()?.gameInfo) ?:
    // (attackedTile?.tileMap?.gameInfo) ?: (otherCiv?.gameInfo)
    // Note: tile and region intentionally do not deduce gameInfo because that field is not
    // initialized during MapGeneration.
    const auto hooks = currentHooks();
    auto civGameInfo = [&hooks](const logic::civilization::Civilization* c) -> logic::GameInfo* {
        return (c != nullptr && hooks.getCivGameInfo) ? hooks.getCivGameInfo(c) : nullptr;
    };

    if (auto* gi = civGameInfo(civInfo)) {
        gameInfo = gi;
        return;
    }
    if (city != nullptr && hooks.getCityCiv) {
        if (auto* gi = civGameInfo(hooks.getCityCiv(city))) {
            gameInfo = gi;
            return;
        }
    }
    if (unit != nullptr && hooks.getUnitCiv) {
        if (auto* gi = civGameInfo(hooks.getUnitCiv(unit))) {
            gameInfo = gi;
            return;
        }
    }
    if (ourCombatant != nullptr && hooks.getCombatantCivInfo) {
        if (auto* gi = civGameInfo(hooks.getCombatantCivInfo(ourCombatant))) {
            gameInfo = gi;
            return;
        }
    }
    if (theirCombatant != nullptr && hooks.getCombatantCivInfo) {
        if (auto* gi = civGameInfo(hooks.getCombatantCivInfo(theirCombatant))) {
            gameInfo = gi;
            return;
        }
    }
    if (attackedTile != nullptr && hooks.getTileMapGameInfo) {
        if (auto* gi = hooks.getTileMapGameInfo(attackedTile)) {
            gameInfo = gi;
            return;
        }
    }
    if (auto* gi = civGameInfo(otherCiv)) {
        gameInfo = gi;
    }
}

logic::map::mapunit::MapUnit* GameContext::relevantUnit() const {
    if (relevantUnitCache_.has_value()) {
        return *relevantUnitCache_;
    }
    logic::map::mapunit::MapUnit* result = unit;
    if (ourCombatant != nullptr) {
        const auto hooks = currentHooks();
        if (hooks.asMapUnitCombatantUnit) {
            if (auto* combatantUnit = hooks.asMapUnitCombatantUnit(ourCombatant)) {
                result = combatantUnit;
            }
        }
    }
    relevantUnitCache_ = result;
    return result;
}

logic::map::tile::Tile* GameContext::relevantTile() const {
    if (relevantTileCache_.has_value()) {
        return *relevantTileCache_;
    }
    logic::map::tile::Tile* result = attackedTile;
    if (result == nullptr) {
        result = tile;
    }
    if (result == nullptr) {
        if (auto* relUnit = relevantUnit()) {
            const auto hooks = currentHooks();
            // Protect against conditionals checking tiles for units pre-placement (#10425, #10512).
            if (hooks.unitHasTile && hooks.getUnitTile && hooks.unitHasTile(relUnit)) {
                result = hooks.getUnitTile(relUnit);
            }
        }
    }
    if (result == nullptr && city != nullptr) {
        const auto hooks = currentHooks();
        if (hooks.getCityCenterTileOrNull) {
            result = hooks.getCityCenterTileOrNull(city);
        }
    }
    relevantTileCache_ = result;
    return result;
}

logic::city::City* GameContext::relevantCity() const {
    if (relevantCityCache_.has_value()) {
        return *relevantCityCache_;
    }
    if (city != nullptr) {
        relevantCityCache_ = city;
        return city;
    }

    // Edge case: If we attack a city, the "relevant tile" becomes the attacked tile -
    // but we DO NOT want that city to become the relevant city because then *our* conditionals
    // get checked against the *other civ's* cities, leading to e.g. resource amounts being
    // defined as the *other civ's* resource amounts.
    const auto hooks = currentHooks();
    logic::map::tile::Tile* relevantTileForCity = tile;
    logic::map::mapunit::MapUnit* relUnit = relevantUnit();
    if (relevantTileForCity == nullptr && relUnit != nullptr) {
        if (hooks.unitHasTile && hooks.getUnitTile && hooks.unitHasTile(relUnit)) {
            relevantTileForCity = hooks.getUnitTile(relUnit);
        }
    }

    logic::city::City* cityForRelevantTile = nullptr;
    if (relevantTileForCity != nullptr && hooks.getTileCity) {
        cityForRelevantTile = hooks.getTileCity(relevantTileForCity);
    }

    logic::city::City* result = nullptr;
    if (cityForRelevantTile != nullptr) {
        // We cannot use relevantCiv() here because that would cause infinite recursion.
        logic::civilization::Civilization* cityCiv =
            hooks.getCityCiv ? hooks.getCityCiv(cityForRelevantTile) : nullptr;
        logic::civilization::Civilization* unitCiv =
            (relUnit != nullptr && hooks.getUnitCiv) ? hooks.getUnitCiv(relUnit) : nullptr;
        if (cityCiv != nullptr && (cityCiv == civInfo || cityCiv == unitCiv)) {
            result = cityForRelevantTile;
        }
    }

    relevantCityCache_ = result;
    return result;
}

logic::civilization::Civilization* GameContext::relevantCiv() const {
    if (relevantCivCache_.has_value()) {
        return *relevantCivCache_;
    }
    logic::civilization::Civilization* result = civInfo;
    if (result == nullptr) {
        if (auto* relCity = relevantCity()) {
            const auto hooks = currentHooks();
            if (hooks.getCityCiv) {
                result = hooks.getCityCiv(relCity);
            }
        }
    }
    if (result == nullptr) {
        if (auto* relUnit = relevantUnit()) {
            const auto hooks = currentHooks();
            if (hooks.getUnitCiv) {
                result = hooks.getUnitCiv(relUnit);
            }
        }
    }
    relevantCivCache_ = result;
    return result;
}

void GameContext::invalidateCache() const noexcept {
    relevantUnitCache_.reset();
    relevantTileCache_.reset();
    relevantCityCache_.reset();
    relevantCivCache_.reset();
}

GameContext GameContext::copy() const {
    GameContext result;
    result.civInfo = civInfo;
    result.city = city;
    result.unit = unit;
    result.tile = tile;
    result.ourCombatant = ourCombatant;
    result.theirCombatant = theirCombatant;
    result.attackedTile = attackedTile;
    result.combatAction = combatAction;
    result.otherCiv = otherCiv;
    result.region = region;
    result.gameInfo = gameInfo;
    result.ignoreConditionals = ignoreConditionals;
    return result;
}

gdx::Random GameContext::stateBasedRandom(std::string_view caller, std::int32_t seed) const {
    const std::int32_t combined =
        utils::hashOf(javaStringHashCode(caller), seed, hashCode());
    return gdx::Random(static_cast<std::int64_t>(combined));
}

int GameContext::getResourceAmount(const std::string& resourceName) const {
    const auto hooks = currentHooks();
    if (auto* relCity = relevantCity()) {
        return hooks.getCityAvailableResourceAmount
                   ? hooks.getCityAvailableResourceAmount(relCity, resourceName)
                   : 0;
    }
    if (auto* relCiv = relevantCiv()) {
        return hooks.getCivResourceAmount ? hooks.getCivResourceAmount(relCiv, resourceName) : 0;
    }
    return 0;
}

int GameContext::getStatAmount(stats::Stat stat) const {
    const auto hooks = currentHooks();
    if (auto* relCity = relevantCity()) {
        return hooks.getCityStatReserve ? hooks.getCityStatReserve(relCity, stat) : 0;
    }
    if (auto* relCiv = relevantCiv();
        relCiv != nullptr && stats::StatUtil::hasCivWideField(stat)) {
        return hooks.getCivStatReserve ? hooks.getCivStatReserve(relCiv, stat) : 0;
    }
    return 0;
}

std::int32_t GameContext::hashCode() const {
    const auto hooks = currentHooks();

    auto hashCiv = [&hooks](const logic::civilization::Civilization* c) -> std::int32_t {
        if (c == nullptr) return 0;
        if (hooks.getCivId) {
            if (auto id = hooks.getCivId(c)) {
                return javaStringHashCode(*id);
            }
            return 0;
        }
        return pointerFallbackHash(c);
    };

    auto hashCity = [&hooks](const logic::city::City* c) -> std::int32_t {
        if (c == nullptr) return 0;
        if (hooks.getCityId) {
            if (auto id = hooks.getCityId(c)) {
                return javaStringHashCode(*id);
            }
            return 0;
        }
        return pointerFallbackHash(c);
    };

    auto hashTile = [&hooks](const logic::map::tile::Tile* t) -> std::int32_t {
        if (t == nullptr) return 0;
        if (hooks.getTilePositionHash) {
            if (auto posHash = hooks.getTilePositionHash(t)) {
                return *posHash;
            }
            return 0;
        }
        return pointerFallbackHash(t);
    };

    auto hashUnit = [&hooks, &hashTile](const logic::map::mapunit::MapUnit* u) -> std::int32_t {
        if (u == nullptr) return 0;
        if (!hooks.getUnitName && !hooks.unitHasTile && !hooks.getUnitCurrentMovement) {
            return pointerFallbackHash(u);
        }
        std::uint32_t acc = 0U;
        if (hooks.getUnitName) {
            acc += static_cast<std::uint32_t>(javaStringHashCode(hooks.getUnitName(u)));
        }
        if (hooks.unitHasTile && hooks.getUnitTile && hooks.unitHasTile(u)) {
            acc += 17U * static_cast<std::uint32_t>(hashTile(hooks.getUnitTile(u)));
        }
        const float currentMovement =
            hooks.getUnitCurrentMovement ? hooks.getUnitCurrentMovement(u) : 0.0f;
        acc += static_cast<std::uint32_t>(javaFloatHashCode(17.0f * currentMovement));
        return static_cast<std::int32_t>(acc);
    };

    auto hashCombatant =
        [&hooks, &hashTile, &hashUnit](const logic::battle::ICombatant* c) -> std::int32_t {
        if (c == nullptr) return 0;
        if (hooks.asMapUnitCombatantUnit) {
            // Guards against lateinit currentTile not initialized on MapUnitCombatant.
            if (auto* combatantUnit = hooks.asMapUnitCombatantUnit(c)) {
                return hashUnit(combatantUnit);
            }
        }
        if (!hooks.getCombatantName && !hooks.getCombatantTile) {
            return pointerFallbackHash(c);
        }
        std::uint32_t acc = 0U;
        if (hooks.getCombatantName) {
            acc += static_cast<std::uint32_t>(javaStringHashCode(hooks.getCombatantName(c)));
        }
        if (hooks.getCombatantTile) {
            acc += 17U * static_cast<std::uint32_t>(hashTile(hooks.getCombatantTile(c)));
        }
        return static_cast<std::int32_t>(acc);
    };

    auto hashCombatAction =
        [&hooks](const std::optional<logic::battle::CombatAction>& action) -> std::int32_t {
        if (!action.has_value()) return 0;
        if (hooks.getCombatActionName) {
            return javaStringHashCode(hooks.getCombatActionName(*action));
        }
        return static_cast<std::int32_t>(*action);
    };

    auto hashRegion =
        [&hooks](const logic::map::mapgenerator::mapregions::Region* reg) -> std::int32_t {
        if (reg == nullptr) return 0;
        if (hooks.getRegionRect) {
            if (auto rect = hooks.getRegionRect(reg)) {
                return gdxRectangleHashCode(*rect);
            }
            return 0;
        }
        return pointerFallbackHash(reg);
    };

    std::int32_t turnsHash = 0;
    std::int32_t gameIdOrSeedHash = 0;
    if (gameInfo != nullptr) {
        if (hooks.getGameInfoTurns) {
            turnsHash = hooks.getGameInfoTurns(gameInfo).value_or(0);
        }
        if (hooks.getGameInfoGameId) {
            if (auto gameId = hooks.getGameInfoGameId(gameInfo)) {
                gameIdOrSeedHash = javaStringHashCode(*gameId);
            } else if (hooks.getGameInfoMapSeed) {
                if (auto seed = hooks.getGameInfoMapSeed(gameInfo)) {
                    gameIdOrSeedHash = javaLongHashCode(*seed);
                }
            }
        } else if (hooks.getGameInfoMapSeed) {
            if (auto seed = hooks.getGameInfoMapSeed(gameInfo)) {
                gameIdOrSeedHash = javaLongHashCode(*seed);
            }
        } else if (!hooks.getGameInfoTurns) {
            gameIdOrSeedHash = pointerFallbackHash(gameInfo);
        }
    }

    return utils::hashOf(turnsHash,
                         gameIdOrSeedHash,
                         hashCiv(relevantCiv()),
                         hashCity(relevantCity()),
                         hashUnit(relevantUnit()),
                         hashTile(relevantTile()),
                         hashCombatant(ourCombatant),
                         hashCombatant(theirCombatant),
                         hashTile(attackedTile),
                         hashCombatAction(combatAction),
                         hashCiv(otherCiv),
                         hashRegion(region),
                         javaBoolHashCode(ignoreConditionals));
}

bool GameContext::operator==(const GameContext& other) const noexcept {
    return civInfo == other.civInfo &&
           city == other.city &&
           unit == other.unit &&
           tile == other.tile &&
           ourCombatant == other.ourCombatant &&
           theirCombatant == other.theirCombatant &&
           attackedTile == other.attackedTile &&
           combatAction == other.combatAction &&
           otherCiv == other.otherCiv &&
           region == other.region &&
           gameInfo == other.gameInfo &&
           ignoreConditionals == other.ignoreConditionals;
}

} // namespace unciv::models::ruleset::unique
