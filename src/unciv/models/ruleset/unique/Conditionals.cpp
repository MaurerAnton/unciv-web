#include "unciv/models/ruleset/unique/Conditionals.hpp"

#include "unciv/models/ruleset/unique/Countables.hpp"
#include "unciv/models/ruleset/unique/UniqueParameterType.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/utils/Randomness.hpp"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <locale>
#include <mutex>
#include <sstream>
#include <utility>

namespace unciv::models::ruleset::unique {

namespace {

// ============================================================================
// Thread-safe runtime hook storage
// ============================================================================

std::mutex& conditionalsHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

Conditionals::RuntimeHooks& conditionalsHooksSlot() {
    static Conditionals::RuntimeHooks hooks;
    return hooks;
}

Conditionals::RuntimeHooks currentConditionalsHooks() {
    std::lock_guard<std::mutex> lock(conditionalsHooksMutex());
    return conditionalsHooksSlot();
}

// ============================================================================
// Locale-independent Kotlin-exact numeric parsing helpers
// ============================================================================

bool isAsciiDigit(char ch) noexcept {
    return ch >= '0' && ch <= '9';
}

std::optional<int> parseKotlinIntOrNull(std::string_view text) noexcept {
    if (text.empty()) {
        return std::nullopt;
    }
    std::size_t digitStart = 0;
    bool hasPlus = false;
    if (text[0] == '+') {
        hasPlus = true;
        digitStart = 1;
    } else if (text[0] == '-') {
        digitStart = 1;
    }
    if (digitStart >= text.size()) {
        return std::nullopt;
    }
    for (std::size_t i = digitStart; i < text.size(); ++i) {
        if (!isAsciiDigit(text[i])) {
            return std::nullopt;
        }
    }
    const char* parseBegin = hasPlus ? (text.data() + 1) : text.data();
    const char* parseEnd = text.data() + text.size();
    std::int32_t value = 0;
    const auto [ptr, ec] = std::from_chars(parseBegin, parseEnd, value);
    if (ec != std::errc{} || ptr != parseEnd) {
        return std::nullopt;
    }
    return static_cast<int>(value);
}

std::optional<float> parseKotlinFloatOrNull(std::string_view text) {
    std::size_t start = 0;
    std::size_t end = text.size();
    while (start < end && static_cast<unsigned char>(text[start]) <= 0x20u) {
        ++start;
    }
    while (end > start && static_cast<unsigned char>(text[end - 1]) <= 0x20u) {
        --end;
    }
    if (start >= end) {
        return std::nullopt;
    }

    std::string_view s = text.substr(start, end - start);
    bool negative = false;
    if (s[0] == '+') {
        s.remove_prefix(1);
    } else if (s[0] == '-') {
        negative = true;
        s.remove_prefix(1);
    }
    if (s.empty()) {
        return std::nullopt;
    }

    if (s == "NaN") {
        return std::numeric_limits<float>::quiet_NaN();
    }
    if (s == "Infinity") {
        const float inf = std::numeric_limits<float>::infinity();
        return negative ? -inf : inf;
    }

    // Strip optional Java/Kotlin float/double type suffix `[fFdD]`.
    if (const char last = s.back();
        last == 'f' || last == 'F' || last == 'd' || last == 'D') {
        s.remove_suffix(1);
        if (s.empty()) {
            return std::nullopt;
        }
    }

    std::string normalized;
    normalized.reserve(s.size() + (negative ? 1u : 0u));
    if (negative) {
        normalized.push_back('-');
    }
    normalized.append(s);

    std::istringstream iss(normalized);
    iss.imbue(std::locale::classic());
    double value = 0.0;
    iss >> value;
    if (iss.fail() || !iss.eof()) {
        return std::nullopt;
    }
    return static_cast<float>(value);
}

std::optional<int> parseIntParam(const Unique& conditional, std::size_t index) noexcept {
    if (index >= conditional.params.size()) {
        return std::nullopt;
    }
    return parseKotlinIntOrNull(conditional.params[index]);
}

std::optional<float> parseFloatParam(const Unique& conditional, std::size_t index) {
    if (index >= conditional.params.size()) {
        return std::nullopt;
    }
    return parseKotlinFloatOrNull(conditional.params[index]);
}

// ============================================================================
// Cross-layer fallback query helpers
// ============================================================================

std::optional<int> queryGameInfoTurns(const Conditionals::RuntimeHooks& hooks,
                                      const logic::GameInfo* gameInfo) {
    if (gameInfo == nullptr) {
        return std::nullopt;
    }
    if (hooks.getGameInfoTurns) {
        return hooks.getGameInfoTurns(*gameInfo);
    }
    const auto countableHooks = CountablesUtil::getRuntimeHooks();
    if (countableHooks.getGameInfoTurns) {
        return countableHooks.getGameInfoTurns(*gameInfo);
    }
    const auto ctxHooks = GameContext::getRuntimeHooks();
    if (ctxHooks.getGameInfoTurns) {
        if (const auto turns = ctxHooks.getGameInfoTurns(gameInfo); turns.has_value()) {
            return static_cast<int>(*turns);
        }
    }
    return std::nullopt;
}

const Ruleset* queryGameInfoRuleset(const Conditionals::RuntimeHooks& hooks,
                                    const logic::GameInfo* gameInfo) {
    if (gameInfo == nullptr) {
        return nullptr;
    }
    if (hooks.getGameInfoRuleset) {
        return hooks.getGameInfoRuleset(*gameInfo);
    }
    const auto countableHooks = CountablesUtil::getRuntimeHooks();
    if (countableHooks.getGameInfoRuleset) {
        return countableHooks.getGameInfoRuleset(*gameInfo);
    }
    return nullptr;
}

std::optional<Conditionals::SpeedModifiers> queryGameInfoSpeedModifiers(
    const Conditionals::RuntimeHooks& hooks,
    const logic::GameInfo& gameInfo) {
    if (hooks.getGameInfoSpeedModifiers) {
        return hooks.getGameInfoSpeedModifiers(gameInfo);
    }
    const auto countableHooks = CountablesUtil::getRuntimeHooks();
    if (countableHooks.getGameInfoSpeedModifiers) {
        if (const auto sp = countableHooks.getGameInfoSpeedModifiers(gameInfo); sp.has_value()) {
            Conditionals::SpeedModifiers converted;
            converted.modifier = sp->modifier;
            converted.goldCostModifier = sp->goldCostModifier;
            converted.productionCostModifier = sp->productionCostModifier;
            converted.scienceCostModifier = sp->scienceCostModifier;
            converted.cultureCostModifier = sp->cultureCostModifier;
            converted.faithCostModifier = sp->faithCostModifier;
            return converted;
        }
    }
    return std::nullopt;
}

bool queryRulesetHasTileResource(const Conditionals::RuntimeHooks& hooks,
                                 const Ruleset* ruleset,
                                 std::string_view resourceName) {
    if (ruleset == nullptr) {
        return false;
    }
    if (hooks.hasRulesetTileResource) {
        return hooks.hasRulesetTileResource(*ruleset, resourceName);
    }
    const auto countableHooks = CountablesUtil::getRuntimeHooks();
    if (countableHooks.hasTileResource) {
        return countableHooks.hasTileResource(*ruleset, resourceName);
    }
    if (countableHooks.getTileResourceKeys) {
        return countableHooks.getTileResourceKeys(*ruleset).contains(std::string(resourceName));
    }
    const auto paramHooks = UniqueParameterTypeUtil::getRuntimeHooks();
    if (paramHooks.hasTileResource) {
        return paramHooks.hasTileResource(*ruleset, resourceName);
    }
    if (paramHooks.getTileResourceKeys) {
        return paramHooks.getTileResourceKeys(*ruleset).contains(std::string(resourceName));
    }
    return false;
}

std::optional<gdx::OrderedSet<std::string>> queryRulesetDifficultyKeys(
    const Conditionals::RuntimeHooks& hooks,
    const Ruleset* ruleset) {
    if (ruleset == nullptr) {
        return std::nullopt;
    }
    if (hooks.getRulesetDifficultyKeys) {
        return hooks.getRulesetDifficultyKeys(*ruleset);
    }
    const auto paramHooks = UniqueParameterTypeUtil::getRuntimeHooks();
    if (paramHooks.getDifficultyKeys) {
        return paramHooks.getDifficultyKeys(*ruleset);
    }
    return std::nullopt;
}

bool queryRulesetHasTechnology(const Conditionals::RuntimeHooks& hooks,
                               const Ruleset* ruleset,
                               std::string_view techName) {
    if (ruleset == nullptr) {
        return false;
    }
    if (hooks.hasRulesetTechnology) {
        return hooks.hasRulesetTechnology(*ruleset, techName);
    }
    const auto paramHooks = UniqueParameterTypeUtil::getRuntimeHooks();
    if (paramHooks.hasTechnology) {
        return paramHooks.hasTechnology(*ruleset, techName);
    }
    if (paramHooks.getTechnologyKeys) {
        return paramHooks.getTechnologyKeys(*ruleset).contains(std::string(techName));
    }
    return false;
}

std::optional<std::vector<const logic::civilization::Civilization*>> queryGameInfoCivilizations(
    const Conditionals::RuntimeHooks& hooks,
    const logic::GameInfo& gameInfo) {
    if (hooks.getGameInfoCivilizations) {
        return hooks.getGameInfoCivilizations(gameInfo);
    }
    const auto countableHooks = CountablesUtil::getRuntimeHooks();
    if (countableHooks.getGameInfoCivilizations) {
        return countableHooks.getGameInfoCivilizations(gameInfo);
    }
    return std::nullopt;
}

std::optional<std::vector<const logic::city::City*>> queryCivCities(
    const Conditionals::RuntimeHooks& hooks,
    const logic::civilization::Civilization& civ) {
    if (hooks.getCivCities) {
        return hooks.getCivCities(civ);
    }
    const auto countableHooks = CountablesUtil::getRuntimeHooks();
    if (countableHooks.getCivCities) {
        return countableHooks.getCivCities(civ);
    }
    return std::nullopt;
}

std::optional<int> queryCivCityCount(const Conditionals::RuntimeHooks& hooks,
                                     const logic::civilization::Civilization& civ) {
    if (hooks.getCivCityCount) {
        return hooks.getCivCityCount(civ);
    }
    if (hooks.getCivCities) {
        return static_cast<int>(hooks.getCivCities(civ).size());
    }
    const auto countableHooks = CountablesUtil::getRuntimeHooks();
    if (countableHooks.getCivCityCount) {
        return countableHooks.getCivCityCount(civ);
    }
    if (countableHooks.getCivCities) {
        return static_cast<int>(countableHooks.getCivCities(civ).size());
    }
    return std::nullopt;
}

std::optional<std::vector<const logic::city::City*>> queryGameInfoCities(
    const Conditionals::RuntimeHooks& hooks,
    const logic::GameInfo& gameInfo) {
    if (hooks.getGameInfoCities) {
        return hooks.getGameInfoCities(gameInfo);
    }
    const auto civs = queryGameInfoCivilizations(hooks, gameInfo);
    if (!civs.has_value()) {
        return std::nullopt;
    }
    std::vector<const logic::city::City*> allCities;
    for (const logic::civilization::Civilization* civ : *civs) {
        if (civ == nullptr) {
            continue;
        }
        const auto cities = queryCivCities(hooks, *civ);
        if (!cities.has_value()) {
            return std::nullopt;
        }
        allCities.insert(allCities.end(), cities->begin(), cities->end());
    }
    return allCities;
}

std::optional<bool> queryCivMatchesFilter(const Conditionals::RuntimeHooks& hooks,
                                          const logic::civilization::Civilization& civ,
                                          std::string_view filter,
                                          const GameContext& state) {
    if (hooks.civMatchesFilter) {
        return hooks.civMatchesFilter(civ, filter, state);
    }
    const auto countableHooks = CountablesUtil::getRuntimeHooks();
    if (countableHooks.civMatchesFilter) {
        return countableHooks.civMatchesFilter(civ, filter, state);
    }
    return std::nullopt;
}

std::optional<bool> queryCivIsAlive(const Conditionals::RuntimeHooks& hooks,
                                    const logic::civilization::Civilization& civ) {
    if (hooks.isCivAlive) {
        return hooks.isCivAlive(civ);
    }
    const auto countableHooks = CountablesUtil::getRuntimeHooks();
    if (countableHooks.isCivAlive) {
        return countableHooks.isCivAlive(civ);
    }
    return std::nullopt;
}

std::optional<int> queryCivEraNumber(const Conditionals::RuntimeHooks& hooks,
                                     const logic::civilization::Civilization& civ) {
    if (hooks.getCivEraNumber) {
        return hooks.getCivEraNumber(civ);
    }
    const auto countableHooks = CountablesUtil::getRuntimeHooks();
    if (countableHooks.getCivEraNumber) {
        return countableHooks.getCivEraNumber(civ);
    }
    return std::nullopt;
}

std::optional<bool> queryTechnologyMatchesFilter(const Conditionals::RuntimeHooks& hooks,
                                                 const tech::Technology& tech,
                                                 std::string_view filter) {
    if (hooks.technologyMatchesFilter) {
        return hooks.technologyMatchesFilter(tech, filter);
    }
    const auto countableHooks = CountablesUtil::getRuntimeHooks();
    if (countableHooks.technologyMatchesFilter) {
        return countableHooks.technologyMatchesFilter(tech, filter, nullptr);
    }
    return std::nullopt;
}

std::optional<bool> queryCityMatchesFilter(const Conditionals::RuntimeHooks& hooks,
                                           const logic::city::City& city,
                                           std::string_view filter,
                                           const logic::civilization::Civilization* viewingCiv) {
    if (hooks.cityMatchesFilter) {
        return hooks.cityMatchesFilter(city, filter, viewingCiv);
    }
    const auto countableHooks = CountablesUtil::getRuntimeHooks();
    if (countableHooks.cityMatchesFilter) {
        return countableHooks.cityMatchesFilter(city, filter, viewingCiv);
    }
    return std::nullopt;
}

std::optional<int> queryCityPopulationFilterAmount(const Conditionals::RuntimeHooks& hooks,
                                                   const logic::city::City& city,
                                                   std::string_view populationFilter) {
    if (hooks.getCityPopulationFilterAmount) {
        return hooks.getCityPopulationFilterAmount(city, populationFilter);
    }
    const auto countableHooks = CountablesUtil::getRuntimeHooks();
    if (countableHooks.getCityPopulationFilterAmount) {
        return countableHooks.getCityPopulationFilterAmount(city, populationFilter);
    }
    return std::nullopt;
}

const logic::map::tile::Tile* queryCityCenterTile(const Conditionals::RuntimeHooks& hooks,
                                                  const logic::city::City& city) {
    if (hooks.getCityCenterTile) {
        return hooks.getCityCenterTile(city);
    }
    const auto ctxHooks = GameContext::getRuntimeHooks();
    if (ctxHooks.getCityCenterTileOrNull) {
        return ctxHooks.getCityCenterTileOrNull(&city);
    }
    return nullptr;
}

std::optional<bool> queryUnitMatchesFilter(const Conditionals::RuntimeHooks& hooks,
                                           const logic::map::mapunit::MapUnit& unit,
                                           std::string_view filter) {
    if (hooks.unitMatchesFilter) {
        return hooks.unitMatchesFilter(unit, filter);
    }
    const auto countableHooks = CountablesUtil::getRuntimeHooks();
    if (countableHooks.unitMatchesFilter) {
        return countableHooks.unitMatchesFilter(unit, filter);
    }
    return std::nullopt;
}

std::optional<float> queryUnitCurrentMovement(const Conditionals::RuntimeHooks& hooks,
                                              const logic::map::mapunit::MapUnit& unit) {
    if (hooks.getUnitCurrentMovement) {
        return hooks.getUnitCurrentMovement(unit);
    }
    const auto ctxHooks = GameContext::getRuntimeHooks();
    if (ctxHooks.getUnitCurrentMovement) {
        return ctxHooks.getUnitCurrentMovement(&unit);
    }
    return std::nullopt;
}

std::optional<bool> queryIsUnitTransported(const Conditionals::RuntimeHooks& hooks,
                                           const logic::map::mapunit::MapUnit& unit) {
    if (hooks.isUnitTransported) {
        return hooks.isUnitTransported(unit);
    }
    const auto countableHooks = CountablesUtil::getRuntimeHooks();
    if (countableHooks.isUnitTransported) {
        return countableHooks.isUnitTransported(unit);
    }
    return std::nullopt;
}

const logic::map::tile::Tile* queryUnitTile(const Conditionals::RuntimeHooks& hooks,
                                            const logic::map::mapunit::MapUnit& unit) {
    if (hooks.getUnitTile) {
        return hooks.getUnitTile(unit);
    }
    const auto countableHooks = CountablesUtil::getRuntimeHooks();
    if (countableHooks.getUnitTile) {
        return countableHooks.getUnitTile(unit);
    }
    const auto ctxHooks = GameContext::getRuntimeHooks();
    if (ctxHooks.getUnitTile) {
        if (!ctxHooks.unitHasTile || ctxHooks.unitHasTile(&unit)) {
            return ctxHooks.getUnitTile(&unit);
        }
        return nullptr;
    }
    return nullptr;
}

const logic::civilization::Civilization* queryUnitCiv(const Conditionals::RuntimeHooks& hooks,
                                                      const logic::map::mapunit::MapUnit& unit) {
    if (hooks.getUnitCiv) {
        return hooks.getUnitCiv(unit);
    }
    const auto ctxHooks = GameContext::getRuntimeHooks();
    if (ctxHooks.getUnitCiv) {
        return ctxHooks.getUnitCiv(&unit);
    }
    return nullptr;
}

const logic::civilization::Civilization* queryCombatantCivInfo(
    const Conditionals::RuntimeHooks& hooks,
    const logic::battle::ICombatant& combatant) {
    if (hooks.getCombatantCivInfo) {
        return hooks.getCombatantCivInfo(combatant);
    }
    const auto ctxHooks = GameContext::getRuntimeHooks();
    if (ctxHooks.getCombatantCivInfo) {
        return ctxHooks.getCombatantCivInfo(&combatant);
    }
    return nullptr;
}

std::optional<bool> queryTileMatchesFilter(const Conditionals::RuntimeHooks& hooks,
                                           const logic::map::tile::Tile& tile,
                                           std::string_view filter,
                                           const logic::civilization::Civilization* observingCiv) {
    if (hooks.tileMatchesFilter) {
        return hooks.tileMatchesFilter(tile, filter, observingCiv);
    }
    const auto countableHooks = CountablesUtil::getRuntimeHooks();
    if (countableHooks.tileMatchesFilter) {
        return countableHooks.tileMatchesFilter(tile, filter, observingCiv);
    }
    return std::nullopt;
}

bool combatActionMatches(const Conditionals::RuntimeHooks& hooks,
                         const std::optional<logic::battle::CombatAction>& action,
                         std::string_view expectedName,
                         int expectedOrdinal) {
    if (!action.has_value()) {
        return false;
    }
    if (hooks.getCombatActionName) {
        return hooks.getCombatActionName(*action) == expectedName;
    }
    const auto ctxHooks = GameContext::getRuntimeHooks();
    if (ctxHooks.getCombatActionName) {
        return ctxHooks.getCombatActionName(*action) == expectedName;
    }
    return static_cast<int>(*action) == expectedOrdinal;
}

bool matchModName(const Conditionals::RuntimeHooks& hooks,
                  std::string_view modName,
                  std::string_view filter) {
    if (hooks.modNameFilter) {
        return hooks.modNameFilter(modName, filter);
    }
    return Conditionals::modNameFilter(modName, filter);
}

} // namespace

// ============================================================================
// Hook management & registration
// ============================================================================

void Conditionals::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(conditionalsHooksMutex());
    conditionalsHooksSlot() = std::move(hooks);
}

Conditionals::RuntimeHooks Conditionals::getRuntimeHooks() {
    return currentConditionalsHooks();
}

void Conditionals::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(conditionalsHooksMutex());
    conditionalsHooksSlot() = RuntimeHooks{};
}

void Conditionals::registerUniqueRuntimeHooks() {
    auto uniqueHooks = Unique::getRuntimeHooks();
    uniqueHooks.conditionalApplies =
        [](const Unique* unique, const Unique& conditional, const GameContext& state) {
            return Conditionals::conditionalApplies(unique, conditional, state);
        };
    uniqueHooks.getCountableAmount = [](std::string_view parameter, const GameContext& state) {
        return CountablesUtil::getCountableAmount(parameter, state);
    };
    Unique::setRuntimeHooks(std::move(uniqueHooks));
}

// ============================================================================
// Mod name filter (mirrors ModCompatibility.modNameFilter)
// ============================================================================

bool Conditionals::modNameFilter(std::string_view modName, std::string_view filter) {
    if (modName == filter) {
        return true;
    }
    if (filter.size() < 3 || filter.front() != '*' || filter.back() != '*') {
        return false;
    }
    const std::string partialName = gdx::str::toLower(filter.substr(1, filter.size() - 2));
    return gdx::str::toLower(modName).find(partialName) != std::string::npos;
}

// ============================================================================
// State-based deterministic RNG
// ============================================================================

float Conditionals::getStateBasedRandom(const GameContext& state, const Unique* unique) {
    const auto hooks = currentConditionalsHooks();
    const std::int32_t turnsHash = queryGameInfoTurns(hooks, state.gameInfo).value_or(0);
    const std::int32_t uniqueHash = unique != nullptr ? unique->hashCode() : 0;
    const std::int32_t stateHash = state.hashCode();
    const std::int32_t seed = utils::hashOf(turnsHash, uniqueHash, stateHash);
    return gdx::Random(static_cast<std::int64_t>(seed)).nextFloat();
}

// ============================================================================
// Core conditional evaluation
// ============================================================================

bool Conditionals::conditionalApplies(const Unique& unique,
                                      const Unique& conditional,
                                      const GameContext& state) {
    return conditionalApplies(&unique, conditional, state);
}

bool Conditionals::conditionalApplies(const Unique& conditional, const GameContext& state) {
    return conditionalApplies(nullptr, conditional, state);
}

bool Conditionals::conditionalApplies(const Unique* unique,
                                      const Unique& conditional,
                                      const GameContext& state) {
    const auto hooks = currentConditionalsHooks();
    bool result = false;

    auto evaluate = [&]() {
        if (conditional.isOtherModifierType) {
            // Not a filtering condition, includes e.g. ModifierHiddenFromUsers
            result = true;
            return;
        }
        if (!conditional.type.has_value()) {
            result = false;
            return;
        }

        // Helper to simplify conditional tests requiring GameInfo
        auto checkOnGameInfo = [&](auto&& predicate) -> bool {
            if (state.gameInfo == nullptr) {
                return false;
            }
            return predicate(*state.gameInfo);
        };

        // Helper to simplify conditional tests requiring a Civilization
        auto checkOnCiv = [&](auto&& predicate) -> bool {
            const logic::civilization::Civilization* civ = state.relevantCiv();
            if (civ == nullptr) {
                return false;
            }
            return predicate(*civ);
        };

        // Helper to simplify conditional tests requiring a City
        auto checkOnCity = [&](auto&& predicate) -> bool {
            const logic::city::City* city = state.relevantCity();
            if (city == nullptr) {
                return false;
            }
            return predicate(*city);
        };

        // Helper to simplify the "compare civ's current era with named era" conditions
        auto compareEra = [&](std::string_view eraParam, auto&& compare) -> bool {
            if (state.gameInfo == nullptr) {
                return false;
            }
            const Ruleset* ruleset = queryGameInfoRuleset(hooks, state.gameInfo);
            if (ruleset == nullptr || !hooks.getRulesetEraNumber) {
                return false;
            }
            const std::optional<int> paramEra = hooks.getRulesetEraNumber(*ruleset, eraParam);
            if (!paramEra.has_value()) {
                return false;
            }
            const logic::civilization::Civilization* civ = state.relevantCiv();
            if (civ == nullptr) {
                return false;
            }
            const std::optional<int> civEra = queryCivEraNumber(hooks, *civ);
            if (!civEra.has_value()) {
                return false;
            }
            return compare(*civEra, *paramEra);
        };

        // Helper for ConditionalWhenAboveAmountStatResource and its below/between counterparts
        auto checkResourceOrStatAmount = [&](std::string_view resourceOrStatName,
                                             float lowerLimit,
                                             float upperLimit,
                                             bool modifyByGameSpeed,
                                             auto&& compare) -> bool {
            if (state.gameInfo == nullptr) {
                return false;
            }
            const Ruleset* ruleset = queryGameInfoRuleset(hooks, state.gameInfo);
            const auto speedMods =
                modifyByGameSpeed ? queryGameInfoSpeedModifiers(hooks, *state.gameInfo)
                                  : std::optional<SpeedModifiers>(SpeedModifiers{});

            const float resourceSpeedModifier =
                modifyByGameSpeed ? (speedMods.has_value() ? speedMods->modifier : 1.0f) : 1.0f;

            if (queryRulesetHasTileResource(hooks, ruleset, resourceOrStatName)) {
                return compare(state.getResourceAmount(std::string(resourceOrStatName)),
                               lowerLimit * resourceSpeedModifier,
                               upperLimit * resourceSpeedModifier);
            }

            const auto stat = stats::StatUtil::safeValueOf(resourceOrStatName);
            if (!stat.has_value()) {
                return false;
            }
            const int statReserve = state.getStatAmount(*stat);

            const float statSpeedModifier =
                modifyByGameSpeed
                    ? (speedMods.has_value() ? speedMods->statCostModifier(*stat) : 1.0f)
                    : 1.0f;
            return compare(statReserve,
                           lowerLimit * statSpeedModifier,
                           upperLimit * statSpeedModifier);
        };

        auto compareCountables2 = [&](std::string_view first,
                                      std::string_view second,
                                      auto&& compare) -> bool {
            const auto firstNumber = CountablesUtil::getCountableAmount(first, state);
            const auto secondNumber = CountablesUtil::getCountableAmount(second, state);
            if (firstNumber.has_value() && secondNumber.has_value()) {
                return compare(*firstNumber, *secondNumber);
            }
            return false;
        };

        auto compareCountables3 = [&](std::string_view first,
                                      std::string_view second,
                                      std::string_view third,
                                      auto&& compare) -> bool {
            const auto firstNumber = CountablesUtil::getCountableAmount(first, state);
            const auto secondNumber = CountablesUtil::getCountableAmount(second, state);
            const auto thirdNumber = CountablesUtil::getCountableAmount(third, state);
            if (firstNumber.has_value() && secondNumber.has_value() && thirdNumber.has_value()) {
                return compare(*firstNumber, *secondNumber, *thirdNumber);
            }
            return false;
        };

        auto civHasPolicyOrBelief = [&](const logic::civilization::Civilization& civ,
                                        std::string_view policyOrBelief) -> bool {
            if (hooks.civIsPolicyAdopted && hooks.civIsPolicyAdopted(civ, policyOrBelief)) {
                return true;
            }
            if (hooks.getCivReligion && hooks.religionHasBelief) {
                if (const Religion* religion = hooks.getCivReligion(civ);
                    religion != nullptr && hooks.religionHasBelief(*religion, policyOrBelief)) {
                    return true;
                }
            }
            return false;
        };

        const bool modifiedByGameSpeed = unique != nullptr && unique->isModifiedByGameSpeed();

        switch (*conditional.type) {
            case UniqueType::ConditionalChance: {
                const auto percent = parseFloatParam(conditional, 0);
                result = percent.has_value() &&
                         getStateBasedRandom(state, unique) < (*percent / 100.0f);
                return;
            }

            case UniqueType::ConditionalEveryTurns:
                result = checkOnGameInfo([&](const logic::GameInfo& gi) {
                    const auto turns = queryGameInfoTurns(hooks, &gi);
                    const auto interval = parseIntParam(conditional, 0);
                    return turns.has_value() && interval.has_value() && *interval != 0 &&
                           (*turns % *interval == 0);
                });
                return;

            case UniqueType::ConditionalBeforeTurns:
                result = checkOnGameInfo([&](const logic::GameInfo& gi) {
                    const auto turns = queryGameInfoTurns(hooks, &gi);
                    const auto limit = parseIntParam(conditional, 0);
                    return turns.has_value() && limit.has_value() && (*turns < *limit);
                });
                return;

            case UniqueType::ConditionalAfterTurns:
                result = checkOnGameInfo([&](const logic::GameInfo& gi) {
                    const auto turns = queryGameInfoTurns(hooks, &gi);
                    const auto limit = parseIntParam(conditional, 0);
                    return turns.has_value() && limit.has_value() && (*turns >= *limit);
                });
                return;

            case UniqueType::ConditionalTutorialsEnabled: {
                if (!hooks.getGameSettings) {
                    result = false;
                    return;
                }
                const metadata::GameSettings* settings = hooks.getGameSettings();
                result = settings != nullptr && settings->showTutorials;
                return;
            }

            case UniqueType::ConditionalTutorialCompleted: {
                if (conditional.params.empty() || !hooks.getGameSettings) {
                    result = false;
                    return;
                }
                const metadata::GameSettings* settings = hooks.getGameSettings();
                result = settings != nullptr &&
                         settings->tutorialTasksCompleted.contains(conditional.params[0]);
                return;
            }

            case UniqueType::ConditionalCivFilter:
                result = checkOnCiv([&](const logic::civilization::Civilization& civ) {
                    if (conditional.params.empty()) {
                        return false;
                    }
                    return queryCivMatchesFilter(hooks, civ, conditional.params[0], state)
                        .value_or(false);
                });
                return;

            case UniqueType::ConditionalWar:
                result = checkOnCiv([&](const logic::civilization::Civilization& civ) {
                    return hooks.isCivAtWar && hooks.isCivAtWar(civ);
                });
                return;

            case UniqueType::ConditionalNotWar:
                result = checkOnCiv([&](const logic::civilization::Civilization& civ) {
                    return hooks.isCivAtWar && !hooks.isCivAtWar(civ);
                });
                return;

            case UniqueType::ConditionalWithResource:
                result = !conditional.params.empty() &&
                         state.getResourceAmount(conditional.params[0]) > 0;
                return;

            case UniqueType::ConditionalWithoutResource:
                result = !conditional.params.empty() &&
                         state.getResourceAmount(conditional.params[0]) <= 0;
                return;

            case UniqueType::ConditionalWhenAboveAmountStatResource: {
                const auto lower = parseFloatParam(conditional, 0);
                result = conditional.params.size() >= 2 && lower.has_value() &&
                         checkResourceOrStatAmount(
                             conditional.params[1],
                             *lower,
                             (std::numeric_limits<float>::max)(),
                             modifiedByGameSpeed,
                             [](int current, float lowerLimit, float /*upperLimit*/) {
                                 return static_cast<float>(current) > lowerLimit;
                             });
                return;
            }

            case UniqueType::ConditionalWhenBelowAmountStatResource: {
                const auto upper = parseFloatParam(conditional, 0);
                result = conditional.params.size() >= 2 && upper.has_value() &&
                         checkResourceOrStatAmount(
                             conditional.params[1],
                             std::numeric_limits<float>::denorm_min(),
                             *upper,
                             modifiedByGameSpeed,
                             [](int current, float /*lowerLimit*/, float upperLimit) {
                                 return static_cast<float>(current) < upperLimit;
                             });
                return;
            }

            case UniqueType::ConditionalWhenBetweenStatResource: {
                const auto lower = parseFloatParam(conditional, 0);
                const auto upper = parseFloatParam(conditional, 1);
                result = conditional.params.size() >= 3 && lower.has_value() && upper.has_value() &&
                         checkResourceOrStatAmount(
                             conditional.params[2],
                             *lower,
                             *upper,
                             modifiedByGameSpeed,
                             [](int current, float lowerLimit, float upperLimit) {
                                 const float c = static_cast<float>(current);
                                 return c >= lowerLimit && c <= upperLimit;
                             });
                return;
            }

            case UniqueType::ConditionalHappy:
                result = checkOnCiv([&](const logic::civilization::Civilization& civ) {
                    return hooks.getCivHappiness && hooks.getCivHappiness(civ) >= 0;
                });
                return;

            case UniqueType::ConditionalGoldenAge:
                result = checkOnCiv([&](const logic::civilization::Civilization& civ) {
                    return hooks.isCivInGoldenAge && hooks.isCivInGoldenAge(civ);
                });
                return;

            case UniqueType::ConditionalNotGoldenAge:
                result = checkOnCiv([&](const logic::civilization::Civilization& civ) {
                    return hooks.isCivInGoldenAge && !hooks.isCivInGoldenAge(civ);
                });
                return;

            case UniqueType::ConditionalBeforeEra:
                result = !conditional.params.empty() &&
                         compareEra(conditional.params[0],
                                    [](int current, int param) { return current < param; });
                return;

            case UniqueType::ConditionalStartingFromEra:
                result = !conditional.params.empty() &&
                         compareEra(conditional.params[0],
                                    [](int current, int param) { return current >= param; });
                return;

            case UniqueType::ConditionalDuringEra:
                result = !conditional.params.empty() &&
                         compareEra(conditional.params[0],
                                    [](int current, int param) { return current == param; });
                return;

            case UniqueType::ConditionalIfStartingInEra:
                result = checkOnGameInfo([&](const logic::GameInfo& gi) {
                    if (conditional.params.empty() || !hooks.getGameInfoParameters) {
                        return false;
                    }
                    const metadata::GameParameters* params = hooks.getGameInfoParameters(gi);
                    return params != nullptr && params->startingEra == conditional.params[0];
                });
                return;

            case UniqueType::ConditionalSpeed:
                result = checkOnGameInfo([&](const logic::GameInfo& gi) {
                    if (conditional.params.empty() || !hooks.getGameInfoParameters) {
                        return false;
                    }
                    const metadata::GameParameters* params = hooks.getGameInfoParameters(gi);
                    return params != nullptr && params->speed == conditional.params[0];
                });
                return;

            case UniqueType::ConditionalDifficulty:
                result = checkOnGameInfo([&](const logic::GameInfo& gi) {
                    if (conditional.params.empty() || !hooks.getGameInfoParameters) {
                        return false;
                    }
                    const metadata::GameParameters* params = hooks.getGameInfoParameters(gi);
                    return params != nullptr && params->difficulty == conditional.params[0];
                });
                return;

            case UniqueType::ConditionalDifficultyOrHigher:
                result = checkOnGameInfo([&](const logic::GameInfo& gi) {
                    if (conditional.params.empty()) {
                        return false;
                    }
                    const std::string& difficulty = conditional.params[0];
                    const Ruleset* ruleset = queryGameInfoRuleset(hooks, &gi);
                    const auto difficultySet = queryRulesetDifficultyKeys(hooks, ruleset);
                    if (!difficultySet.has_value() || !difficultySet->contains(difficulty)) {
                        return false;
                    }
                    std::string currentDifficulty;
                    if (hooks.getGameInfoDifficultyName) {
                        currentDifficulty = hooks.getGameInfoDifficultyName(gi);
                    } else if (hooks.getGameInfoParameters) {
                        if (const metadata::GameParameters* gp = hooks.getGameInfoParameters(gi)) {
                            currentDifficulty = gp->difficulty;
                        }
                    } else {
                        return false;
                    }
                    const std::vector<std::string> difficulties = difficultySet->toVector();
                    const auto curIt =
                        std::find(difficulties.begin(), difficulties.end(), currentDifficulty);
                    const auto targetIt =
                        std::find(difficulties.begin(), difficulties.end(), difficulty);
                    const std::ptrdiff_t curIdx =
                        curIt == difficulties.end()
                            ? static_cast<std::ptrdiff_t>(-1)
                            : std::distance(difficulties.begin(), curIt);
                    const std::ptrdiff_t targetIdx =
                        targetIt == difficulties.end()
                            ? static_cast<std::ptrdiff_t>(-1)
                            : std::distance(difficulties.begin(), targetIt);
                    return curIdx >= targetIdx;
                });
                return;

            case UniqueType::ConditionalDifficultyOrLower:
                result = checkOnGameInfo([&](const logic::GameInfo& gi) {
                    if (conditional.params.empty()) {
                        return false;
                    }
                    const std::string& difficulty = conditional.params[0];
                    const Ruleset* ruleset = queryGameInfoRuleset(hooks, &gi);
                    const auto difficultySet = queryRulesetDifficultyKeys(hooks, ruleset);
                    if (!difficultySet.has_value() || !difficultySet->contains(difficulty)) {
                        return false;
                    }
                    std::string currentDifficulty;
                    if (hooks.getGameInfoDifficultyName) {
                        currentDifficulty = hooks.getGameInfoDifficultyName(gi);
                    } else if (hooks.getGameInfoParameters) {
                        if (const metadata::GameParameters* gp = hooks.getGameInfoParameters(gi)) {
                            currentDifficulty = gp->difficulty;
                        }
                    } else {
                        return false;
                    }
                    const std::vector<std::string> difficulties = difficultySet->toVector();
                    const auto curIt =
                        std::find(difficulties.begin(), difficulties.end(), currentDifficulty);
                    const auto targetIt =
                        std::find(difficulties.begin(), difficulties.end(), difficulty);
                    const std::ptrdiff_t curIdx =
                        curIt == difficulties.end()
                            ? static_cast<std::ptrdiff_t>(-1)
                            : std::distance(difficulties.begin(), curIt);
                    const std::ptrdiff_t targetIdx =
                        targetIt == difficulties.end()
                            ? static_cast<std::ptrdiff_t>(-1)
                            : std::distance(difficulties.begin(), targetIt);
                    return curIdx <= targetIdx;
                });
                return;

            case UniqueType::ConditionalVictoryEnabled:
                result = checkOnGameInfo([&](const logic::GameInfo& gi) {
                    if (conditional.params.empty() || !hooks.getGameInfoParameters) {
                        return false;
                    }
                    const metadata::GameParameters* params = hooks.getGameInfoParameters(gi);
                    return params != nullptr &&
                           gdx::contains(params->victoryTypes, conditional.params[0]);
                });
                return;

            case UniqueType::ConditionalVictoryDisabled:
                result = checkOnGameInfo([&](const logic::GameInfo& gi) {
                    if (conditional.params.empty() || !hooks.getGameInfoParameters) {
                        return false;
                    }
                    const metadata::GameParameters* params = hooks.getGameInfoParameters(gi);
                    return params != nullptr &&
                           !gdx::contains(params->victoryTypes, conditional.params[0]);
                });
                return;

            case UniqueType::ConditionalReligionEnabled:
                result = checkOnGameInfo([&](const logic::GameInfo& gi) {
                    return hooks.isGameInfoReligionEnabled && hooks.isGameInfoReligionEnabled(gi);
                });
                return;

            case UniqueType::ConditionalReligionDisabled:
                result = checkOnGameInfo([&](const logic::GameInfo& gi) {
                    return hooks.isGameInfoReligionEnabled && !hooks.isGameInfoReligionEnabled(gi);
                });
                return;

            case UniqueType::ConditionalEspionageEnabled:
                result = checkOnGameInfo([&](const logic::GameInfo& gi) {
                    return hooks.isGameInfoEspionageEnabled &&
                           hooks.isGameInfoEspionageEnabled(gi);
                });
                return;

            case UniqueType::ConditionalEspionageDisabled:
                result = checkOnGameInfo([&](const logic::GameInfo& gi) {
                    return hooks.isGameInfoEspionageEnabled &&
                           !hooks.isGameInfoEspionageEnabled(gi);
                });
                return;

            case UniqueType::ConditionalNuclearWeaponsEnabled:
                result = checkOnGameInfo([&](const logic::GameInfo& gi) {
                    if (!hooks.getGameInfoParameters) {
                        return false;
                    }
                    const metadata::GameParameters* params = hooks.getGameInfoParameters(gi);
                    return params != nullptr && params->nuclearWeaponsEnabled;
                });
                return;

            case UniqueType::ConditionalNuclearWeaponsDisabled:
                result = checkOnGameInfo([&](const logic::GameInfo& gi) {
                    if (!hooks.getGameInfoParameters) {
                        return false;
                    }
                    const metadata::GameParameters* params = hooks.getGameInfoParameters(gi);
                    return params != nullptr && !params->nuclearWeaponsEnabled;
                });
                return;

            case UniqueType::ConditionalTech:
                result = checkOnCiv([&](const logic::civilization::Civilization& civ) {
                    if (conditional.params.empty()) {
                        return false;
                    }
                    const std::string& filter = conditional.params[0];
                    const logic::GameInfo* gi = state.gameInfo;
                    if (gi == nullptr) {
                        const auto ctxHooks = GameContext::getRuntimeHooks();
                        if (ctxHooks.getCivGameInfo) {
                            gi = ctxHooks.getCivGameInfo(&civ);
                        }
                    }
                    const Ruleset* ruleset = queryGameInfoRuleset(hooks, gi);
                    if (ruleset != nullptr && queryRulesetHasTechnology(hooks, ruleset, filter)) {
                        // Fast common case: exact technology name
                        return hooks.civIsTechResearched && hooks.civIsTechResearched(civ, filter);
                    }
                    if (!hooks.getCivResearchedTechnologies) {
                        return false;
                    }
                    for (const tech::Technology* tech : hooks.getCivResearchedTechnologies(civ)) {
                        if (tech != nullptr &&
                            queryTechnologyMatchesFilter(hooks, *tech, filter).value_or(false)) {
                            return true;
                        }
                    }
                    return false;
                });
                return;

            case UniqueType::ConditionalNoTech:
                result = checkOnCiv([&](const logic::civilization::Civilization& civ) {
                    if (conditional.params.empty()) {
                        return false;
                    }
                    const std::string& filter = conditional.params[0];
                    const logic::GameInfo* gi = state.gameInfo;
                    if (gi == nullptr) {
                        const auto ctxHooks = GameContext::getRuntimeHooks();
                        if (ctxHooks.getCivGameInfo) {
                            gi = ctxHooks.getCivGameInfo(&civ);
                        }
                    }
                    const Ruleset* ruleset = queryGameInfoRuleset(hooks, gi);
                    if (ruleset != nullptr && queryRulesetHasTechnology(hooks, ruleset, filter)) {
                        // Fast common case: exact technology name
                        return hooks.civIsTechResearched && !hooks.civIsTechResearched(civ, filter);
                    }
                    if (!hooks.getCivResearchedTechnologies) {
                        return false;
                    }
                    for (const tech::Technology* tech : hooks.getCivResearchedTechnologies(civ)) {
                        if (tech == nullptr) {
                            continue;
                        }
                        const auto matched = queryTechnologyMatchesFilter(hooks, *tech, filter);
                        if (!matched.has_value() || *matched) {
                            return false;
                        }
                    }
                    return true;
                });
                return;

            case UniqueType::ConditionalWhileResearching:
                result = checkOnCiv([&](const logic::civilization::Civilization& civ) {
                    if (conditional.params.empty() || !hooks.getCivCurrentTechnology) {
                        return false;
                    }
                    const tech::Technology* currentTech = hooks.getCivCurrentTechnology(civ);
                    return currentTech != nullptr &&
                           queryTechnologyMatchesFilter(hooks, *currentTech, conditional.params[0])
                               .value_or(false);
                });
                return;

            case UniqueType::ConditionalNoCivAdopted:
                result = checkOnGameInfo([&](const logic::GameInfo& gi) {
                    if (conditional.params.empty() || !hooks.isCivMajor) {
                        return false;
                    }
                    const auto civs = queryGameInfoCivilizations(hooks, gi);
                    if (!civs.has_value()) {
                        return false;
                    }
                    const std::string& policyOrBelief = conditional.params[0];
                    for (const logic::civilization::Civilization* civ : *civs) {
                        if (civ == nullptr) {
                            continue;
                        }
                        if (hooks.isCivMajor(*civ) && queryCivIsAlive(hooks, *civ).value_or(false) &&
                            civHasPolicyOrBelief(*civ, policyOrBelief)) {
                            return false;
                        }
                    }
                    return true;
                });
                return;

            case UniqueType::ConditionalAfterPolicyOrBelief:
                result = checkOnCiv([&](const logic::civilization::Civilization& civ) {
                    if (conditional.params.empty()) {
                        return false;
                    }
                    return civHasPolicyOrBelief(civ, conditional.params[0]);
                });
                return;

            case UniqueType::ConditionalBeforePolicyOrBelief:
                result = checkOnCiv([&](const logic::civilization::Civilization& civ) {
                    if (conditional.params.empty() ||
                        (!hooks.civIsPolicyAdopted &&
                         !(hooks.getCivReligion && hooks.religionHasBelief))) {
                        return false;
                    }
                    return !civHasPolicyOrBelief(civ, conditional.params[0]);
                });
                return;

            case UniqueType::ConditionalBeforePantheon:
                result = checkOnCiv([&](const logic::civilization::Civilization& civ) {
                    return hooks.getCivReligionStage &&
                           hooks.getCivReligionStage(civ) == ReligionStage::None;
                });
                return;

            case UniqueType::ConditionalAfterPantheon:
                result = checkOnCiv([&](const logic::civilization::Civilization& civ) {
                    return hooks.getCivReligionStage &&
                           hooks.getCivReligionStage(civ) != ReligionStage::None;
                });
                return;

            case UniqueType::ConditionalBeforeReligion:
                result = checkOnCiv([&](const logic::civilization::Civilization& civ) {
                    return hooks.getCivReligionStage &&
                           static_cast<int>(hooks.getCivReligionStage(civ)) <
                               static_cast<int>(ReligionStage::Religion);
                });
                return;

            case UniqueType::ConditionalAfterReligion:
                result = checkOnCiv([&](const logic::civilization::Civilization& civ) {
                    return hooks.getCivReligionStage &&
                           static_cast<int>(hooks.getCivReligionStage(civ)) >=
                               static_cast<int>(ReligionStage::Religion);
                });
                return;

            case UniqueType::ConditionalBeforeEnhancingReligion:
                result = checkOnCiv([&](const logic::civilization::Civilization& civ) {
                    return hooks.getCivReligionStage &&
                           static_cast<int>(hooks.getCivReligionStage(civ)) <
                               static_cast<int>(ReligionStage::EnhancedReligion);
                });
                return;

            case UniqueType::ConditionalAfterEnhancingReligion:
                result = checkOnCiv([&](const logic::civilization::Civilization& civ) {
                    return hooks.getCivReligionStage &&
                           static_cast<int>(hooks.getCivReligionStage(civ)) >=
                               static_cast<int>(ReligionStage::EnhancedReligion);
                });
                return;

            case UniqueType::ConditionalAfterGeneratingGreatProphet:
                result = checkOnCiv([&](const logic::civilization::Civilization& civ) {
                    return hooks.getCivGreatProphetsEarned &&
                           hooks.getCivGreatProphetsEarned(civ) > 0;
                });
                return;

            case UniqueType::ConditionalBuildingBuilt:
                result = checkOnCiv([&](const logic::civilization::Civilization& civ) {
                    if (conditional.params.empty() || !hooks.cityContainsBuildingOrEquivalent) {
                        return false;
                    }
                    const auto cities = queryCivCities(hooks, civ);
                    if (!cities.has_value()) {
                        return false;
                    }
                    for (const logic::city::City* city : *cities) {
                        if (city != nullptr &&
                            hooks.cityContainsBuildingOrEquivalent(*city, conditional.params[0])) {
                            return true;
                        }
                    }
                    return false;
                });
                return;

            case UniqueType::ConditionalBuildingNotBuilt:
                result = checkOnCiv([&](const logic::civilization::Civilization& civ) {
                    if (conditional.params.empty() || !hooks.cityContainsBuildingOrEquivalent) {
                        return false;
                    }
                    const auto cities = queryCivCities(hooks, civ);
                    if (!cities.has_value()) {
                        return false;
                    }
                    for (const logic::city::City* city : *cities) {
                        if (city != nullptr &&
                            hooks.cityContainsBuildingOrEquivalent(*city, conditional.params[0])) {
                            return false;
                        }
                    }
                    return true;
                });
                return;

            case UniqueType::ConditionalBuildingBuiltAll:
                result = checkOnCiv([&](const logic::civilization::Civilization& civ) {
                    if (conditional.params.size() < 2 || !hooks.cityContainsBuildingOrEquivalent) {
                        return false;
                    }
                    const auto cities = queryCivCities(hooks, civ);
                    if (!cities.has_value()) {
                        return false;
                    }
                    for (const logic::city::City* city : *cities) {
                        if (city == nullptr) {
                            continue;
                        }
                        const auto matched =
                            queryCityMatchesFilter(hooks, *city, conditional.params[1], &civ);
                        if (!matched.has_value()) {
                            return false;
                        }
                        if (!(*matched)) {
                            continue;
                        }
                        if (!hooks.cityContainsBuildingOrEquivalent(*city, conditional.params[0])) {
                            return false;
                        }
                    }
                    return true;
                });
                return;

            case UniqueType::ConditionalBuildingBuiltAmount:
                result = checkOnCiv([&](const logic::civilization::Civilization& civ) {
                    const auto requiredAmount = parseIntParam(conditional, 1);
                    if (conditional.params.size() < 3 || !requiredAmount.has_value() ||
                        !hooks.cityContainsBuildingOrEquivalent) {
                        return false;
                    }
                    const auto cities = queryCivCities(hooks, civ);
                    if (!cities.has_value()) {
                        return false;
                    }
                    int count = 0;
                    for (const logic::city::City* city : *cities) {
                        if (city != nullptr &&
                            hooks.cityContainsBuildingOrEquivalent(*city, conditional.params[0]) &&
                            queryCityMatchesFilter(hooks, *city, conditional.params[2], &civ)
                                .value_or(false)) {
                            ++count;
                        }
                    }
                    return count >= *requiredAmount;
                });
                return;

            case UniqueType::ConditionalBuildingBuiltByAnybody:
                result = checkOnGameInfo([&](const logic::GameInfo& gi) {
                    if (conditional.params.empty() || !hooks.cityContainsBuildingOrEquivalent) {
                        return false;
                    }
                    const auto cities = queryGameInfoCities(hooks, gi);
                    if (!cities.has_value()) {
                        return false;
                    }
                    for (const logic::city::City* city : *cities) {
                        if (city != nullptr &&
                            hooks.cityContainsBuildingOrEquivalent(*city, conditional.params[0])) {
                            return true;
                        }
                    }
                    return false;
                });
                return;

            case UniqueType::ConditionalBuildingNotBuiltByAnybody:
                // Negation intentionally wraps checkOnGameInfo, matching upstream Conditionals.kt.
                result = !checkOnGameInfo([&](const logic::GameInfo& gi) {
                    if (conditional.params.empty() || !hooks.cityContainsBuildingOrEquivalent) {
                        return false;
                    }
                    const auto cities = queryGameInfoCities(hooks, gi);
                    if (!cities.has_value()) {
                        return false;
                    }
                    for (const logic::city::City* city : *cities) {
                        if (city != nullptr &&
                            hooks.cityContainsBuildingOrEquivalent(*city, conditional.params[0])) {
                            return true;
                        }
                    }
                    return false;
                });
                return;

            // Filtered via city.getMatchingUniques
            case UniqueType::ConditionalInThisCity:
                result = state.relevantCity() != nullptr;
                return;

            case UniqueType::ConditionalCityFilter:
                result = checkOnCity([&](const logic::city::City& city) {
                    if (conditional.params.empty()) {
                        return false;
                    }
                    return queryCityMatchesFilter(
                               hooks, city, conditional.params[0], state.relevantCiv())
                        .value_or(false);
                });
                return;

            case UniqueType::ConditionalCityConnected:
                result = checkOnCity([&](const logic::city::City& city) {
                    return hooks.isCityConnectedToCapital && hooks.isCityConnectedToCapital(city);
                });
                return;

            case UniqueType::ConditionalCityReligion:
                result = checkOnCity([&](const logic::city::City& city) {
                    if (conditional.params.empty() || !hooks.getCityMajorityReligion ||
                        !hooks.religionMatchesFilter) {
                        return false;
                    }
                    const Religion* majority = hooks.getCityMajorityReligion(city);
                    return majority != nullptr &&
                           hooks.religionMatchesFilter(
                               *majority, conditional.params[0], state, state.relevantCiv());
                });
                return;

            case UniqueType::ConditionalCityNotReligion:
                result = checkOnCity([&](const logic::city::City& city) {
                    if (conditional.params.empty() || !hooks.getCityMajorityReligion) {
                        return false;
                    }
                    const Religion* majority = hooks.getCityMajorityReligion(city);
                    if (majority == nullptr) {
                        return true;
                    }
                    if (!hooks.religionMatchesFilter) {
                        return false;
                    }
                    return !hooks.religionMatchesFilter(
                        *majority, conditional.params[0], state, state.relevantCiv());
                });
                return;

            case UniqueType::ConditionalCityMajorReligion:
                result = checkOnCity([&](const logic::city::City& city) {
                    if (!hooks.getCityMajorityReligion || !hooks.isReligionMajor) {
                        return false;
                    }
                    const Religion* majority = hooks.getCityMajorityReligion(city);
                    return majority != nullptr && hooks.isReligionMajor(*majority);
                });
                return;

            case UniqueType::ConditionalCityEnhancedReligion:
                result = checkOnCity([&](const logic::city::City& city) {
                    if (!hooks.getCityMajorityReligion || !hooks.isReligionEnhanced) {
                        return false;
                    }
                    const Religion* majority = hooks.getCityMajorityReligion(city);
                    return majority != nullptr && hooks.isReligionEnhanced(*majority);
                });
                return;

            case UniqueType::ConditionalCityThisReligion:
                result = checkOnCity([&](const logic::city::City& city) {
                    if (!hooks.getCityMajorityReligion || !hooks.getCivReligion) {
                        return false;
                    }
                    const Religion* majority = hooks.getCityMajorityReligion(city);
                    const logic::civilization::Civilization* relCiv = state.relevantCiv();
                    const Religion* civReligion =
                        relCiv != nullptr ? hooks.getCivReligion(*relCiv) : nullptr;
                    return majority != nullptr && majority == civReligion;
                });
                return;

            case UniqueType::ConditionalWLTKD:
                result = checkOnCity([&](const logic::city::City& city) {
                    return hooks.isCityWeLoveTheKingDayActive &&
                           hooks.isCityWeLoveTheKingDayActive(city);
                });
                return;

            case UniqueType::ConditionalCityWithBuilding:
                result = checkOnCity([&](const logic::city::City& city) {
                    return !conditional.params.empty() && hooks.cityContainsBuildingOrEquivalent &&
                           hooks.cityContainsBuildingOrEquivalent(city, conditional.params[0]);
                });
                return;

            case UniqueType::ConditionalCityWithoutBuilding:
                result = checkOnCity([&](const logic::city::City& city) {
                    return !conditional.params.empty() && hooks.cityContainsBuildingOrEquivalent &&
                           !hooks.cityContainsBuildingOrEquivalent(city, conditional.params[0]);
                });
                return;

            case UniqueType::ConditionalPopulationFilter:
                result = checkOnCity([&](const logic::city::City& city) {
                    const auto limit = parseIntParam(conditional, 0);
                    if (conditional.params.size() < 2 || !limit.has_value()) {
                        return false;
                    }
                    const auto amount =
                        queryCityPopulationFilterAmount(hooks, city, conditional.params[1]);
                    return amount.has_value() && *amount >= *limit;
                });
                return;

            case UniqueType::ConditionalExactPopulationFilter:
                result = checkOnCity([&](const logic::city::City& city) {
                    const auto target = parseIntParam(conditional, 0);
                    if (conditional.params.size() < 2 || !target.has_value()) {
                        return false;
                    }
                    const auto amount =
                        queryCityPopulationFilterAmount(hooks, city, conditional.params[1]);
                    return amount.has_value() && *amount == *target;
                });
                return;

            case UniqueType::ConditionalBetweenPopulationFilter:
                result = checkOnCity([&](const logic::city::City& city) {
                    const auto low = parseIntParam(conditional, 0);
                    const auto high = parseIntParam(conditional, 1);
                    if (conditional.params.size() < 3 || !low.has_value() || !high.has_value()) {
                        return false;
                    }
                    const auto amount =
                        queryCityPopulationFilterAmount(hooks, city, conditional.params[2]);
                    return amount.has_value() && *amount >= *low && *amount <= *high;
                });
                return;

            case UniqueType::ConditionalBelowPopulationFilter:
                result = checkOnCity([&](const logic::city::City& city) {
                    const auto limit = parseIntParam(conditional, 0);
                    if (conditional.params.size() < 2 || !limit.has_value()) {
                        return false;
                    }
                    const auto amount =
                        queryCityPopulationFilterAmount(hooks, city, conditional.params[1]);
                    return amount.has_value() && *amount < *limit;
                });
                return;

            case UniqueType::ConditionalWhenGarrisoned:
                result = checkOnCity([&](const logic::city::City& city) {
                    if (!hooks.getTileMilitaryUnit || !hooks.unitCanGarrison) {
                        return false;
                    }
                    const logic::map::tile::Tile* center = queryCityCenterTile(hooks, city);
                    if (center == nullptr) {
                        return false;
                    }
                    const logic::map::mapunit::MapUnit* garrison =
                        hooks.getTileMilitaryUnit(*center);
                    return garrison != nullptr && hooks.unitCanGarrison(*garrison);
                });
                return;

            case UniqueType::ConditionalVsCity:
                result = state.theirCombatant != nullptr && hooks.combatantMatchesFilter &&
                         hooks.combatantMatchesFilter(*state.theirCombatant, "City", false);
                return;

            case UniqueType::ConditionalVsUnits:
            case UniqueType::ConditionalVsCombatant:
                result = !conditional.params.empty() && state.theirCombatant != nullptr &&
                         hooks.combatantMatchesFilter &&
                         hooks.combatantMatchesFilter(
                             *state.theirCombatant, conditional.params[0], true);
                return;

            case UniqueType::ConditionalOurUnit:
            case UniqueType::ConditionalOurUnitOnUnit: {
                const logic::map::mapunit::MapUnit* relUnit = state.relevantUnit();
                result = !conditional.params.empty() && relUnit != nullptr &&
                         queryUnitMatchesFilter(hooks, *relUnit, conditional.params[0])
                             .value_or(false);
                return;
            }

            case UniqueType::ConditionalUnitWithPromotion: {
                const logic::map::mapunit::MapUnit* relUnit = state.relevantUnit();
                if (conditional.params.empty() || relUnit == nullptr) {
                    result = false;
                    return;
                }
                const bool hasPromotion =
                    hooks.unitHasPromotion && hooks.unitHasPromotion(*relUnit, conditional.params[0]);
                const bool hasStatus =
                    hooks.unitHasStatus && hooks.unitHasStatus(*relUnit, conditional.params[0]);
                result = hasPromotion || hasStatus;
                return;
            }

            case UniqueType::ConditionalUnitWithoutPromotion: {
                const logic::map::mapunit::MapUnit* relUnit = state.relevantUnit();
                if (conditional.params.empty() || relUnit == nullptr ||
                    (!hooks.unitHasPromotion && !hooks.unitHasStatus)) {
                    result = false;
                    return;
                }
                const bool hasPromotion =
                    hooks.unitHasPromotion && hooks.unitHasPromotion(*relUnit, conditional.params[0]);
                const bool hasStatus =
                    hooks.unitHasStatus && hooks.unitHasStatus(*relUnit, conditional.params[0]);
                result = !(hasPromotion || hasStatus);
                return;
            }

            case UniqueType::ConditionalAttacking:
                result = combatActionMatches(hooks, state.combatAction, "Attack", 0);
                return;

            case UniqueType::ConditionalDefending:
                result = combatActionMatches(hooks, state.combatAction, "Defend", 1);
                return;

            case UniqueType::ConditionalAboveHP: {
                const auto threshold = parseIntParam(conditional, 0);
                if (!threshold.has_value()) {
                    result = false;
                    return;
                }
                const logic::map::mapunit::MapUnit* relUnit = state.relevantUnit();
                const bool unitAbove =
                    relUnit != nullptr && hooks.getUnitHealth &&
                    hooks.getUnitHealth(*relUnit) > *threshold;
                const bool combatantAbove =
                    state.ourCombatant != nullptr && hooks.getCombatantHealth &&
                    hooks.getCombatantHealth(*state.ourCombatant) > *threshold;
                result = unitAbove || combatantAbove;
                return;
            }

            case UniqueType::ConditionalBelowHP: {
                const auto threshold = parseIntParam(conditional, 0);
                if (!threshold.has_value()) {
                    result = false;
                    return;
                }
                const logic::map::mapunit::MapUnit* relUnit = state.relevantUnit();
                const bool unitBelow =
                    relUnit != nullptr && hooks.getUnitHealth &&
                    hooks.getUnitHealth(*relUnit) < *threshold;
                const bool combatantBelow =
                    state.ourCombatant != nullptr && hooks.getCombatantHealth &&
                    hooks.getCombatantHealth(*state.ourCombatant) < *threshold;
                result = unitBelow || combatantBelow;
                return;
            }

            case UniqueType::ConditionalAboveMovement: {
                const auto threshold = parseIntParam(conditional, 0);
                const logic::map::mapunit::MapUnit* relUnit = state.relevantUnit();
                if (!threshold.has_value() || relUnit == nullptr) {
                    result = false;
                    return;
                }
                const auto movement = queryUnitCurrentMovement(hooks, *relUnit);
                result = movement.has_value() && *movement > static_cast<float>(*threshold);
                return;
            }

            case UniqueType::ConditionalBelowMovement: {
                const auto threshold = parseIntParam(conditional, 0);
                const logic::map::mapunit::MapUnit* relUnit = state.relevantUnit();
                if (!threshold.has_value() || relUnit == nullptr) {
                    result = false;
                    return;
                }
                const auto movement = queryUnitCurrentMovement(hooks, *relUnit);
                result = movement.has_value() && *movement < static_cast<float>(*threshold);
                return;
            }

            case UniqueType::ConditionalHasNotUsedOtherActions:
                // Intentionally inspects state.unit directly so BaseUnit.hasUnique() returns true.
                result = state.unit == nullptr ||
                         (hooks.unitAbilityToTimesUsedIsEmpty &&
                          hooks.unitAbilityToTimesUsedIsEmpty(*state.unit));
                return;

            case UniqueType::ConditionalStackedWithUnit: {
                const logic::map::mapunit::MapUnit* relUnit = state.relevantUnit();
                if (conditional.params.empty() || relUnit == nullptr || !hooks.getTileUnits) {
                    result = false;
                    return;
                }
                const logic::map::tile::Tile* unitTile = queryUnitTile(hooks, *relUnit);
                if (unitTile == nullptr) {
                    result = false;
                    return;
                }
                for (const logic::map::mapunit::MapUnit* other : hooks.getTileUnits(*unitTile)) {
                    if (other != nullptr && other != relUnit &&
                        queryUnitMatchesFilter(hooks, *other, conditional.params[0])
                            .value_or(false)) {
                        result = true;
                        return;
                    }
                }
                result = false;
                return;
            }

            case UniqueType::ConditionalNotStackedWithUnit: {
                const logic::map::mapunit::MapUnit* relUnit = state.relevantUnit();
                if (relUnit == nullptr) {
                    result = true;
                    return;
                }
                if (conditional.params.empty() || !hooks.getTileUnits) {
                    result = false;
                    return;
                }
                const logic::map::tile::Tile* unitTile = queryUnitTile(hooks, *relUnit);
                if (unitTile == nullptr) {
                    result = true;
                    return;
                }
                for (const logic::map::mapunit::MapUnit* other : hooks.getTileUnits(*unitTile)) {
                    if (other == nullptr || other == relUnit) {
                        continue;
                    }
                    const auto matched =
                        queryUnitMatchesFilter(hooks, *other, conditional.params[0]);
                    if (!matched.has_value() || *matched) {
                        result = false;
                        return;
                    }
                }
                result = true;
                return;
            }

            case UniqueType::ConditionalInTiles: {
                const logic::map::tile::Tile* relTile = state.relevantTile();
                result = !conditional.params.empty() && relTile != nullptr &&
                         queryTileMatchesFilter(
                             hooks, *relTile, conditional.params[0], state.relevantCiv())
                             .value_or(false);
                return;
            }

            case UniqueType::ConditionalInTilesNot: {
                const logic::map::tile::Tile* relTile = state.relevantTile();
                if (conditional.params.empty() || relTile == nullptr) {
                    result = false;
                    return;
                }
                const auto matched = queryTileMatchesFilter(
                    hooks, *relTile, conditional.params[0], state.relevantCiv());
                result = matched.has_value() && !(*matched);
                return;
            }

            case UniqueType::ConditionalAdjacentTo: {
                const logic::map::tile::Tile* relTile = state.relevantTile();
                result = !conditional.params.empty() && relTile != nullptr &&
                         hooks.tileIsAdjacentTo &&
                         hooks.tileIsAdjacentTo(
                             *relTile, conditional.params[0], state.relevantCiv());
                return;
            }

            case UniqueType::ConditionalNotAdjacentTo: {
                const logic::map::tile::Tile* relTile = state.relevantTile();
                result = !conditional.params.empty() && relTile != nullptr &&
                         hooks.tileIsAdjacentTo &&
                         !hooks.tileIsAdjacentTo(
                             *relTile, conditional.params[0], state.relevantCiv());
                return;
            }

            case UniqueType::ConditionalFightingInTiles:
                result = !conditional.params.empty() && state.attackedTile != nullptr &&
                         queryTileMatchesFilter(
                             hooks, *state.attackedTile, conditional.params[0], state.relevantCiv())
                             .value_or(false);
                return;

            case UniqueType::ConditionalNearTiles: {
                const auto distance = parseIntParam(conditional, 0);
                const logic::map::tile::Tile* relTile = state.relevantTile();
                if (conditional.params.size() < 2 || !distance.has_value() || relTile == nullptr ||
                    !hooks.getTilesInDistance) {
                    result = false;
                    return;
                }
                const logic::civilization::Civilization* relCiv = state.relevantCiv();
                for (const logic::map::tile::Tile* tile :
                     hooks.getTilesInDistance(*relTile, *distance)) {
                    if (tile != nullptr &&
                        queryTileMatchesFilter(hooks, *tile, conditional.params[1], relCiv)
                            .value_or(false)) {
                        result = true;
                        return;
                    }
                }
                result = false;
                return;
            }

            case UniqueType::ConditionalVsLargerCiv: {
                const logic::civilization::Civilization* relCiv = state.relevantCiv();
                const int yourCities =
                    relCiv != nullptr ? queryCivCityCount(hooks, *relCiv).value_or(1) : 1;
                const logic::civilization::Civilization* theirCiv =
                    state.theirCombatant != nullptr
                        ? queryCombatantCivInfo(hooks, *state.theirCombatant)
                        : nullptr;
                const int theirCities =
                    theirCiv != nullptr ? queryCivCityCount(hooks, *theirCiv).value_or(0) : 0;
                result = yourCities < theirCities;
                return;
            }

            case UniqueType::ConditionalForeignContinent:
                result = checkOnCiv([&](const logic::civilization::Civilization& civ) {
                    const logic::map::tile::Tile* relTile = state.relevantTile();
                    if (relTile == nullptr) {
                        return false;
                    }
                    const auto cityCount = queryCivCityCount(hooks, civ);
                    if (cityCount.has_value() && *cityCount == 0) {
                        return true;
                    }
                    if (!hooks.getCivCapital) {
                        return false;
                    }
                    const logic::city::City* capital = hooks.getCivCapital(civ);
                    if (capital == nullptr) {
                        return true;
                    }
                    if (!hooks.getTileContinent) {
                        return false;
                    }
                    const logic::map::tile::Tile* capitalTile = queryCityCenterTile(hooks, *capital);
                    if (capitalTile == nullptr) {
                        return false;
                    }
                    return hooks.getTileContinent(*capitalTile) != hooks.getTileContinent(*relTile);
                });
                return;

            case UniqueType::ConditionalAdjacentUnit: {
                const logic::civilization::Civilization* relCiv = state.relevantCiv();
                const logic::map::mapunit::MapUnit* relUnit = state.relevantUnit();
                const logic::map::tile::Tile* relTile = state.relevantTile();
                if (conditional.params.empty() || relCiv == nullptr || relUnit == nullptr ||
                    relTile == nullptr || !hooks.getTileNeighbors || !hooks.getTileUnits) {
                    result = false;
                    return;
                }
                for (const logic::map::tile::Tile* neighbor : hooks.getTileNeighbors(*relTile)) {
                    if (neighbor == nullptr) {
                        continue;
                    }
                    for (const logic::map::mapunit::MapUnit* unit : hooks.getTileUnits(*neighbor)) {
                        if (unit != nullptr && unit != relUnit &&
                            queryUnitCiv(hooks, *unit) == relCiv &&
                            queryUnitMatchesFilter(hooks, *unit, conditional.params[0])
                                .value_or(false)) {
                            result = true;
                            return;
                        }
                    }
                }
                result = false;
                return;
            }

            case UniqueType::ConditionalNeighborTiles: {
                const auto minCount = parseIntParam(conditional, 0);
                const auto maxCount = parseIntParam(conditional, 1);
                const logic::map::tile::Tile* relTile = state.relevantTile();
                if (conditional.params.size() < 3 || !minCount.has_value() ||
                    !maxCount.has_value() || relTile == nullptr || !hooks.getTileNeighbors) {
                    result = false;
                    return;
                }
                const logic::civilization::Civilization* relCiv = state.relevantCiv();
                int matchingNeighbors = 0;
                for (const logic::map::tile::Tile* neighbor : hooks.getTileNeighbors(*relTile)) {
                    if (neighbor != nullptr &&
                        queryTileMatchesFilter(hooks, *neighbor, conditional.params[2], relCiv)
                            .value_or(false)) {
                        ++matchingNeighbors;
                    }
                }
                result = matchingNeighbors >= *minCount && matchingNeighbors <= *maxCount;
                return;
            }

            case UniqueType::ConditionalOnWaterMaps:
                result = state.region != nullptr && hooks.getRegionContinentId &&
                         hooks.getRegionContinentId(*state.region) == -1;
                return;

            case UniqueType::ConditionalInRegionOfType:
                result = !conditional.params.empty() && state.region != nullptr &&
                         hooks.getRegionType &&
                         hooks.getRegionType(*state.region) == conditional.params[0];
                return;

            case UniqueType::ConditionalInRegionExceptOfType:
                if (conditional.params.empty()) {
                    result = false;
                    return;
                }
                if (state.region == nullptr) {
                    result = true;
                    return;
                }
                result = hooks.getRegionType &&
                         hooks.getRegionType(*state.region) != conditional.params[0];
                return;

            case UniqueType::ConditionalFirstCivToResearch:
                result = unique != nullptr &&
                         unique->sourceObjectType == UniqueTarget::Tech &&
                         unique->sourceObjectName.has_value() &&
                         checkOnGameInfo([&](const logic::GameInfo& gi) {
                             if (!hooks.isCivMajor || !hooks.civIsTechResearched) {
                                 return false;
                             }
                             const auto civs = queryGameInfoCivilizations(hooks, gi);
                             if (!civs.has_value()) {
                                 return false;
                             }
                             const logic::civilization::Civilization* relCiv = state.relevantCiv();
                             const std::string& techName = *unique->sourceObjectName;
                             for (const logic::civilization::Civilization* civ : *civs) {
                                 if (civ != nullptr && civ != relCiv && hooks.isCivMajor(*civ) &&
                                     hooks.civIsTechResearched(*civ, techName)) {
                                     return false;
                                 }
                             }
                             return true;
                         });
                return;

            case UniqueType::ConditionalFirstCivToAdopt:
                result = unique != nullptr &&
                         unique->sourceObjectType == UniqueTarget::Policy &&
                         unique->sourceObjectName.has_value() &&
                         checkOnGameInfo([&](const logic::GameInfo& gi) {
                             if (!hooks.isCivMajor || !hooks.civIsPolicyAdopted) {
                                 return false;
                             }
                             const auto civs = queryGameInfoCivilizations(hooks, gi);
                             if (!civs.has_value()) {
                                 return false;
                             }
                             const logic::civilization::Civilization* relCiv = state.relevantCiv();
                             const std::string& policyName = *unique->sourceObjectName;
                             for (const logic::civilization::Civilization* civ : *civs) {
                                 if (civ != nullptr && civ != relCiv && hooks.isCivMajor(*civ) &&
                                     hooks.civIsPolicyAdopted(*civ, policyName)) {
                                     return false;
                                 }
                             }
                             return true;
                         });
                return;

            case UniqueType::ConditionalCountableEqualTo:
                result = conditional.params.size() >= 2 &&
                         compareCountables2(conditional.params[0], conditional.params[1],
                                            [](int first, int second) { return first == second; });
                return;

            case UniqueType::ConditionalCountableDifferentThan:
                result = conditional.params.size() >= 2 &&
                         compareCountables2(conditional.params[0], conditional.params[1],
                                            [](int first, int second) { return first != second; });
                return;

            case UniqueType::ConditionalCountableMoreThan:
                result = conditional.params.size() >= 2 &&
                         compareCountables2(conditional.params[0], conditional.params[1],
                                            [](int first, int second) { return first > second; });
                return;

            case UniqueType::ConditionalCountableLessThan:
                result = conditional.params.size() >= 2 &&
                         compareCountables2(conditional.params[0], conditional.params[1],
                                            [](int first, int second) { return first < second; });
                return;

            case UniqueType::ConditionalCountableBetween:
                result = conditional.params.size() >= 3 &&
                         compareCountables3(conditional.params[0], conditional.params[1],
                                            conditional.params[2],
                                            [](int first, int second, int third) {
                                                return first >= second && first <= third;
                                            });
                return;

            case UniqueType::ConditionalWhenCarriedBy: {
                // Check if the unit is currently transported and carried by a matching filter.
                const logic::map::mapunit::MapUnit* relUnit = state.relevantUnit();
                if (conditional.params.empty() || relUnit == nullptr ||
                    !queryIsUnitTransported(hooks, *relUnit).value_or(false)) {
                    result = false;
                    return;
                }
                if (!hooks.getTileMilitaryUnit) {
                    result = false;
                    return;
                }
                const logic::map::tile::Tile* unitTile = queryUnitTile(hooks, *relUnit);
                if (unitTile == nullptr) {
                    result = false;
                    return;
                }
                const logic::map::mapunit::MapUnit* carrier = hooks.getTileMilitaryUnit(*unitTile);
                // Only true if: 1) carrier exists, 2) carrier is not the unit itself, 3) matches filter.
                result = carrier != nullptr && carrier != relUnit &&
                         queryUnitMatchesFilter(hooks, *carrier, conditional.params[0])
                             .value_or(false);
                return;
            }

            case UniqueType::ConditionalModEnabled:
                result = checkOnGameInfo([&](const logic::GameInfo& gi) {
                    if (conditional.params.empty() || !hooks.getGameInfoParameters) {
                        return false;
                    }
                    const metadata::GameParameters* params = hooks.getGameInfoParameters(gi);
                    if (params == nullptr) {
                        return false;
                    }
                    const std::string& filter = conditional.params[0];
                    for (const std::string& modName : params->mods) {
                        if (matchModName(hooks, modName, filter)) {
                            return true;
                        }
                    }
                    return matchModName(hooks, params->baseRuleset, filter);
                });
                return;

            case UniqueType::ConditionalModNotEnabled:
                result = checkOnGameInfo([&](const logic::GameInfo& gi) {
                    if (conditional.params.empty() || !hooks.getGameInfoParameters) {
                        return false;
                    }
                    const metadata::GameParameters* params = hooks.getGameInfoParameters(gi);
                    if (params == nullptr) {
                        return false;
                    }
                    const std::string& filter = conditional.params[0];
                    for (const std::string& modName : params->mods) {
                        if (matchModName(hooks, modName, filter)) {
                            return false;
                        }
                    }
                    return !matchModName(hooks, params->baseRuleset, filter);
                });
                return;

            case UniqueType::ConditionalInternationalProjectPlurality: {
                const logic::civilization::Civilization* civ = state.relevantCiv();
                if (civ == nullptr || unique == nullptr || !unique->sourceObjectName.has_value() ||
                    state.gameInfo == nullptr || !hooks.getGameInfoInternationalProject ||
                    !hooks.isProjectGreatestContributor) {
                    result = false;
                    return;
                }
                const InternationalProject* project =
                    hooks.getGameInfoInternationalProject(*state.gameInfo, *unique->sourceObjectName);
                if (project == nullptr) {
                    result = false;
                    return;
                }
                // Civ 5 gives first player priority if tied; Unciv grants bonus to all tied players.
                result = hooks.isProjectGreatestContributor(*project, *civ);
                return;
            }

            case UniqueType::ConditionalInternationalProjectContributionAbove: {
                const logic::civilization::Civilization* civ = state.relevantCiv();
                if (conditional.params.empty() || civ == nullptr || unique == nullptr ||
                    !unique->sourceObjectName.has_value() || state.gameInfo == nullptr ||
                    !hooks.getGameInfoInternationalProject || !hooks.projectHasContributionAbove) {
                    result = false;
                    return;
                }
                const InternationalProject* project =
                    hooks.getGameInfoInternationalProject(*state.gameInfo, *unique->sourceObjectName);
                const auto percentage =
                    CountablesUtil::getCountableAmount(conditional.params[0], state);
                if (project == nullptr || !percentage.has_value()) {
                    result = false;
                    return;
                }
                result = hooks.projectHasContributionAbove(*project, *civ, *percentage);
                return;
            }

            default:
                result = false;
                return;
        }
    };

    if (hooks.timeThis) {
        hooks.timeThis("Conditionals.conditionalApplies", evaluate);
    } else if (const auto uniqueHooks = Unique::getRuntimeHooks(); uniqueHooks.timeThis) {
        uniqueHooks.timeThis("Conditionals.conditionalApplies", evaluate);
    } else {
        evaluate();
    }

    return result;
}

} // namespace unciv::models::ruleset::unique
