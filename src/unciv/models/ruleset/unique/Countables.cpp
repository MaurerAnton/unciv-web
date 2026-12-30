#include "unciv/models/ruleset/unique/Countables.hpp"

#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/expressions/Expressions.hpp"
#include "unciv/models/ruleset/unique/expressions/Operator.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"

#include <charconv>
#include <cstdint>
#include <functional>
#include <mutex>
#include <ostream>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace unciv::models::ruleset::unique {

namespace {

// ============================================================================
// Thread-safe runtime hooks and caches
// ============================================================================

std::mutex& countablesHooksMutex() {
    static auto* mtx = new std::mutex();
    return *mtx;
}

CountablesUtil::RuntimeHooks& countablesHooksSlot() {
    static auto* hooks = new CountablesUtil::RuntimeHooks();
    return *hooks;
}

CountablesUtil::RuntimeHooks currentCountablesHooks() {
    std::lock_guard<std::mutex> lock(countablesHooksMutex());
    return countablesHooksSlot();
}

struct BuildingFilterCacheKey {
    const Ruleset* ruleset = nullptr;
    std::string filter;

    bool operator==(const BuildingFilterCacheKey& other) const noexcept {
        return ruleset == other.ruleset && filter == other.filter;
    }
};

struct BuildingFilterCacheKeyHash {
    std::size_t operator()(const BuildingFilterCacheKey& key) const noexcept {
        const std::size_t h1 = std::hash<const Ruleset*>{}(key.ruleset);
        const std::size_t h2 = std::hash<std::string>{}(key.filter);
        return h1 ^ (h2 + 0x9e3779b97f4a7c15ULL + (h1 << 6U) + (h1 >> 2U));
    }
};

struct CountablesCaches {
    std::mutex mutex;
    // Mirrors FilteredBuildings.@Cache filterToMatchingBuildingsCache (scoped per Ruleset*)
    std::unordered_map<BuildingFilterCacheKey, std::unordered_set<std::string>, BuildingFilterCacheKeyHash>
        filterToMatchingBuildingsCache;
    // Mirrors Countables.Companion.@Cache autocompleteCache
    std::unordered_map<const Ruleset*, gdx::OrderedSet<std::string>> autocompleteCache;
};

CountablesCaches& countablesCaches() {
    static auto* caches = new CountablesCaches();
    return *caches;
}

// ============================================================================
// Kotlin-exact integer parsing and index helpers
// ============================================================================

bool isAsciiDigit(char ch) noexcept {
    return ch >= '0' && ch <= '9';
}

/**
 * Exact 1:1 mirror of Kotlin/JVM `String.toIntOrNull()` (base 10, no whitespace trimming,
 * optional single '+' or '-', signed 32-bit integer range).
 */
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

std::size_t countableIndex(Countables countable) {
    const int raw = static_cast<int>(countable);
    if (raw < 0 || raw >= static_cast<int>(COUNTABLES_COUNT)) {
        throw std::invalid_argument("Invalid Countables enum value");
    }
    return static_cast<std::size_t>(raw);
}

void appendOrderedSet(gdx::OrderedSet<std::string>& dst, const gdx::OrderedSet<std::string>& src) {
    for (const std::string& item : src) {
        dst.insert(item);
    }
}

std::string buildDefaultExample(std::string_view templateText, bool hasNoPlaceholders) {
    if (hasNoPlaceholders) {
        return std::string(templateText);
    }
    const std::vector<std::string> placeholderNames =
        translations::getPlaceholderParameters(templateText);
    std::vector<std::string> examples;
    examples.reserve(placeholderNames.size());
    for (const std::string& paramName : placeholderNames) {
        if (const auto paramType = UniqueParameterTypeUtil::safeValueOf(paramName);
            paramType.has_value()) {
            examples.push_back(UniqueParameterTypeUtil::docExample(*paramType));
        }
    }
    return translations::fillPlaceholders(templateText, examples);
}

std::string buildDefaultDocHeader(std::string_view text, std::string_view shortDoc) {
    std::string header = "`" + std::string(text) + "`";
    if (!shortDoc.empty()) {
        header += " - ";
        header += shortDoc;
    }
    return header;
}

std::vector<std::string> buildExpressionDocumentationStrings() {
    std::vector<std::string> lines;
    lines.push_back(
        "Expressions support arbitrary math operations, and can include other countables, "
        "when surrounded by square brackets.");
    lines.push_back(
        "For example, since `Cities` is a countable, and `[Melee] units` is a countable, "
        "you can have something like: `([[Melee] units] + 1) / [Cities]` "
        "(the whitespace is optional but helps readability)");
    lines.push_back(
        "Since on translation, the brackets are removed, the expression will be displayed as "
        "`(Melee units + 1) / Cities`");

    std::vector<std::string> binarySymbols;
    const auto& binaryEntries = expressions::Operator::BinaryOperators::entries();
    binarySymbols.reserve(binaryEntries.size());
    for (const auto* entry : binaryEntries) {
        binarySymbols.push_back(entry->symbol());
    }
    lines.push_back("Supported operations between 2 values are: " +
                    gdx::str::join(binarySymbols, ", "));

    std::vector<std::string> unaryDescs;
    const auto& unaryEntries = expressions::Operator::UnaryOperators::entries();
    unaryDescs.reserve(unaryEntries.size());
    for (const auto* entry : unaryEntries) {
        unaryDescs.push_back(entry->symbol() + " (" + entry->description() + ")");
    }
    lines.push_back("Supported operations on 1 value are: " + gdx::str::join(unaryDescs, ", "));

    lines.push_back("Supported functions:");
    for (const auto* entry : expressions::Operator::Functions::entries()) {
        const expressions::IntRange range = entry->arityRange();
        std::vector<std::string> argPlaceholders(
            range.first > 0 ? static_cast<std::size_t>(range.first) : 0u, "expression");
        std::string functionParameters = gdx::str::join(argPlaceholders, ",");
        if (range.first != range.last) {
            functionParameters += ",...";
        }
        lines.push_back(" - `" + entry->symbol() + "(" + functionParameters + ")`");
    }

    return lines;
}

CountableMetadata makeMetadata(Countables countable,
                               std::string name,
                               std::string text,
                               std::string shortDocumentation = "",
                               std::vector<std::string> documentationStrings = {},
                               bool matchesWithRuleset = false,
                               std::optional<bool> noPlaceholdersOverride = std::nullopt,
                               std::optional<std::string> documentationHeaderOverride = std::nullopt,
                               std::optional<std::string> exampleOverride = std::nullopt,
                               std::optional<DeprecationAnnotation> deprecation = std::nullopt) {
    CountableMetadata meta;
    meta.countable = countable;
    meta.name = std::move(name);
    meta.text = std::move(text);
    meta.placeholderText = translations::getPlaceholderText(meta.text);
    meta.shortDocumentation = std::move(shortDocumentation);
    meta.matchesWithRuleset = matchesWithRuleset;
    meta.noPlaceholders = noPlaceholdersOverride.has_value()
                              ? *noPlaceholdersOverride
                              : (meta.text.find('[') == std::string::npos);
    meta.documentationHeader = documentationHeaderOverride.has_value()
                                   ? std::move(*documentationHeaderOverride)
                                   : buildDefaultDocHeader(meta.text, meta.shortDocumentation);
    meta.documentationStrings = std::move(documentationStrings);
    meta.example = exampleOverride.has_value()
                       ? std::move(*exampleOverride)
                       : buildDefaultExample(meta.text, meta.noPlaceholders);
    meta.deprecationAnnotation = std::move(deprecation);
    return meta;
}

const std::array<CountableMetadata, COUNTABLES_COUNT>& metadataTable() {
    static const std::array<CountableMetadata, COUNTABLES_COUNT> kTable = {
        makeMetadata(
            Countables::Integer,
            "Integer",
            "",
            "",
            {},
            false,
            std::nullopt,
            std::string("Integer constant - any positive or negative integer number"),
            std::string("123")),

        makeMetadata(
            Countables::Turns,
            "Turns",
            "turns",
            "Number of turns played",
            {"Always starts at zero irrespective of game speed or start era"}),

        makeMetadata(
            Countables::Year,
            "Year",
            "year",
            "The current year",
            {"Depends on game speed or start era, negative for years BC"}),

        makeMetadata(
            Countables::Cities,
            "Cities",
            "Cities",
            "The number of cities the relevant Civilization owns"),

        makeMetadata(
            Countables::Units,
            "Units",
            "Units",
            "The number of units the relevant Civilization owns"),

        makeMetadata(
            Countables::Stats,
            "Stats",
            "",
            "",
            {"Gets the stat *reserve*, not the amount per turn (can be city stats or "
             "civilization stats, depending on where the unique is used)"},
            false,
            std::nullopt,
            std::string("Stat name (" + CountablesUtil::niceJoinList(stats::StatUtil::names()) + ")"),
            std::string("Science")),

        makeMetadata(
            Countables::StatOrResourcePerTurn,
            "StatOrResourcePerTurn",
            "[stat/resource] Per Turn",
            "The amount of a stat or resource gained per turn",
            {"Gets the amount of a stat or resource the civilization gains per turn"},
            true,
            std::nullopt,
            std::string("Stat/Resource Per Turn"),
            std::string("[Culture] Per Turn")),

        makeMetadata(
            Countables::PolicyBranches,
            "PolicyBranches",
            "Completed Policy branches"),

        makeMetadata(
            Countables::FilteredCities,
            "FilteredCities",
            "[cityFilter] Cities"),

        makeMetadata(
            Countables::FilteredUnits,
            "FilteredUnits",
            "[mapUnitFilter] Units"),

        makeMetadata(
            Countables::Carried,
            "Carried",
            "Carried [mapUnitFilter] units",
            "The number of units being carried by this unit",
            {"Only counts transported units matching the filter. For use with 'when number of' "
             "conditionals."},
            false,
            std::nullopt,
            std::nullopt,
            std::string("Carried [Air] units")),

        makeMetadata(
            Countables::FilteredBuildings,
            "FilteredBuildings",
            "[buildingFilter] Buildings"),

        makeMetadata(
            Countables::FilteredBuildingsByCivs,
            "FilteredBuildingsByCivs",
            "[buildingFilter] Buildings by [civFilter] Civilizations"),

        makeMetadata(
            Countables::FilteredPopulation,
            "FilteredPopulation",
            "[populationFilter] in [cityFilter] Cities"),

        makeMetadata(
            Countables::FilteredCitiesByCivs,
            "FilteredCitiesByCivs",
            "[cityFilter] Cities of [civFilter] Civilizations"),

        makeMetadata(
            Countables::FilteredPolicies,
            "FilteredPolicies",
            "Adopted [policyFilter] Policies"),

        makeMetadata(
            Countables::FilteredPoliciesByCivs,
            "FilteredPoliciesByCivs",
            "Adopted [policyFilter] Policies by [civFilter] Civilizations"),

        makeMetadata(
            Countables::FilteredTechnologies,
            "FilteredTechnologies",
            "Researched [techFilter] Technologies",
            "",
            {"Counts researched matching technologies for the relevant Civilization",
             "Repeatable technologies, like Future Tech, are only counted once"}),

        makeMetadata(
            Countables::KnownCivs,
            "KnownCivs",
            "Known [civFilter] Civilizations",
            "The number of other civilizations the relevant Civilization has met",
            {"Counts only civilizations that are still alive, and never the civilization itself"}),

        makeMetadata(
            Countables::RemainingCivs,
            "RemainingCivs",
            "Remaining [civFilter] Civilizations"),

        makeMetadata(
            Countables::WorkedTilesCity,
            "WorkedTilesCity",
            "Worked [tileFilter] Tiles in this city"),

        makeMetadata(
            Countables::WorkedTiles,
            "WorkedTiles",
            "Worked [tileFilter] Tiles"),

        makeMetadata(
            Countables::OwnedTiles,
            "OwnedTiles",
            "Owned [tileFilter] Tiles"),

        makeMetadata(
            Countables::TileFilterTiles,
            "TileFilterTiles",
            "[tileFilter] Tiles",
            "",
            {},
            false,
            std::nullopt,
            std::nullopt,
            std::string("[Desert] Tiles")),

        makeMetadata(
            Countables::TileResources,
            "TileResources",
            "",
            "",
            {"Can be city stats or civilization stats, depending on where the unique is used",
             "For example: If a unique is placed on a building, then the retrieved resources "
             "will be of the city. If placed on a policy, they will be of the civilization.",
             "This can make a difference for e.g. local resources, which are counted per city."},
            true,
            std::nullopt,
            std::string("Resource name - From "
                        "[TileResources.json](Mod-file-structure/"
                        "3-Map-related-JSON-files.md#tileresourcesjson)"),
            std::string("Iron")),

        makeMetadata(
            Countables::TileResourcesByCivs,
            "TileResourcesByCivs",
            "[resourceFilter] resource of [civFilter] Civilizations"),

        makeMetadata(
            Countables::CityStates,
            "CityStates",
            "City-States",
            "counts all undefeated city-states",
            {},
            false,
            std::nullopt,
            std::nullopt,
            std::nullopt,
            DeprecationAnnotation{
                "because it was never actually supported",
                ReplaceWith{"Remaining [City-State] Civilizations", {}},
                DeprecationLevel::Error}),

        makeMetadata(
            Countables::EraNumber,
            "EraNumber",
            "Era number",
            "Number of the era the current player is in",
            {"Zero-based index of the Era in Eras.json."}),

        makeMetadata(
            Countables::GameSpeedModifier,
            "GameSpeedModifier",
            "Speed modifier for [stat]",
            "A game speed modifier for a specific Stat, as percentage",
            {"Chooses an appropriate field from the Speeds.json entry the player has chosen.",
             "It is returned multiplied by 100.",
             "Food and Happiness return the generic `modifier` field.",
             "Other fields like `goldGiftModifier` or `barbarianModifier` are not accessible "
             "with this Countable."}),

        makeMetadata(
            Countables::Expression,
            "Expression",
            "",
            "",
            buildExpressionDocumentationStrings(),
            true,
            false,
            std::string("Evaluate expressions!"),
            std::string("[Iron] + 2"))
    };
    return kTable;
}

const std::unordered_map<std::string, Countables>& nameToCountableMap() {
    static const std::unordered_map<std::string, Countables> kMap = [] {
        std::unordered_map<std::string, Countables> map;
        map.reserve(COUNTABLES_COUNT);
        for (const CountableMetadata& meta : metadataTable()) {
            map.emplace(meta.name, meta.countable);
        }
        return map;
    }();
    return kMap;
}

// ============================================================================
// Ruleset and game state fallback query helpers
// ============================================================================

bool queryRulesetHasTileResource(const CountablesUtil::RuntimeHooks& hooks,
                                 const Ruleset* ruleset,
                                 std::string_view resourceName) {
    if (ruleset == nullptr) {
        return false;
    }
    if (hooks.hasTileResource) {
        return hooks.hasTileResource(*ruleset, resourceName);
    }
    if (hooks.getTileResourceKeys) {
        return hooks.getTileResourceKeys(*ruleset).contains(std::string(resourceName));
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

gdx::OrderedSet<std::string> queryTileResourceKeys(const CountablesUtil::RuntimeHooks& hooks,
                                                   const Ruleset* ruleset) {
    if (ruleset == nullptr) {
        return {};
    }
    if (hooks.getTileResourceKeys) {
        return hooks.getTileResourceKeys(*ruleset);
    }
    const auto paramHooks = UniqueParameterTypeUtil::getRuntimeHooks();
    if (paramHooks.getTileResourceKeys) {
        return paramHooks.getTileResourceKeys(*ruleset);
    }
    return {};
}

gdx::OrderedSet<std::string> queryUnitTypeKeys(const CountablesUtil::RuntimeHooks& hooks,
                                               const Ruleset* ruleset) {
    if (ruleset == nullptr) {
        return {};
    }
    if (hooks.getUnitTypeKeys) {
        return hooks.getUnitTypeKeys(*ruleset);
    }
    const auto paramHooks = UniqueParameterTypeUtil::getRuntimeHooks();
    if (paramHooks.getUnitTypeKeys) {
        return paramHooks.getUnitTypeKeys(*ruleset);
    }
    return {};
}

gdx::OrderedSet<std::string> queryUnitKeys(const CountablesUtil::RuntimeHooks& hooks,
                                           const Ruleset* ruleset) {
    if (ruleset == nullptr) {
        return {};
    }
    if (hooks.getUnitKeys) {
        return hooks.getUnitKeys(*ruleset);
    }
    const auto paramHooks = UniqueParameterTypeUtil::getRuntimeHooks();
    if (paramHooks.getUnitKeys) {
        return paramHooks.getUnitKeys(*ruleset);
    }
    return {};
}

const logic::civilization::Civilization* queryCityCiv(const CountablesUtil::RuntimeHooks& hooks,
                                                      const logic::city::City* city) {
    if (city == nullptr) {
        return nullptr;
    }
    if (hooks.getCityCiv) {
        return hooks.getCityCiv(*city);
    }
    const auto ctxHooks = GameContext::getRuntimeHooks();
    if (ctxHooks.getCityCiv) {
        return ctxHooks.getCityCiv(city);
    }
    return nullptr;
}

const logic::map::tile::Tile* queryUnitTile(const CountablesUtil::RuntimeHooks& hooks,
                                            const logic::map::mapunit::MapUnit* unit) {
    if (unit == nullptr) {
        return nullptr;
    }
    if (hooks.getUnitTile) {
        return hooks.getUnitTile(*unit);
    }
    const auto ctxHooks = GameContext::getRuntimeHooks();
    if (ctxHooks.getUnitTile) {
        if (!ctxHooks.unitHasTile || ctxHooks.unitHasTile(unit)) {
            return ctxHooks.getUnitTile(unit);
        }
        return nullptr;
    }
    return nullptr;
}

std::optional<int> queryCityStatReserve(const CountablesUtil::RuntimeHooks& hooks,
                                        const logic::city::City* city,
                                        stats::Stat stat) {
    if (city == nullptr) {
        return std::nullopt;
    }
    if (hooks.getCityStatReserve) {
        return hooks.getCityStatReserve(*city, stat);
    }
    const auto ctxHooks = GameContext::getRuntimeHooks();
    if (ctxHooks.getCityStatReserve) {
        return ctxHooks.getCityStatReserve(city, stat);
    }
    return std::nullopt;
}

std::optional<int> queryCivStatReserve(const CountablesUtil::RuntimeHooks& hooks,
                                       const logic::civilization::Civilization* civ,
                                       stats::Stat stat) {
    if (civ == nullptr) {
        return std::nullopt;
    }
    if (hooks.getCivStatReserve) {
        return hooks.getCivStatReserve(*civ, stat);
    }
    const auto ctxHooks = GameContext::getRuntimeHooks();
    if (ctxHooks.getCivStatReserve) {
        return ctxHooks.getCivStatReserve(civ, stat);
    }
    return std::nullopt;
}

std::optional<int> queryCityAvailableResourceAmount(const CountablesUtil::RuntimeHooks& hooks,
                                                    const logic::city::City* city,
                                                    std::string_view resourceName) {
    if (city == nullptr) {
        return std::nullopt;
    }
    if (hooks.getCityAvailableResourceAmount) {
        return hooks.getCityAvailableResourceAmount(*city, resourceName);
    }
    const auto ctxHooks = GameContext::getRuntimeHooks();
    if (ctxHooks.getCityAvailableResourceAmount) {
        return ctxHooks.getCityAvailableResourceAmount(city, std::string(resourceName));
    }
    return std::nullopt;
}

std::optional<int> queryCivResourceAmount(const CountablesUtil::RuntimeHooks& hooks,
                                          const logic::civilization::Civilization* civ,
                                          std::string_view resourceName) {
    if (civ == nullptr) {
        return std::nullopt;
    }
    if (hooks.getCivResourceAmount) {
        return hooks.getCivResourceAmount(*civ, resourceName);
    }
    const auto ctxHooks = GameContext::getRuntimeHooks();
    if (ctxHooks.getCivResourceAmount) {
        return ctxHooks.getCivResourceAmount(civ, std::string(resourceName));
    }
    return std::nullopt;
}

const expressions::Expressions& expressionEngine() {
    static const expressions::Expressions engine;
    return engine;
}

UniqueParameterErrorSeverity convertExpressionSeverity(
    expressions::Expressions::ErrorSeverity severity) noexcept {
    switch (severity) {
        case expressions::Expressions::ErrorSeverity::PossibleFilteringUnique:
            return UniqueParameterErrorSeverity::PossibleFilteringUnique;
        case expressions::Expressions::ErrorSeverity::RulesetSpecific:
            return UniqueParameterErrorSeverity::RulesetSpecific;
        case expressions::Expressions::ErrorSeverity::RulesetInvariant:
            return UniqueParameterErrorSeverity::RulesetInvariant;
    }
    return UniqueParameterErrorSeverity::RulesetInvariant;
}

} // namespace

// ============================================================================
// Runtime hook & cache management
// ============================================================================

void CountablesUtil::setRuntimeHooks(RuntimeHooks hooks) {
    {
        std::lock_guard<std::mutex> lock(countablesHooksMutex());
        countablesHooksSlot() = std::move(hooks);
    }
    clearCaches();
}

CountablesUtil::RuntimeHooks CountablesUtil::getRuntimeHooks() {
    return currentCountablesHooks();
}

void CountablesUtil::resetRuntimeHooks() {
    {
        std::lock_guard<std::mutex> lock(countablesHooksMutex());
        countablesHooksSlot() = RuntimeHooks{};
    }
    clearCaches();
}

void CountablesUtil::clearCaches() {
    auto& caches = countablesCaches();
    std::lock_guard<std::mutex> lock(caches.mutex);
    caches.filterToMatchingBuildingsCache.clear();
    caches.autocompleteCache.clear();
}

void CountablesUtil::invalidateCacheForRuleset(const Ruleset* ruleset) {
    auto& caches = countablesCaches();
    std::lock_guard<std::mutex> lock(caches.mutex);
    caches.autocompleteCache.erase(ruleset);
    for (auto it = caches.filterToMatchingBuildingsCache.begin();
         it != caches.filterToMatchingBuildingsCache.end();) {
        if (it->first.ruleset == ruleset) {
            it = caches.filterToMatchingBuildingsCache.erase(it);
        } else {
            ++it;
        }
    }
}

expressions::CountableProvider CountablesUtil::makeExpressionCountableProvider() {
    expressions::CountableProvider provider;
    provider.getMatching = [](std::string_view paramText, const Ruleset* ruleset)
        -> std::optional<expressions::ResolvedCountable> {
        const auto matched = CountablesUtil::getMatching(paramText, ruleset);
        if (!matched.has_value()) {
            return std::nullopt;
        }
        const Countables countable = *matched;
        expressions::ResolvedCountable resolved;
        resolved.eval = [countable](std::string_view p,
                                    const GameContext* ctx) -> std::optional<int> {
            return CountablesUtil::eval(countable, p, ctx != nullptr ? *ctx : GameContext::emptyState());
        };
        return resolved;
    };
    provider.getRulesetFromContext = [](const GameContext* ctx) -> const Ruleset* {
        if (ctx == nullptr || ctx->gameInfo == nullptr) {
            return nullptr;
        }
        const auto hooks = currentCountablesHooks();
        return hooks.getGameInfoRuleset ? hooks.getGameInfoRuleset(*ctx->gameInfo) : nullptr;
    };
    return provider;
}

void CountablesUtil::registerExpressionCountableProvider() {
    expressions::setCountableProvider(makeExpressionCountableProvider());
}

void CountablesUtil::registerRuntimeIntegration() {
    registerExpressionCountableProvider();

    auto paramHooks = UniqueParameterTypeUtil::getRuntimeHooks();
    paramHooks.countableIsKnownValue = [](std::string_view paramText, const Ruleset& ruleset) {
        return CountablesUtil::isKnownValue(paramText, ruleset);
    };
    paramHooks.countableGetKnownValuesForAutocomplete = [](const Ruleset& ruleset) {
        return CountablesUtil::getKnownValuesForAutocomplete(ruleset);
    };
    paramHooks.countableGetErrorSeverity = [](std::string_view paramText, const Ruleset& ruleset) {
        return CountablesUtil::getErrorSeverity(paramText, ruleset);
    };
    UniqueParameterTypeUtil::setRuntimeHooks(std::move(paramHooks));

    auto uniqueHooks = Unique::getRuntimeHooks();
    uniqueHooks.getCountableAmount = [](std::string_view paramText, const GameContext& ctx) {
        return CountablesUtil::getCountableAmount(paramText, ctx);
    };
    Unique::setRuntimeHooks(std::move(uniqueHooks));
}

// ============================================================================
// Metadata accessors
// ============================================================================

const std::array<Countables, COUNTABLES_COUNT>& CountablesUtil::entries() {
    static constexpr std::array<Countables, COUNTABLES_COUNT> kEntries = {
        Countables::Integer,
        Countables::Turns,
        Countables::Year,
        Countables::Cities,
        Countables::Units,
        Countables::Stats,
        Countables::StatOrResourcePerTurn,
        Countables::PolicyBranches,
        Countables::FilteredCities,
        Countables::FilteredUnits,
        Countables::Carried,
        Countables::FilteredBuildings,
        Countables::FilteredBuildingsByCivs,
        Countables::FilteredPopulation,
        Countables::FilteredCitiesByCivs,
        Countables::FilteredPolicies,
        Countables::FilteredPoliciesByCivs,
        Countables::FilteredTechnologies,
        Countables::KnownCivs,
        Countables::RemainingCivs,
        Countables::WorkedTilesCity,
        Countables::WorkedTiles,
        Countables::OwnedTiles,
        Countables::TileFilterTiles,
        Countables::TileResources,
        Countables::TileResourcesByCivs,
        Countables::CityStates,
        Countables::EraNumber,
        Countables::GameSpeedModifier,
        Countables::Expression
    };
    return kEntries;
}

const std::array<Countables, COUNTABLES_COUNT>& CountablesUtil::values() {
    return entries();
}

const CountableMetadata& CountablesUtil::metadata(Countables countable) {
    return metadataTable()[countableIndex(countable)];
}

const std::string& CountablesUtil::name(Countables countable) {
    return metadata(countable).name;
}

const std::string& CountablesUtil::text(Countables countable) {
    return metadata(countable).text;
}

const std::string& CountablesUtil::placeholderText(Countables countable) {
    return metadata(countable).placeholderText;
}

const std::string& CountablesUtil::shortDocumentation(Countables countable) {
    return metadata(countable).shortDocumentation;
}

const std::string& CountablesUtil::documentationHeader(Countables countable) {
    return metadata(countable).documentationHeader;
}

const std::vector<std::string>& CountablesUtil::documentationStrings(Countables countable) {
    return metadata(countable).documentationStrings;
}

const std::string& CountablesUtil::example(Countables countable) {
    return metadata(countable).example;
}

bool CountablesUtil::matchesWithRuleset(Countables countable) {
    return metadata(countable).matchesWithRuleset;
}

bool CountablesUtil::noPlaceholders(Countables countable) {
    return metadata(countable).noPlaceholders;
}

const std::optional<DeprecationAnnotation>& CountablesUtil::getDeprecationAnnotation(
    Countables countable) {
    return metadata(countable).deprecationAnnotation;
}

bool CountablesUtil::isDeprecated(Countables countable) {
    return getDeprecationAnnotation(countable).has_value();
}

std::string CountablesUtil::niceJoinList(const std::vector<std::string>& list) {
    if (list.empty()) {
        return "";
    }
    std::string joined = gdx::str::join(list, "`, `", "`", "`");
    const std::size_t index = joined.rfind("`, `");
    if (index == std::string::npos) {
        return joined;
    }
    return joined.substr(0, index) + "` or `" + joined.substr(index + 4);
}

std::string CountablesUtil::niceJoinList(const gdx::OrderedSet<std::string>& list) {
    return niceJoinList(list.toVector());
}

// ============================================================================
// Matching
// ============================================================================

bool CountablesUtil::matches(Countables countable, std::string_view parameterText) {
    switch (countable) {
        case Countables::Integer:
            return parseKotlinIntOrNull(parameterText).has_value();

        case Countables::Stats:
            return stats::StatUtil::isStat(parameterText);

        case Countables::StatOrResourcePerTurn:
        case Countables::TileResources:
        case Countables::Expression:
            // These override matches(parameterText, ruleset) and set matchesWithRuleset = true.
            // Base matches(parameterText) behavior is preserved when called directly.
            break;

        default:
            break;
    }

    const CountableMetadata& meta = metadata(countable);
    if (meta.noPlaceholders) {
        return parameterText == meta.text;
    }
    return translations::equalsPlaceholderText(parameterText, meta.placeholderText);
}

bool CountablesUtil::matches(Countables countable,
                             std::string_view parameterText,
                             const Ruleset& ruleset) {
    return matches(countable, parameterText, &ruleset);
}

bool CountablesUtil::matches(Countables countable,
                             std::string_view parameterText,
                             const Ruleset* ruleset) {
    if (ruleset == nullptr) {
        return false;
    }

    switch (countable) {
        case Countables::StatOrResourcePerTurn: {
            if (parameterText.empty() || parameterText.front() != '[' ||
                !gdx::str::endsWith(parameterText, "] Per Turn")) {
                return false;
            }
            const auto params = translations::getPlaceholderParameters(parameterText);
            if (params.empty()) {
                return false;
            }
            const std::string& param = params.front();
            return stats::StatUtil::isStat(param) ||
                   matches(Countables::TileResources, param, *ruleset);
        }

        case Countables::TileResources: {
            const auto hooks = currentCountablesHooks();
            return queryRulesetHasTileResource(hooks, ruleset, parameterText);
        }

        case Countables::Expression: {
            const auto globalProvider = expressions::getCountableProvider();
            if (globalProvider.getMatching) {
                return expressionEngine().matches(parameterText, ruleset);
            }
            const auto fallbackProvider = makeExpressionCountableProvider();
            return expressionEngine().matches(parameterText, ruleset, fallbackProvider);
        }

        default:
            return false;
    }
}

// ============================================================================
// Evaluation
// ============================================================================

std::optional<int> CountablesUtil::eval(Countables countable,
                                        std::string_view parameterText,
                                        const GameContext& gameContext) {
    const auto hooks = currentCountablesHooks();

    switch (countable) {
        case Countables::Integer:
            return parseKotlinIntOrNull(parameterText);

        case Countables::Turns: {
            if (gameContext.gameInfo == nullptr) {
                return std::nullopt;
            }
            if (hooks.getGameInfoTurns) {
                return hooks.getGameInfoTurns(*gameContext.gameInfo);
            }
            const auto ctxHooks = GameContext::getRuntimeHooks();
            if (ctxHooks.getGameInfoTurns) {
                if (const auto turns = ctxHooks.getGameInfoTurns(gameContext.gameInfo);
                    turns.has_value()) {
                    return static_cast<int>(*turns);
                }
            }
            return std::nullopt;
        }

        case Countables::Year: {
            if (gameContext.gameInfo == nullptr || !hooks.getGameInfoYear) {
                return std::nullopt;
            }
            return hooks.getGameInfoYear(*gameContext.gameInfo, 0);
        }

        case Countables::Cities: {
            if (gameContext.civInfo == nullptr) {
                return std::nullopt;
            }
            if (hooks.getCivCityCount) {
                return hooks.getCivCityCount(*gameContext.civInfo);
            }
            if (hooks.getCivCities) {
                return static_cast<int>(hooks.getCivCities(*gameContext.civInfo).size());
            }
            return std::nullopt;
        }

        case Countables::Units: {
            if (gameContext.civInfo == nullptr) {
                return std::nullopt;
            }
            if (hooks.getCivUnitsSize) {
                return hooks.getCivUnitsSize(*gameContext.civInfo);
            }
            if (hooks.getCivUnits) {
                return static_cast<int>(hooks.getCivUnits(*gameContext.civInfo).size());
            }
            return std::nullopt;
        }

        case Countables::Stats: {
            const auto relevantStat = stats::StatUtil::safeValueOf(parameterText);
            if (!relevantStat.has_value()) {
                return std::nullopt;
            }
            if (gameContext.city != nullptr) {
                if (const auto cityReserve =
                        queryCityStatReserve(hooks, gameContext.city, *relevantStat);
                    cityReserve.has_value()) {
                    return cityReserve;
                }
            }
            return queryCivStatReserve(hooks, gameContext.civInfo, *relevantStat);
        }

        case Countables::StatOrResourcePerTurn: {
            const auto params = translations::getPlaceholderParameters(parameterText);
            if (params.empty()) {
                return std::nullopt;
            }
            const std::string& param = params.front();
            const logic::civilization::Civilization* civ = gameContext.civInfo;
            if (civ == nullptr) {
                return std::nullopt;
            }
            const logic::city::City* city = gameContext.city;

            const auto stat = stats::StatUtil::safeValueOf(param);
            if (stat.has_value()) {
                if (city != nullptr && stats::StatUtil::isCityWide(*stat)) {
                    if (!hooks.getCityCurrentStatPerTurn) {
                        return std::nullopt;
                    }
                    return static_cast<int>(hooks.getCityCurrentStatPerTurn(*city, *stat));
                }
                if (!hooks.getCivStatPerTurn) {
                    return std::nullopt;
                }
                return static_cast<int>(hooks.getCivStatPerTurn(*civ, *stat));
            }

            if (gameContext.gameInfo == nullptr || !hooks.getGameInfoRuleset) {
                return std::nullopt;
            }
            const Ruleset* ruleset = hooks.getGameInfoRuleset(*gameContext.gameInfo);
            if (!queryRulesetHasTileResource(hooks, ruleset, param)) {
                return std::nullopt;
            }
            if (city != nullptr) {
                if (!hooks.getCityResourceGeneratedPerTurn) {
                    return std::nullopt;
                }
                return hooks.getCityResourceGeneratedPerTurn(*city, param);
            }
            if (!hooks.getCivResourceSupplyAmount) {
                return std::nullopt;
            }
            return hooks.getCivResourceSupplyAmount(*civ, param);
        }

        case Countables::PolicyBranches: {
            if (gameContext.civInfo == nullptr || !hooks.getCivCompletedPolicyBranchesCount) {
                return std::nullopt;
            }
            return hooks.getCivCompletedPolicyBranchesCount(*gameContext.civInfo);
        }

        case Countables::FilteredCities: {
            const auto params = translations::getPlaceholderParameters(parameterText);
            if (params.empty() || gameContext.civInfo == nullptr || !hooks.getCivCities ||
                !hooks.cityMatchesFilter) {
                return std::nullopt;
            }
            const std::string& filter = params[0];
            const auto cities = hooks.getCivCities(*gameContext.civInfo);
            int count = 0;
            for (const logic::city::City* city : cities) {
                if (city != nullptr &&
                    hooks.cityMatchesFilter(*city, filter, gameContext.civInfo)) {
                    ++count;
                }
            }
            return count;
        }

        case Countables::FilteredUnits: {
            const auto params = translations::getPlaceholderParameters(parameterText);
            if (params.empty() || gameContext.civInfo == nullptr || !hooks.getCivUnits ||
                !hooks.unitMatchesFilter) {
                return std::nullopt;
            }
            const std::string& filter = params[0];
            const auto units = hooks.getCivUnits(*gameContext.civInfo);
            int count = 0;
            for (const logic::map::mapunit::MapUnit* unit : units) {
                if (unit != nullptr && hooks.unitMatchesFilter(*unit, filter)) {
                    ++count;
                }
            }
            return count;
        }

        case Countables::Carried: {
            const logic::map::mapunit::MapUnit* relUnit = gameContext.relevantUnit();
            if (relUnit == nullptr) {
                return std::nullopt;
            }
            const auto params = translations::getPlaceholderParameters(parameterText);
            if (params.empty() || !hooks.getTileAirUnits || !hooks.isUnitTransported ||
                !hooks.unitMatchesFilter) {
                return std::nullopt;
            }
            const logic::map::tile::Tile* tile = queryUnitTile(hooks, relUnit);
            if (tile == nullptr) {
                return std::nullopt;
            }
            const std::string& filter = params[0];
            const auto airUnits = hooks.getTileAirUnits(*tile);
            int count = 0;
            for (const logic::map::mapunit::MapUnit* airUnit : airUnits) {
                if (airUnit != nullptr && hooks.isUnitTransported(*airUnit) &&
                    hooks.unitMatchesFilter(*airUnit, filter)) {
                    ++count;
                }
            }
            return count;
        }

        case Countables::FilteredBuildings: {
            const auto params = translations::getPlaceholderParameters(parameterText);
            if (params.empty() || gameContext.civInfo == nullptr ||
                gameContext.gameInfo == nullptr || !hooks.getCivCities ||
                !hooks.getGameInfoRuleset) {
                return std::nullopt;
            }
            const Ruleset* ruleset = hooks.getGameInfoRuleset(*gameContext.gameInfo);
            if (ruleset == nullptr) {
                return std::nullopt;
            }
            const std::string& filter = params[0];

            // Pre-check the filter once per (ruleset, filter) and cache matching building names.
            std::unordered_set<std::string> matchingBuildings;
            bool foundInCache = false;
            {
                auto& caches = countablesCaches();
                std::lock_guard<std::mutex> lock(caches.mutex);
                const auto it =
                    caches.filterToMatchingBuildingsCache.find(BuildingFilterCacheKey{ruleset, filter});
                if (it != caches.filterToMatchingBuildingsCache.end()) {
                    matchingBuildings = it->second;
                    foundInCache = true;
                }
            }

            if (!foundInCache) {
                if (!hooks.getRulesetBuildings || !hooks.buildingMatchesFilter ||
                    !hooks.getBuildingName) {
                    return std::nullopt;
                }
                const auto buildings = hooks.getRulesetBuildings(*ruleset);
                for (const Building* building : buildings) {
                    if (building != nullptr &&
                        hooks.buildingMatchesFilter(*building, filter, nullptr)) {
                        matchingBuildings.insert(hooks.getBuildingName(*building));
                    }
                }
                auto& caches = countablesCaches();
                std::lock_guard<std::mutex> lock(caches.mutex);
                caches.filterToMatchingBuildingsCache.emplace(
                    BuildingFilterCacheKey{ruleset, filter}, matchingBuildings);
            }

            const auto cities = hooks.getCivCities(*gameContext.civInfo);
            int total = 0;
            for (const logic::city::City* city : cities) {
                if (city == nullptr) {
                    continue;
                }
                std::unordered_set<std::string> builtBuildings;
                if (hooks.getCityBuiltBuildingNames) {
                    builtBuildings = hooks.getCityBuiltBuildingNames(*city);
                } else if (hooks.getCityBuiltBuildings && hooks.getBuildingName) {
                    for (const Building* b : hooks.getCityBuiltBuildings(*city)) {
                        if (b != nullptr) {
                            builtBuildings.insert(hooks.getBuildingName(*b));
                        }
                    }
                } else {
                    return std::nullopt;
                }

                // Pure time optimization: intersecting the smaller set into the larger gives the same result.
                if (matchingBuildings.size() <= builtBuildings.size()) {
                    for (const std::string& name : matchingBuildings) {
                        if (builtBuildings.find(name) != builtBuildings.end()) {
                            ++total;
                        }
                    }
                } else {
                    for (const std::string& name : builtBuildings) {
                        if (matchingBuildings.find(name) != matchingBuildings.end()) {
                            ++total;
                        }
                    }
                }
            }
            return total;
        }

        case Countables::FilteredBuildingsByCivs: {
            const auto params = translations::getPlaceholderParameters(parameterText);
            if (params.size() < 2 || gameContext.gameInfo == nullptr ||
                !hooks.getGameInfoCivilizations || !hooks.isCivAlive || !hooks.civMatchesFilter ||
                !hooks.getCivCities || !hooks.getCityBuiltBuildings ||
                !hooks.buildingMatchesFilter) {
                return std::nullopt;
            }
            const std::string& buildingFilter = params[0];
            const std::string& civFilter = params[1];
            const auto civilizations = hooks.getGameInfoCivilizations(*gameContext.gameInfo);
            int total = 0;
            for (const logic::civilization::Civilization* civ : civilizations) {
                if (civ == nullptr || !hooks.isCivAlive(*civ) ||
                    !hooks.civMatchesFilter(*civ, civFilter, gameContext)) {
                    continue;
                }
                for (const logic::city::City* city : hooks.getCivCities(*civ)) {
                    if (city == nullptr) {
                        continue;
                    }
                    for (const Building* building : hooks.getCityBuiltBuildings(*city)) {
                        if (building != nullptr &&
                            hooks.buildingMatchesFilter(*building, buildingFilter, &gameContext)) {
                            ++total;
                        }
                    }
                }
            }
            return total;
        }

        case Countables::FilteredPopulation: {
            const auto params = translations::getPlaceholderParameters(parameterText);
            if (params.size() < 2 || !hooks.getCityPopulationFilterAmount) {
                return std::nullopt;
            }
            const std::string& populationFilter = params[0];
            const std::string& cityFilter = params[1];

            if (cityFilter == "in this city" && gameContext.city != nullptr) {
                return hooks.getCityPopulationFilterAmount(*gameContext.city, populationFilter);
            }
            if (gameContext.civInfo == nullptr || !hooks.getCivCities ||
                !hooks.cityMatchesFilter) {
                return std::nullopt;
            }
            int total = 0;
            for (const logic::city::City* city : hooks.getCivCities(*gameContext.civInfo)) {
                if (city != nullptr &&
                    hooks.cityMatchesFilter(*city, cityFilter, gameContext.civInfo)) {
                    total += hooks.getCityPopulationFilterAmount(*city, populationFilter);
                }
            }
            return total;
        }

        case Countables::FilteredCitiesByCivs: {
            const auto params = translations::getPlaceholderParameters(parameterText);
            if (params.size() < 2 || gameContext.gameInfo == nullptr ||
                !hooks.getGameInfoCivilizations || !hooks.isCivAlive || !hooks.civMatchesFilter ||
                !hooks.getCivCities || !hooks.cityMatchesFilter) {
                return std::nullopt;
            }
            const std::string& cityFilter = params[0];
            const std::string& civFilter = params[1];
            const auto civilizations = hooks.getGameInfoCivilizations(*gameContext.gameInfo);
            int total = 0;
            for (const logic::civilization::Civilization* civ : civilizations) {
                if (civ == nullptr || !hooks.isCivAlive(*civ) ||
                    !hooks.civMatchesFilter(*civ, civFilter, gameContext)) {
                    continue;
                }
                const logic::civilization::Civilization* viewingCiv =
                    gameContext.civInfo != nullptr ? gameContext.civInfo : civ;
                for (const logic::city::City* city : hooks.getCivCities(*civ)) {
                    if (city != nullptr && hooks.cityMatchesFilter(*city, cityFilter, viewingCiv)) {
                        ++total;
                    }
                }
            }
            return total;
        }

        case Countables::FilteredPolicies: {
            const auto params = translations::getPlaceholderParameters(parameterText);
            if (params.empty() || gameContext.civInfo == nullptr ||
                !hooks.getCivAdoptedPoliciesMatchingCount) {
                return std::nullopt;
            }
            return hooks.getCivAdoptedPoliciesMatchingCount(
                *gameContext.civInfo, params[0], gameContext);
        }

        case Countables::FilteredPoliciesByCivs: {
            const auto params = translations::getPlaceholderParameters(parameterText);
            if (params.size() < 2 || gameContext.gameInfo == nullptr ||
                !hooks.getGameInfoCivilizations || !hooks.isCivAlive || !hooks.civMatchesFilter ||
                !hooks.getCivAdoptedPoliciesMatchingCount) {
                return std::nullopt;
            }
            const std::string& policyFilter = params[0];
            const std::string& civFilter = params[1];
            const auto civilizations = hooks.getGameInfoCivilizations(*gameContext.gameInfo);
            int total = 0;
            for (const logic::civilization::Civilization* civ : civilizations) {
                if (civ == nullptr || !hooks.isCivAlive(*civ) ||
                    !hooks.civMatchesFilter(*civ, civFilter, gameContext)) {
                    continue;
                }
                total += hooks.getCivAdoptedPoliciesMatchingCount(*civ, policyFilter, gameContext);
            }
            return total;
        }

        case Countables::FilteredTechnologies: {
            const auto params = translations::getPlaceholderParameters(parameterText);
            if (params.empty() || gameContext.gameInfo == nullptr ||
                gameContext.civInfo == nullptr || !hooks.getGameInfoRuleset ||
                !hooks.getCivResearchedTechNames || !hooks.getRulesetTechnology ||
                !hooks.technologyMatchesFilter) {
                return std::nullopt;
            }
            const Ruleset* ruleset = hooks.getGameInfoRuleset(*gameContext.gameInfo);
            if (ruleset == nullptr) {
                return std::nullopt;
            }
            const std::string& filter = params[0];
            const auto researchedNames = hooks.getCivResearchedTechNames(*gameContext.civInfo);
            int count = 0;
            for (const std::string& techName : researchedNames) {
                const tech::Technology* tech = hooks.getRulesetTechnology(*ruleset, techName);
                if (tech != nullptr && hooks.technologyMatchesFilter(*tech, filter, &gameContext)) {
                    ++count;
                }
            }
            return count;
        }

        case Countables::KnownCivs: {
            const auto params = translations::getPlaceholderParameters(parameterText);
            if (params.empty() || gameContext.civInfo == nullptr || !hooks.getCivKnownCivs ||
                !hooks.civMatchesFilter) {
                return std::nullopt;
            }
            const std::string& filter = params[0];
            int count = 0;
            for (const logic::civilization::Civilization* knownCiv :
                 hooks.getCivKnownCivs(*gameContext.civInfo)) {
                if (knownCiv != nullptr && hooks.civMatchesFilter(*knownCiv, filter, gameContext)) {
                    ++count;
                }
            }
            return count;
        }

        case Countables::RemainingCivs: {
            const auto params = translations::getPlaceholderParameters(parameterText);
            if (params.empty() || gameContext.gameInfo == nullptr ||
                !hooks.getGameInfoCivilizations || !hooks.isCivAlive || !hooks.civMatchesFilter) {
                return std::nullopt;
            }
            const std::string& filter = params[0];
            int count = 0;
            for (const logic::civilization::Civilization* civ :
                 hooks.getGameInfoCivilizations(*gameContext.gameInfo)) {
                if (civ != nullptr && hooks.isCivAlive(*civ) &&
                    hooks.civMatchesFilter(*civ, filter, gameContext)) {
                    ++count;
                }
            }
            return count;
        }

        case Countables::WorkedTilesCity: {
            const auto params = translations::getPlaceholderParameters(parameterText);
            if (params.empty() || gameContext.city == nullptr || !hooks.getCityWorkedTiles ||
                !hooks.tileMatchesFilter) {
                return std::nullopt;
            }
            const std::string& filter = params[0];
            const logic::civilization::Civilization* cityCiv =
                queryCityCiv(hooks, gameContext.city);
            int count = 0;
            for (const logic::map::tile::Tile* tile : hooks.getCityWorkedTiles(*gameContext.city)) {
                if (tile != nullptr && hooks.tileMatchesFilter(*tile, filter, cityCiv)) {
                    ++count;
                }
            }
            return count;
        }

        case Countables::WorkedTiles: {
            const auto params = translations::getPlaceholderParameters(parameterText);
            if (params.empty() || gameContext.civInfo == nullptr || !hooks.getCivCities ||
                !hooks.getCityWorkedTiles || !hooks.tileMatchesFilter) {
                return std::nullopt;
            }
            const std::string& filter = params[0];
            int total = 0;
            for (const logic::city::City* city : hooks.getCivCities(*gameContext.civInfo)) {
                if (city == nullptr) {
                    continue;
                }
                for (const logic::map::tile::Tile* tile : hooks.getCityWorkedTiles(*city)) {
                    if (tile != nullptr &&
                        hooks.tileMatchesFilter(*tile, filter, gameContext.civInfo)) {
                        ++total;
                    }
                }
            }
            return total;
        }

        case Countables::OwnedTiles: {
            const auto params = translations::getPlaceholderParameters(parameterText);
            if (params.empty() || gameContext.civInfo == nullptr || !hooks.getCivCities ||
                !hooks.getCityTiles || !hooks.tileMatchesFilter) {
                return std::nullopt;
            }
            const std::string& filter = params[0];
            int total = 0;
            for (const logic::city::City* city : hooks.getCivCities(*gameContext.civInfo)) {
                if (city == nullptr) {
                    continue;
                }
                for (const logic::map::tile::Tile* tile : hooks.getCityTiles(*city)) {
                    if (tile != nullptr && hooks.tileMatchesFilter(*tile, filter, nullptr)) {
                        ++total;
                    }
                }
            }
            return total;
        }

        case Countables::TileFilterTiles: {
            const auto params = translations::getPlaceholderParameters(parameterText);
            if (params.empty() || gameContext.gameInfo == nullptr || !hooks.getGameInfoTileList ||
                !hooks.tileMatchesFilter) {
                return std::nullopt;
            }
            const std::string& filter = params[0];
            int count = 0;
            for (const logic::map::tile::Tile* tile :
                 hooks.getGameInfoTileList(*gameContext.gameInfo)) {
                if (tile != nullptr &&
                    hooks.tileMatchesFilter(*tile, filter, gameContext.civInfo)) {
                    ++count;
                }
            }
            return count;
        }

        case Countables::TileResources: {
            if (gameContext.gameInfo == nullptr || !hooks.getGameInfoRuleset) {
                return std::nullopt;
            }
            const Ruleset* ruleset = hooks.getGameInfoRuleset(*gameContext.gameInfo);
            if (!queryRulesetHasTileResource(hooks, ruleset, parameterText)) {
                return std::nullopt;
            }
            if (gameContext.city != nullptr) {
                if (const auto cityAmt =
                        queryCityAvailableResourceAmount(hooks, gameContext.city, parameterText);
                    cityAmt.has_value()) {
                    return cityAmt;
                }
            }
            return queryCivResourceAmount(hooks, gameContext.civInfo, parameterText);
        }

        case Countables::TileResourcesByCivs: {
            const auto params = translations::getPlaceholderParameters(parameterText);
            if (params.size() < 2 || gameContext.gameInfo == nullptr ||
                !hooks.getGameInfoCivilizations || !hooks.getGameInfoRuleset || !hooks.isCivAlive ||
                !hooks.civMatchesFilter || !hooks.getRulesetTileResources ||
                !hooks.tileResourceMatchesFilter || !hooks.getTileResourceName) {
                return std::nullopt;
            }
            const std::string& resourceFilter = params[0];
            const std::string& civFilter = params[1];
            const Ruleset* ruleset = hooks.getGameInfoRuleset(*gameContext.gameInfo);
            if (ruleset == nullptr) {
                return std::nullopt;
            }

            std::vector<const logic::civilization::Civilization*> relevantCivs;
            for (const logic::civilization::Civilization* civ :
                 hooks.getGameInfoCivilizations(*gameContext.gameInfo)) {
                if (civ != nullptr && hooks.isCivAlive(*civ) &&
                    hooks.civMatchesFilter(*civ, civFilter, gameContext)) {
                    relevantCivs.push_back(civ);
                }
            }

            int total = 0;
            for (const tile::TileResource* resource : hooks.getRulesetTileResources(*ruleset)) {
                if (resource == nullptr ||
                    !hooks.tileResourceMatchesFilter(*resource, resourceFilter, &gameContext)) {
                    continue;
                }
                const std::string resourceName = hooks.getTileResourceName(*resource);
                for (const logic::civilization::Civilization* civ : relevantCivs) {
                    total += queryCivResourceAmount(hooks, civ, resourceName).value_or(0);
                }
            }
            return total;
        }

        case Countables::CityStates: {
            if (gameContext.gameInfo == nullptr || !hooks.getGameInfoCivilizations ||
                !hooks.isCivAlive || !hooks.isCivCityState) {
                return std::nullopt;
            }
            int count = 0;
            for (const logic::civilization::Civilization* civ :
                 hooks.getGameInfoCivilizations(*gameContext.gameInfo)) {
                if (civ != nullptr && hooks.isCivAlive(*civ) && hooks.isCivCityState(*civ)) {
                    ++count;
                }
            }
            return count;
        }

        case Countables::EraNumber: {
            if (gameContext.civInfo == nullptr || !hooks.getCivEraNumber) {
                return std::nullopt;
            }
            return hooks.getCivEraNumber(*gameContext.civInfo);
        }

        case Countables::GameSpeedModifier: {
            const auto params = translations::getPlaceholderParameters(parameterText);
            if (params.empty()) {
                return std::nullopt;
            }
            const auto stat = stats::StatUtil::safeValueOf(params[0]);
            if (!stat.has_value() || gameContext.gameInfo == nullptr ||
                !hooks.getGameInfoSpeedModifiers) {
                return std::nullopt;
            }
            const auto speed = hooks.getGameInfoSpeedModifiers(*gameContext.gameInfo);
            if (!speed.has_value()) {
                return std::nullopt;
            }
            float modifier = speed->modifier;
            switch (*stat) {
                case stats::Stat::Gold:
                    modifier = speed->goldCostModifier;
                    break;
                case stats::Stat::Production:
                    modifier = speed->productionCostModifier;
                    break;
                case stats::Stat::Food:
                    modifier = speed->modifier;
                    break;
                case stats::Stat::Science:
                    modifier = speed->scienceCostModifier;
                    break;
                case stats::Stat::Culture:
                    modifier = speed->cultureCostModifier;
                    break;
                case stats::Stat::Happiness:
                    modifier = speed->modifier;
                    break;
                case stats::Stat::Faith:
                    modifier = speed->faithCostModifier;
                    break;
            }
            return static_cast<int>(modifier * 100.0f);
        }

        case Countables::Expression: {
            const auto globalProvider = expressions::getCountableProvider();
            if (globalProvider.getMatching) {
                return expressionEngine().eval(parameterText, gameContext);
            }
            const auto fallbackProvider = makeExpressionCountableProvider();
            return expressionEngine().eval(parameterText, gameContext, fallbackProvider);
        }
    }

    return std::nullopt;
}

// ============================================================================
// Validation (getErrorSeverity)
// ============================================================================

std::optional<UniqueParameterErrorSeverity> CountablesUtil::getTranslatedErrorSeverity(
    UniqueParameterType parameterType,
    std::string_view parameterText,
    const Ruleset& ruleset) {
    return getTranslatedErrorSeverity(parameterType, parameterText, &ruleset);
}

std::optional<UniqueParameterErrorSeverity> CountablesUtil::getTranslatedErrorSeverity(
    UniqueParameterType parameterType,
    std::string_view parameterText,
    const Ruleset* ruleset) {
    const auto params = translations::getPlaceholderParameters(parameterText);
    if (params.empty()) {
        return UniqueParameterErrorSeverity::RulesetInvariant;
    }
    return UniqueParameterTypeUtil::getErrorSeverity(parameterType, params.front(), ruleset);
}

std::optional<UniqueParameterErrorSeverity> CountablesUtil::getErrorSeverity(
    Countables countable,
    std::string_view parameterText,
    const Ruleset& ruleset) {
    return getErrorSeverity(countable, parameterText, &ruleset);
}

std::optional<UniqueParameterErrorSeverity> CountablesUtil::getErrorSeverity(
    Countables countable,
    std::string_view parameterText,
    const Ruleset* ruleset) {
    auto twoParamSeverity = [&](UniqueParameterType firstType, UniqueParameterType secondType)
        -> std::optional<UniqueParameterErrorSeverity> {
        const auto params = translations::getPlaceholderParameters(parameterText);
        if (params.size() < 2) {
            return UniqueParameterErrorSeverity::RulesetInvariant;
        }
        if (const auto firstErr =
                UniqueParameterTypeUtil::getErrorSeverity(firstType, params[0], ruleset);
            firstErr.has_value()) {
            return firstErr;
        }
        return UniqueParameterTypeUtil::getErrorSeverity(secondType, params[1], ruleset);
    };

    switch (countable) {
        case Countables::StatOrResourcePerTurn: {
            const auto params = translations::getPlaceholderParameters(parameterText);
            if (params.empty()) {
                return UniqueParameterErrorSeverity::RulesetInvariant;
            }
            if (stats::StatUtil::isStat(params.front())) {
                return getTranslatedErrorSeverity(
                    UniqueParameterType::StatName, parameterText, ruleset);
            }
            return getTranslatedErrorSeverity(UniqueParameterType::Resource, parameterText, ruleset);
        }

        case Countables::FilteredCities:
            return getTranslatedErrorSeverity(
                UniqueParameterType::CityFilter, parameterText, ruleset);

        case Countables::FilteredUnits:
        case Countables::Carried:
            return getTranslatedErrorSeverity(
                UniqueParameterType::MapUnitFilter, parameterText, ruleset);

        case Countables::FilteredBuildings:
            return getTranslatedErrorSeverity(
                UniqueParameterType::BuildingFilter, parameterText, ruleset);

        case Countables::FilteredBuildingsByCivs:
            return twoParamSeverity(
                UniqueParameterType::BuildingFilter, UniqueParameterType::CivFilter);

        case Countables::FilteredPopulation:
            return twoParamSeverity(
                UniqueParameterType::PopulationFilter, UniqueParameterType::CityFilter);

        case Countables::FilteredCitiesByCivs:
            return twoParamSeverity(
                UniqueParameterType::CityFilter, UniqueParameterType::CivFilter);

        case Countables::FilteredPolicies:
            return getTranslatedErrorSeverity(
                UniqueParameterType::PolicyFilter, parameterText, ruleset);

        case Countables::FilteredPoliciesByCivs:
            return twoParamSeverity(
                UniqueParameterType::PolicyFilter, UniqueParameterType::CivFilter);

        case Countables::FilteredTechnologies:
            return getTranslatedErrorSeverity(
                UniqueParameterType::TechFilter, parameterText, ruleset);

        case Countables::KnownCivs:
        case Countables::RemainingCivs:
            return getTranslatedErrorSeverity(
                UniqueParameterType::CivFilter, parameterText, ruleset);

        case Countables::WorkedTilesCity:
        case Countables::WorkedTiles:
        case Countables::OwnedTiles:
        case Countables::TileFilterTiles:
            return getTranslatedErrorSeverity(
                UniqueParameterType::TileFilter, parameterText, ruleset);

        case Countables::TileResourcesByCivs:
            return twoParamSeverity(
                UniqueParameterType::ResourceFilter, UniqueParameterType::CivFilter);

        case Countables::GameSpeedModifier: {
            const auto params = translations::getPlaceholderParameters(parameterText);
            if (!params.empty() && stats::StatUtil::isStat(params[0])) {
                return std::nullopt;
            }
            return UniqueParameterErrorSeverity::RulesetInvariant;
        }

        case Countables::Expression: {
            const auto globalProvider = expressions::getCountableProvider();
            std::optional<expressions::Expressions::ErrorSeverity> err;
            if (globalProvider.getMatching) {
                err = expressionEngine().getErrorSeverity(parameterText, ruleset);
            } else {
                const auto fallbackProvider = makeExpressionCountableProvider();
                err = expressionEngine().getErrorSeverity(parameterText, ruleset, fallbackProvider);
            }
            if (!err.has_value()) {
                return std::nullopt;
            }
            return convertExpressionSeverity(*err);
        }

        default:
            // Countables without parameters rely on matches() having validated enough.
            return std::nullopt;
    }
}

// ============================================================================
// Autocomplete
// ============================================================================

gdx::OrderedSet<std::string> CountablesUtil::getKnownValuesForAutocomplete(
    Countables countable,
    const Ruleset& ruleset) {
    return getKnownValuesForAutocomplete(countable, &ruleset);
}

gdx::OrderedSet<std::string> CountablesUtil::getKnownValuesForAutocomplete(
    Countables countable,
    const Ruleset* ruleset) {
    const auto hooks = currentCountablesHooks();
    const CountableMetadata& meta = metadata(countable);

    switch (countable) {
        case Countables::Integer:
        case Countables::FilteredBuildings:
        case Countables::FilteredBuildingsByCivs:
        case Countables::FilteredPopulation:
        case Countables::FilteredCitiesByCivs:
        case Countables::FilteredPoliciesByCivs:
        case Countables::WorkedTilesCity:
        case Countables::WorkedTiles:
        case Countables::OwnedTiles:
        case Countables::TileFilterTiles:
        case Countables::TileResourcesByCivs:
        case Countables::Expression:
            return {};

        case Countables::Stats:
            return stats::StatUtil::names();

        case Countables::StatOrResourcePerTurn: {
            gdx::OrderedSet<std::string> out;
            for (const std::string& statName :
                 UniqueParameterTypeUtil::getKnownValuesForAutocomplete(
                     UniqueParameterType::StatName, ruleset)) {
                out.insert(translations::fillPlaceholders(meta.text, statName));
            }
            auto resourceNames = UniqueParameterTypeUtil::getKnownValuesForAutocomplete(
                UniqueParameterType::Resource, ruleset);
            if (resourceNames.empty()) {
                resourceNames = queryTileResourceKeys(hooks, ruleset);
            }
            for (const std::string& resName : resourceNames) {
                out.insert(translations::fillPlaceholders(meta.text, resName));
            }
            return out;
        }

        case Countables::FilteredUnits: {
            gdx::OrderedSet<std::string> out;
            for (const std::string& unitType : queryUnitTypeKeys(hooks, ruleset)) {
                out.insert("[" + unitType + "] Units");
            }
            for (const std::string& unitName : queryUnitKeys(hooks, ruleset)) {
                out.insert("[" + unitName + "] Units");
            }
            return out;
        }

        case Countables::Carried: {
            gdx::OrderedSet<std::string> out;
            for (const std::string& unitType : queryUnitTypeKeys(hooks, ruleset)) {
                out.insert("Carried [" + unitType + "] units");
            }
            for (const std::string& unitName : queryUnitKeys(hooks, ruleset)) {
                out.insert("Carried [" + unitName + "] units");
            }
            return out;
        }

        case Countables::FilteredPolicies: {
            gdx::OrderedSet<std::string> out;
            for (const std::string& filter :
                 UniqueParameterTypeUtil::getKnownValuesForAutocomplete(
                     UniqueParameterType::PolicyFilter, ruleset)) {
                out.insert(translations::fillPlaceholders(meta.text, filter));
            }
            return out;
        }

        case Countables::FilteredTechnologies: {
            gdx::OrderedSet<std::string> out;
            for (const std::string& filter :
                 UniqueParameterTypeUtil::getKnownValuesForAutocomplete(
                     UniqueParameterType::TechFilter, ruleset)) {
                out.insert(translations::fillPlaceholders(meta.text, filter));
            }
            return out;
        }

        case Countables::KnownCivs:
        case Countables::RemainingCivs: {
            gdx::OrderedSet<std::string> out;
            for (const std::string& filter :
                 UniqueParameterTypeUtil::getKnownValuesForAutocomplete(
                     UniqueParameterType::CivFilter, ruleset)) {
                out.insert(translations::fillPlaceholders(meta.text, filter));
            }
            return out;
        }

        case Countables::TileResources:
            return queryTileResourceKeys(hooks, ruleset);

        case Countables::GameSpeedModifier: {
            gdx::OrderedSet<std::string> out;
            for (const stats::Stat stat : stats::StatUtil::entries()) {
                out.insert(
                    translations::fillPlaceholders(meta.placeholderText, stats::StatUtil::name(stat)));
            }
            return out;
        }

        default: {
            gdx::OrderedSet<std::string> out;
            out.insert(meta.text);
            return out;
        }
    }
}

// ============================================================================
// Companion methods
// ============================================================================

std::optional<Countables> CountablesUtil::getMatching(std::string_view parameterText,
                                                      const Ruleset* ruleset) {
    for (const Countables countable : entries()) {
        if (matchesWithRuleset(countable)) {
            if (ruleset != nullptr && matches(countable, parameterText, *ruleset)) {
                return countable;
            }
        } else {
            if (matches(countable, parameterText)) {
                return countable;
            }
        }
    }
    return std::nullopt;
}

std::optional<Countables> CountablesUtil::getMatching(std::string_view parameterText,
                                                      const Ruleset& ruleset) {
    return getMatching(parameterText, &ruleset);
}

std::optional<int> CountablesUtil::getCountableAmount(std::string_view parameterText,
                                                      const GameContext& gameContext) {
    const auto hooks = currentCountablesHooks();
    const Ruleset* ruleset = (gameContext.gameInfo != nullptr && hooks.getGameInfoRuleset)
                                 ? hooks.getGameInfoRuleset(*gameContext.gameInfo)
                                 : nullptr;
    const auto countable = getMatching(parameterText, ruleset);
    if (!countable.has_value()) {
        return std::nullopt;
    }
    return eval(*countable, parameterText, gameContext);
}

bool CountablesUtil::isKnownValue(std::string_view parameterText, const Ruleset& ruleset) {
    return getMatching(parameterText, &ruleset).has_value();
}

bool CountablesUtil::isKnownValue(std::string_view parameterText, const Ruleset* ruleset) {
    return getMatching(parameterText, ruleset).has_value();
}

gdx::OrderedSet<std::string> CountablesUtil::getKnownValuesForAutocomplete(const Ruleset& ruleset) {
    return getKnownValuesForAutocomplete(&ruleset);
}

gdx::OrderedSet<std::string> CountablesUtil::getKnownValuesForAutocomplete(const Ruleset* ruleset) {
    if (ruleset != nullptr) {
        auto& caches = countablesCaches();
        std::lock_guard<std::mutex> lock(caches.mutex);
        const auto it = caches.autocompleteCache.find(ruleset);
        if (it != caches.autocompleteCache.end()) {
            return it->second;
        }
    }

    gdx::OrderedSet<std::string> combined;
    for (const Countables countable : entries()) {
        appendOrderedSet(combined, getKnownValuesForAutocomplete(countable, ruleset));
    }

    if (ruleset != nullptr) {
        auto& caches = countablesCaches();
        std::lock_guard<std::mutex> lock(caches.mutex);
        const auto [it, inserted] = caches.autocompleteCache.try_emplace(ruleset, combined);
        (void)inserted;
        return it->second;
    }

    return combined;
}

std::optional<UniqueParameterErrorSeverity> CountablesUtil::getErrorSeverity(
    std::string_view parameterText,
    const Ruleset& ruleset) {
    return getErrorSeverity(parameterText, &ruleset);
}

std::optional<UniqueParameterErrorSeverity> CountablesUtil::getErrorSeverity(
    std::string_view parameterText,
    const Ruleset* ruleset) {
    const auto countable = getMatching(parameterText, ruleset);
    if (!countable.has_value()) {
        return UniqueParameterErrorSeverity::RulesetSpecific;
    }
    return getErrorSeverity(*countable, parameterText, ruleset);
}

// ============================================================================
// Enum lookup and JSON serialization
// ============================================================================

Countables CountablesUtil::valueOf(std::string_view enumName) {
    const auto found = safeValueOf(enumName);
    if (!found.has_value()) {
        throw std::invalid_argument("Unknown Countables enum constant: " + std::string(enumName));
    }
    return *found;
}

std::optional<Countables> CountablesUtil::safeValueOf(std::string_view enumName) {
    const auto& map = nameToCountableMap();
    const auto it = map.find(std::string(enumName));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool CountablesUtil::isValid(std::string_view enumName) {
    return safeValueOf(enumName).has_value();
}

const gdx::OrderedSet<std::string>& CountablesUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = [] {
        gdx::OrderedSet<std::string> set;
        for (const CountableMetadata& meta : metadataTable()) {
            set.insert(meta.name);
        }
        return set;
    }();
    return kNames;
}

nlohmann::json CountablesUtil::toJson(Countables countable) {
    return nlohmann::json(name(countable));
}

Countables CountablesUtil::fromJson(const nlohmann::json& j) {
    if (j.is_string()) {
        return valueOf(j.get<std::string>());
    }
    if (j.is_number_integer()) {
        const int raw = j.get<int>();
        if (raw >= 0 && raw < static_cast<int>(COUNTABLES_COUNT)) {
            return static_cast<Countables>(raw);
        }
    }
    throw std::invalid_argument("Invalid JSON representation for Countables");
}

// ============================================================================
// Free helpers & ADL hooks
// ============================================================================

const CountableMetadata& countableMetadata(Countables countable) {
    return CountablesUtil::metadata(countable);
}

const std::string& countableName(Countables countable) {
    return CountablesUtil::name(countable);
}

const std::string& countableText(Countables countable) {
    return CountablesUtil::text(countable);
}

const std::string& countablePlaceholderText(Countables countable) {
    return CountablesUtil::placeholderText(countable);
}

const std::string& countableDocumentationHeader(Countables countable) {
    return CountablesUtil::documentationHeader(countable);
}

const std::vector<std::string>& countableDocumentationStrings(Countables countable) {
    return CountablesUtil::documentationStrings(countable);
}

const std::string& countableExample(Countables countable) {
    return CountablesUtil::example(countable);
}

bool countableMatchesWithRuleset(Countables countable) {
    return CountablesUtil::matchesWithRuleset(countable);
}

bool countableNoPlaceholders(Countables countable) {
    return CountablesUtil::noPlaceholders(countable);
}

const std::optional<DeprecationAnnotation>& getDeprecationAnnotation(Countables countable) {
    return CountablesUtil::getDeprecationAnnotation(countable);
}

Countables countableValueOf(std::string_view enumName) {
    return CountablesUtil::valueOf(enumName);
}

std::optional<Countables> countableSafeValueOf(std::string_view enumName) {
    return CountablesUtil::safeValueOf(enumName);
}

std::string toString(Countables countable) {
    return CountablesUtil::name(countable);
}

std::ostream& operator<<(std::ostream& os, Countables countable) {
    return os << CountablesUtil::name(countable);
}

void to_json(nlohmann::json& j, Countables countable) {
    j = CountablesUtil::toJson(countable);
}

void from_json(const nlohmann::json& j, Countables& countable) {
    countable = CountablesUtil::fromJson(j);
}

} // namespace unciv::models::ruleset::unique
