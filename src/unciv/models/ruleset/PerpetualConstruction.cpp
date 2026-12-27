#include "unciv/models/ruleset/PerpetualConstruction.hpp"

#include <cmath>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::models::ruleset {

namespace {

// UTF-8 encoding of Fonts.turn (U+23F3 hourglass symbol).
constexpr const char* kTurnFontIconUtf8 = "\xE2\x8F\xB3";

// Default conversion rate matching CityStats.getStatConversionRate (1 / 4f).
constexpr float kDefaultStatConversionRate = 0.25f;

std::mutex& perpetualHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

PerpetualConstruction::RuntimeHooks& perpetualHooksSlot() {
    static PerpetualConstruction::RuntimeHooks hooks;
    return hooks;
}

PerpetualConstruction::RuntimeHooks currentPerpetualHooks() {
    std::lock_guard<std::mutex> lock(perpetualHooksMutex());
    return perpetualHooksSlot();
}

/**
 * Mirrors Kotlin/JVM `Float.roundToInt()`:
 * throws on NaN, saturates to INT_MIN / INT_MAX, and rounds half toward +infinity.
 */
int kotlinRoundToInt(float value) {
    if (std::isnan(value)) {
        throw std::invalid_argument("Cannot round NaN value");
    }
    if (value >= static_cast<float>(std::numeric_limits<int>::max())) {
        return std::numeric_limits<int>::max();
    }
    if (value <= static_cast<float>(std::numeric_limits<int>::min())) {
        return std::numeric_limits<int>::min();
    }
    return static_cast<int>(std::floor(value + 0.5f));
}

unique::GameContext resolvePerpetualCityState(const PerpetualConstruction::RuntimeHooks& hooks,
                                              const logic::city::City& city) {
    if (hooks.getCityState) {
        return hooks.getCityState(city);
    }
    const auto constructionHooks = IConstruction::getRuntimeHooks();
    if (constructionHooks.getCityState) {
        return constructionHooks.getCityState(city);
    }
    return unique::GameContext(const_cast<logic::city::City*>(&city));
}

} // namespace

// ============================================================================
// PerpetualConstruction
// ============================================================================

PerpetualConstruction::PerpetualConstruction(std::string constructionName,
                                             std::string constructionDescription)
    : description(std::move(constructionDescription)) {
    this->name = std::move(constructionName);
}

bool PerpetualConstruction::shouldBeDisplayed(
    const logic::city::CityConstructions& cityConstructions,
    const std::vector<std::string>& queue) const {
    (void)queue;
    return isBuildable(cityConstructions);
}

Counter<std::string> PerpetualConstruction::getStockpiledResourceRequirements(
    const unique::GameContext& state) const {
    (void)state;
    return Counter<std::string>::zero();
}

Counter<std::string> PerpetualConstruction::getResourceRequirementsPerTurn(
    const unique::GameContext* state) const {
    (void)state;
    return Counter<std::string>::zero();
}

gdx::OrderedSet<std::string> PerpetualConstruction::requiredResources(
    const unique::GameContext& state) const {
    (void)state;
    return {};
}

// ============================================================================
// PerpetualConstruction::StatConversion
// ============================================================================

PerpetualConstruction::StatConversion::StatConversion(stats::Stat targetStat)
    : PerpetualConstruction(
          stats::StatUtil::name(targetStat),
          "Convert production to [" + stats::StatUtil::name(targetStat) +
              "] at a rate of [rate] to 1"),
      stat(targetStat) {}

std::string PerpetualConstruction::StatConversion::getProductionTooltip(
    const logic::city::City& city,
    bool withIcon) const {
    const auto hooks = currentPerpetualHooks();
    const float currentProduction =
        hooks.getCityCurrentProduction ? hooks.getCityCurrentProduction(city) : 0.0f;
    const int conversionRate = getConversionRate(city);
    const int convertedPerTurn =
        kotlinRoundToInt(currentProduction / static_cast<float>(conversionRate));

    std::string tooltip = "\r\n";
    tooltip += std::to_string(convertedPerTurn);
    if (withIcon) {
        tooltip += stats::StatUtil::character(stat);
    }
    tooltip += '/';
    tooltip += kTurnFontIconUtf8;
    return tooltip;
}

int PerpetualConstruction::StatConversion::getConversionRate(const logic::city::City& city) const {
    const auto hooks = currentPerpetualHooks();
    const float rate = hooks.getCityStatConversionRate
                           ? hooks.getCityStatConversionRate(city, stat)
                           : kDefaultStatConversionRate;
    return kotlinRoundToInt(1.0f / rate);
}

bool PerpetualConstruction::StatConversion::isBuildable(
    const logic::city::CityConstructions& cityConstructions) const {
    const auto hooks = currentPerpetualHooks();
    const logic::city::City* city =
        hooks.getCityConstructionsCity ? hooks.getCityConstructionsCity(cityConstructions)
                                       : nullptr;
    if (city == nullptr) {
        return false;
    }

    if (stat == stats::Stat::Faith &&
        !(hooks.isCityReligionEnabled && hooks.isCityReligionEnabled(*city))) {
        return false;
    }

    if (!hooks.getCityCivMatchingUniques) {
        return false;
    }

    const unique::GameContext context = resolvePerpetualCityState(hooks, *city);
    const std::string& targetStatName = stats::StatUtil::name(stat);
    for (const unique::Unique* unique :
         hooks.getCityCivMatchingUniques(*city, unique::UniqueType::EnablesStatProduction,
                                         context)) {
        if (unique != nullptr && !unique->params.empty() && unique->params[0] == targetStatName) {
            return true;
        }
    }
    return false;
}

// ============================================================================
// Concrete PerpetualConstruction Singletons
// ============================================================================

PerpetualConstruction::ScienceType::ScienceType() : StatConversion(stats::Stat::Science) {}
PerpetualConstruction::GoldType::GoldType() : StatConversion(stats::Stat::Gold) {}
PerpetualConstruction::CultureType::CultureType() : StatConversion(stats::Stat::Culture) {}
PerpetualConstruction::FaithType::FaithType() : StatConversion(stats::Stat::Faith) {}
PerpetualConstruction::FoodType::FoodType() : StatConversion(stats::Stat::Food) {}

PerpetualConstruction::IdleType::IdleType()
    : PerpetualConstruction("Nothing", "The city will not produce anything.") {}

std::string PerpetualConstruction::IdleType::getProductionTooltip(const logic::city::City& city,
                                                                  bool withIcon) const {
    (void)city;
    (void)withIcon;
    return "";
}

bool PerpetualConstruction::IdleType::isBuildable(
    const logic::city::CityConstructions& cityConstructions) const {
    (void)cityConstructions;
    return true;
}

const PerpetualConstruction::ScienceType& PerpetualConstruction::science() {
    static const ScienceType kInstance;
    return kInstance;
}

const PerpetualConstruction::GoldType& PerpetualConstruction::gold() {
    static const GoldType kInstance;
    return kInstance;
}

const PerpetualConstruction::CultureType& PerpetualConstruction::culture() {
    static const CultureType kInstance;
    return kInstance;
}

const PerpetualConstruction::FaithType& PerpetualConstruction::faith() {
    static const FaithType kInstance;
    return kInstance;
}

const PerpetualConstruction::FoodType& PerpetualConstruction::food() {
    static const FoodType kInstance;
    return kInstance;
}

const PerpetualConstruction::IdleType& PerpetualConstruction::idle() {
    static const IdleType kInstance;
    return kInstance;
}

const PerpetualConstruction::ScienceType& PerpetualConstruction::Science =
    PerpetualConstruction::science();
const PerpetualConstruction::GoldType& PerpetualConstruction::Gold =
    PerpetualConstruction::gold();
const PerpetualConstruction::CultureType& PerpetualConstruction::Culture =
    PerpetualConstruction::culture();
const PerpetualConstruction::FaithType& PerpetualConstruction::Faith =
    PerpetualConstruction::faith();
const PerpetualConstruction::FoodType& PerpetualConstruction::Food =
    PerpetualConstruction::food();
const PerpetualConstruction::IdleType& PerpetualConstruction::Idle =
    PerpetualConstruction::idle();

const gdx::OrderedMap<std::string, const PerpetualConstruction*>&
PerpetualConstruction::perpetualConstructionsMap() {
    static const gdx::OrderedMap<std::string, const PerpetualConstruction*> kMap = {
        {science().name, &science()},
        {gold().name, &gold()},
        {culture().name, &culture()},
        {faith().name, &faith()},
        {food().name, &food()},
        {idle().name, &idle()}
    };
    return kMap;
}

const PerpetualConstruction* PerpetualConstruction::getByName(std::string_view constructionName) {
    const auto& map = perpetualConstructionsMap();
    const auto* ptr = map.getPtr(std::string(constructionName));
    return ptr != nullptr ? *ptr : nullptr;
}

bool PerpetualConstruction::isNamePerpetual(std::string_view constructionName) {
    return constructionName.empty() ||
           perpetualConstructionsMap().contains(std::string(constructionName));
}

void PerpetualConstruction::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(perpetualHooksMutex());
    perpetualHooksSlot() = std::move(hooks);
}

PerpetualConstruction::RuntimeHooks PerpetualConstruction::getRuntimeHooks() {
    return currentPerpetualHooks();
}

void PerpetualConstruction::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(perpetualHooksMutex());
    perpetualHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::models::ruleset
