#include "unciv/models/ruleset/unit/BaseUnit.hpp"

#include "unciv/models/metadata/GameParameters.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unit/Promotion.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <limits>
#include <mutex>
#include <regex>
#include <stdexcept>
#include <utility>

namespace unciv::models::ruleset::unit {

namespace {

// UTF-8 icon glyphs matching com.unciv.ui.components.fonts.Fonts
constexpr const char* kFontTurn = "\xE2\x8F\xB3";           // U+23F3
constexpr const char* kFontStrength = "\xE2\x80\xA0";       // U+2020
constexpr const char* kFontRangedStrength = "\xE2\x80\xA1"; // U+2021
constexpr const char* kFontMovement = "\xE2\x9E\xA1";       // U+27A1
constexpr const char* kFontRange = "\xE2\x80\xA6";          // U+2026
constexpr const char* kFontProduction = "\xE2\x9A\x99";     // U+2699
constexpr const char* kFontGold = "\xC2\xA4";               // U+00A4

std::mutex& baseUnitHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

BaseUnit::RuntimeHooks& baseUnitHooksSlot() {
    static BaseUnit::RuntimeHooks hooks;
    return hooks;
}

BaseUnit::RuntimeHooks currentBaseUnitHooks() {
    std::lock_guard<std::mutex> lock(baseUnitHooksMutex());
    return baseUnitHooksSlot();
}

int parseIntStrict(std::string_view text) {
    const auto parsed = gdx::str::toIntOrNull(text);
    if (!parsed.has_value()) {
        throw std::invalid_argument("Invalid integer value: " + std::string(text));
    }
    return *parsed;
}

int parseJsonInt(const nlohmann::json& elem, int fallback = 0) {
    if (elem.is_number_integer()) {
        return elem.get<int>();
    }
    if (elem.is_number_float()) {
        return static_cast<int>(elem.get<double>());
    }
    if (elem.is_string()) {
        if (const auto parsed = gdx::str::toIntOrNull(elem.get_ref<const std::string&>())) {
            return *parsed;
        }
    }
    if (elem.is_object()) {
        if (const auto it = elem.find("value"); it != elem.end()) {
            return parseJsonInt(*it, fallback);
        }
    }
    return fallback;
}

float floatToPercent(float value) noexcept {
    return 1.0f + value / 100.0f;
}

std::string getNeedMoreAmountString(std::string_view resourceName, int amount) {
    return "Need [" + std::to_string(amount) + "] more [" + std::string(resourceName) + "]";
}

std::string getConsumesAmountString(std::string_view resourceName,
                                    int amount,
                                    bool isStockpiled,
                                    int available = -1) {
    std::string result =
        "{Consumes [" + std::to_string(amount) + "] [" + std::string(resourceName) + "]}";
    if (isStockpiled) {
        result += std::string(" /") + kFontTurn;
    }
    if (available >= 0) {
        result += " ({[" + std::to_string(available) + "] available})";
    }
    return result;
}

std::string getCostsAmountString(std::string_view resourceName, int amount, int available = -1) {
    std::string result =
        "{Costs [" + std::to_string(amount) + "] [" + std::string(resourceName) + "]}";
    if (available >= 0) {
        result += " ({[" + std::to_string(available) + "] available})";
    }
    return result;
}

// MultiFilter implementation mirroring com.unciv.logic.MultiFilter 1:1
constexpr std::string_view kAndSeparator = "} {";
constexpr std::string_view kNotPrefix = "non-[";

bool isMultiFilterAnd(std::string_view input) noexcept {
    return input.size() >= 2 &&
           input.front() == '{' &&
           input.back() == '}' &&
           input.find(kAndSeparator) != std::string_view::npos;
}

bool isMultiFilterNot(std::string_view input) noexcept {
    return input.size() >= kNotPrefix.size() + 1 &&
           input.back() == ']' &&
           gdx::str::startsWith(input, kNotPrefix);
}

template <typename Predicate>
bool evalMultiFilter(std::string_view input, const Predicate& filterFunction) {
    if (isMultiFilterAnd(input)) {
        const std::string_view inner = input.substr(1, input.size() - 2);
        std::size_t pos = 0;
        while (true) {
            const std::size_t next = inner.find(kAndSeparator, pos);
            if (next == std::string_view::npos) {
                return evalMultiFilter(inner.substr(pos), filterFunction);
            }
            if (!evalMultiFilter(inner.substr(pos, next - pos), filterFunction)) {
                return false;
            }
            pos = next + kAndSeparator.size();
        }
    }
    if (isMultiFilterNot(input)) {
        const std::string_view inner =
            input.substr(kNotPrefix.size(), input.size() - kNotPrefix.size() - 1);
        return !evalMultiFilter(inner, filterFunction);
    }
    return filterFunction(input);
}

// Cross-hook resolution helpers so BaseUnit cooperates seamlessly with existing hook registries

unique::GameContext resolveCityState(const BaseUnit::RuntimeHooks& hooks,
                                     const logic::city::City& city) {
    if (hooks.getCityState) {
        return hooks.getCityState(city);
    }
    const auto costHooks = BaseUnitCost::getRuntimeHooks();
    if (costHooks.getCityState) {
        return costHooks.getCityState(city);
    }
    const auto constructionHooks = IConstruction::getRuntimeHooks();
    if (constructionHooks.getCityState) {
        return constructionHooks.getCityState(city);
    }
    return unique::GameContext(const_cast<logic::city::City*>(&city));
}

unique::GameContext resolveCivState(const BaseUnit::RuntimeHooks& hooks,
                                    const logic::civilization::Civilization& civ) {
    if (hooks.getCivState) {
        return hooks.getCivState(civ);
    }
    const auto costHooks = BaseUnitCost::getRuntimeHooks();
    if (costHooks.getCivState) {
        return costHooks.getCivState(civ);
    }
    return unique::GameContext(const_cast<logic::civilization::Civilization*>(&civ));
}

const logic::civilization::Civilization* resolveCityCiv(const BaseUnit::RuntimeHooks& hooks,
                                                        const logic::city::City& city) {
    if (hooks.getCityCiv) {
        return hooks.getCityCiv(city);
    }
    const auto costHooks = BaseUnitCost::getRuntimeHooks();
    if (costHooks.getCityCiv) {
        return costHooks.getCityCiv(city);
    }
    const auto constructionHooks = IConstruction::getRuntimeHooks();
    if (constructionHooks.getCityCiv) {
        return constructionHooks.getCityCiv(city);
    }
    const auto ctxHooks = unique::GameContext::getRuntimeHooks();
    if (ctxHooks.getCityCiv) {
        return ctxHooks.getCityCiv(&city);
    }
    return nullptr;
}

logic::civilization::Civilization* resolveCityCivMutable(const BaseUnit::RuntimeHooks& hooks,
                                                         logic::city::City& city) {
    if (hooks.getCityCivMutable) {
        return hooks.getCityCivMutable(city);
    }
    const auto ctxHooks = unique::GameContext::getRuntimeHooks();
    if (ctxHooks.getCityCiv) {
        return ctxHooks.getCityCiv(&city);
    }
    return const_cast<logic::civilization::Civilization*>(resolveCityCiv(hooks, city));
}

std::vector<std::string> resolveQueueWithoutOneOf(
    const logic::city::CityConstructions& cityConstructions,
    const std::string& constructionName) {
    const auto constructionHooks = IConstruction::getRuntimeHooks();
    if (constructionHooks.queueWithoutOneOf) {
        return constructionHooks.queueWithoutOneOf(cityConstructions, constructionName);
    }
    std::vector<std::string> queue =
        constructionHooks.getConstructionQueue
            ? constructionHooks.getConstructionQueue(cityConstructions)
            : std::vector<std::string>{};
    const auto it = std::find(queue.begin(), queue.end(), constructionName);
    if (it != queue.end()) {
        queue.erase(it);
    }
    return queue;
}

bool resolveCityMatchesFilter(const BaseUnit::RuntimeHooks& hooks,
                              const logic::city::City& city,
                              std::string_view filter) {
    if (hooks.cityMatchesFilter) {
        return hooks.cityMatchesFilter(city, filter);
    }
    const auto costHooks = BaseUnitCost::getRuntimeHooks();
    if (costHooks.cityMatchesFilter) {
        return costHooks.cityMatchesFilter(city, filter);
    }
    const auto condHooks = unique::Conditionals::getRuntimeHooks();
    if (condHooks.cityMatchesFilter) {
        return condHooks.cityMatchesFilter(city, filter, nullptr);
    }
    return false;
}

bool resolveCityMatchesInFilter(const BaseUnit::RuntimeHooks& hooks,
                                const logic::city::City& city,
                                std::string_view filter) {
    if (hooks.cityMatchesInFilter) {
        return hooks.cityMatchesInFilter(city, filter);
    }
    const auto constructionHooks = IConstruction::getRuntimeHooks();
    if (constructionHooks.cityMatchesInFilter) {
        return constructionHooks.cityMatchesInFilter(city, std::string(filter));
    }
    return false;
}

bool resolveCityContainsBuildingOrEquivalent(const BaseUnit::RuntimeHooks& hooks,
                                             const logic::city::City& city,
                                             const std::string& buildingName) {
    if (hooks.cityContainsBuildingOrEquivalent) {
        return hooks.cityContainsBuildingOrEquivalent(city, buildingName);
    }
    const auto condHooks = unique::Conditionals::getRuntimeHooks();
    if (condHooks.cityContainsBuildingOrEquivalent) {
        return condHooks.cityContainsBuildingOrEquivalent(city, buildingName);
    }
    return false;
}

bool resolveIsCivTechResearched(const BaseUnit::RuntimeHooks& hooks,
                                const logic::civilization::Civilization& civ,
                                const std::string& techName) {
    if (hooks.isCivTechResearched) {
        return hooks.isCivTechResearched(civ, techName);
    }
    const auto condHooks = unique::Conditionals::getRuntimeHooks();
    if (condHooks.civIsTechResearched) {
        return condHooks.civIsTechResearched(civ, techName);
    }
    return false;
}

bool resolveCivMatchesFilter(const BaseUnit::RuntimeHooks& hooks,
                             const logic::civilization::Civilization& civ,
                             std::string_view filter,
                             const unique::GameContext& state) {
    if (hooks.civMatchesFilter) {
        return hooks.civMatchesFilter(civ, filter, state);
    }
    const auto condHooks = unique::Conditionals::getRuntimeHooks();
    if (condHooks.civMatchesFilter) {
        return condHooks.civMatchesFilter(civ, filter, state);
    }
    return false;
}

int resolveCityAvailableResourceAmount(const BaseUnit::RuntimeHooks& hooks,
                                       const logic::city::City& city,
                                       const std::string& resourceName) {
    if (hooks.getCityAvailableResourceAmount) {
        return hooks.getCityAvailableResourceAmount(city, resourceName);
    }
    const auto ctxHooks = unique::GameContext::getRuntimeHooks();
    if (ctxHooks.getCityAvailableResourceAmount) {
        return ctxHooks.getCityAvailableResourceAmount(&city, resourceName);
    }
    return 0;
}

int resolveCivResourceAmount(const BaseUnit::RuntimeHooks& hooks,
                             const logic::civilization::Civilization& civ,
                             const std::string& resourceName) {
    if (hooks.getCivResourceAmount) {
        return hooks.getCivResourceAmount(civ, resourceName);
    }
    const auto ctxHooks = unique::GameContext::getRuntimeHooks();
    if (ctxHooks.getCivResourceAmount) {
        return ctxHooks.getCivResourceAmount(&civ, resourceName);
    }
    return 0;
}

std::vector<const unique::Unique*> resolveCityMatchingUniques(
    const BaseUnit::RuntimeHooks& hooks,
    const logic::city::City& city,
    unique::UniqueType uniqueType,
    const unique::GameContext& state) {
    if (hooks.getCityMatchingUniques) {
        return hooks.getCityMatchingUniques(city, uniqueType, state);
    }
    const auto costHooks = BaseUnitCost::getRuntimeHooks();
    if (costHooks.getCityMatchingUniques) {
        return costHooks.getCityMatchingUniques(city, uniqueType, state);
    }
    return {};
}

const UnitType* resolveRulesetUnitType(const BaseUnit::RuntimeHooks& hooks,
                                       const Ruleset& ruleset,
                                       const std::string& unitTypeName) {
    if (hooks.getRulesetUnitType) {
        return hooks.getRulesetUnitType(ruleset, unitTypeName);
    }
    const auto promoHooks = Promotion::getRuntimeHooks();
    if (promoHooks.getRulesetUnitType) {
        return promoHooks.getRulesetUnitType(ruleset, unitTypeName);
    }
    return nullptr;
}

const Promotion* resolveRulesetPromotion(const BaseUnit::RuntimeHooks& hooks,
                                         const Ruleset& ruleset,
                                         const std::string& promoName) {
    if (hooks.getRulesetPromotion) {
        return hooks.getRulesetPromotion(ruleset, promoName);
    }
    const auto promoHooks = Promotion::getRuntimeHooks();
    if (promoHooks.getRulesetPromotion) {
        return promoHooks.getRulesetPromotion(ruleset, promoName);
    }
    return nullptr;
}

std::vector<const Promotion*> resolveRulesetPromotions(const BaseUnit::RuntimeHooks& hooks,
                                                       const Ruleset& ruleset) {
    if (hooks.getRulesetPromotions) {
        return hooks.getRulesetPromotions(ruleset);
    }
    const auto promoHooks = Promotion::getRuntimeHooks();
    if (promoHooks.getRulesetPromotions) {
        return promoHooks.getRulesetPromotions(ruleset);
    }
    return {};
}

const BaseUnit* resolveRulesetUnit(const BaseUnit::RuntimeHooks& hooks,
                                   const Ruleset& ruleset,
                                   const std::string& unitName) {
    if (hooks.getRulesetUnit) {
        return hooks.getRulesetUnit(ruleset, unitName);
    }
    const auto promoHooks = Promotion::getRuntimeHooks();
    if (promoHooks.getRulesetUnit) {
        return promoHooks.getRulesetUnit(ruleset, unitName);
    }
    return nullptr;
}

std::vector<const BaseUnit*> resolveRulesetUnits(const BaseUnit::RuntimeHooks& hooks,
                                                 const Ruleset& ruleset) {
    if (hooks.getRulesetUnits) {
        return hooks.getRulesetUnits(ruleset);
    }
    const auto promoHooks = Promotion::getRuntimeHooks();
    if (promoHooks.getRulesetUnits) {
        return promoHooks.getRulesetUnits(ruleset);
    }
    return {};
}

const tech::Technology* resolveRulesetTechnology(const BaseUnit::RuntimeHooks& hooks,
                                                 const Ruleset& ruleset,
                                                 const std::string& techName) {
    if (hooks.getRulesetTechnology) {
        return hooks.getRulesetTechnology(ruleset, techName);
    }
    const auto uniqueHooks = unique::IHasUniques::getRuntimeHooks();
    if (uniqueHooks.getRulesetTechnology) {
        return uniqueHooks.getRulesetTechnology(ruleset, techName);
    }
    return nullptr;
}

std::string escapeRegexLiteral(std::string_view input) {
    std::string escaped;
    escaped.reserve(input.size() * 2);
    for (const char ch : input) {
        switch (ch) {
            case '.':
            case '^':
            case '$':
            case '|':
            case '(':
            case ')':
            case '[':
            case ']':
            case '{':
            case '}':
            case '*':
            case '+':
            case '?':
            case '\\':
                escaped.push_back('\\');
                escaped.push_back(ch);
                break;
            default:
                escaped.push_back(ch);
                break;
        }
    }
    return escaped;
}

nlohmann::json makeFormattedLineJson(const std::string& text,
                                     const std::string& link = "",
                                     int indent = 0,
                                     const std::string& color = "") {
    nlohmann::json line = nlohmann::json::object();
    if (!text.empty()) {
        line["text"] = text;
    }
    if (!link.empty()) {
        line["link"] = link;
    }
    if (indent != 0) {
        line["indent"] = indent;
    }
    if (!color.empty()) {
        line["color"] = color;
    }
    return line;
}

nlohmann::json makeUniqueFormattedLineJson(const Ruleset& ruleset,
                                           const unique::Unique& uniqueObj,
                                           const BaseUnit::RuntimeHooks& hooks,
                                           bool colorConsumesResources) {
    if (colorConsumesResources &&
        uniqueObj.type == unique::UniqueType::ConsumesResources &&
        uniqueObj.params.size() >= 2) {
        return makeFormattedLineJson(
            uniqueObj.getDisplayText(),
            "Resources/" + uniqueObj.params[1],
            0,
            "#F42");
    }

    std::string link;
    const auto& explicitLinks = uniqueObj.getModifiers(unique::UniqueType::CivilopediaLink);
    if (!explicitLinks.empty() && !explicitLinks.front().params.empty()) {
        link = explicitLinks.front().params[0];
    } else if (hooks.resolveUniqueLink) {
        link = hooks.resolveUniqueLink(ruleset, uniqueObj);
    }
    return makeFormattedLineJson(uniqueObj.getDisplayText(), link);
}

} // namespace

// ============================================================================
// Constructors & assignment
// ============================================================================

BaseUnit::BaseUnit() : costFunctions(this) {}

BaseUnit::BaseUnit(std::string nameValue) : costFunctions(this) {
    this->name = std::move(nameValue);
}

BaseUnit::BaseUnit(const BaseUnit& other)
    : stats::INamed(other),
      unique::IHasUniques(other),
      IRulesetObject(other),
      IConstruction(other),
      INonPerpetualConstruction(other),
      RulesetObject(other),
      movement(other.movement),
      strength(other.strength),
      rangedStrength(other.rangedStrength),
      religiousStrength(other.religiousStrength),
      range(other.range),
      interceptRange(other.interceptRange),
      unitType(other.unitType),
      requiredResource(other.requiredResource),
      replacementTextForUniques(other.replacementTextForUniques),
      promotions(other.promotions),
      obsoleteTech(other.obsoleteTech),
      upgradesTo(other.upgradesTo),
      replaces(other.replaces),
      uniqueTo(other.uniqueTo),
      attackSound(other.attackSound),
      costFunctions(this),
      ruleset_(other.ruleset_),
      rulesetUniqueObjects_(other.rulesetUniqueObjects_),
      rulesetUniqueMap_(other.rulesetUniqueMap_) {}

BaseUnit& BaseUnit::operator=(const BaseUnit& other) {
    if (this != &other) {
        name = other.name;
        uniques = other.uniques;
        originRuleset = other.originRuleset;
        civilopediaText = other.civilopediaText;
        cost = other.cost;
        hurryCostModifier = other.hurryCostModifier;
        requiredTech = other.requiredTech;

        movement = other.movement;
        strength = other.strength;
        rangedStrength = other.rangedStrength;
        religiousStrength = other.religiousStrength;
        range = other.range;
        interceptRange = other.interceptRange;
        unitType = other.unitType;
        requiredResource = other.requiredResource;
        replacementTextForUniques = other.replacementTextForUniques;
        promotions = other.promotions;
        obsoleteTech = other.obsoleteTech;
        upgradesTo = other.upgradesTo;
        replaces = other.replaces;
        uniqueTo = other.uniqueTo;
        attackSound = other.attackSound;

        costFunctions.setBaseUnit(this);
        ruleset_ = other.ruleset_;
        rulesetUniqueObjects_ = other.rulesetUniqueObjects_;
        rulesetUniqueMap_ = other.rulesetUniqueMap_;
        invalidateUniqueCaches();
    }
    return *this;
}

BaseUnit::BaseUnit(BaseUnit&& other) noexcept
    : stats::INamed(std::move(other)),
      unique::IHasUniques(std::move(other)),
      IRulesetObject(std::move(other)),
      IConstruction(std::move(other)),
      INonPerpetualConstruction(std::move(other)),
      RulesetObject(std::move(other)),
      movement(other.movement),
      strength(other.strength),
      rangedStrength(other.rangedStrength),
      religiousStrength(other.religiousStrength),
      range(other.range),
      interceptRange(other.interceptRange),
      unitType(std::move(other.unitType)),
      requiredResource(std::move(other.requiredResource)),
      replacementTextForUniques(std::move(other.replacementTextForUniques)),
      promotions(std::move(other.promotions)),
      obsoleteTech(std::move(other.obsoleteTech)),
      upgradesTo(std::move(other.upgradesTo)),
      replaces(std::move(other.replaces)),
      uniqueTo(std::move(other.uniqueTo)),
      attackSound(std::move(other.attackSound)),
      costFunctions(this),
      ruleset_(other.ruleset_),
      rulesetUniqueObjects_(std::move(other.rulesetUniqueObjects_)),
      rulesetUniqueMap_(std::move(other.rulesetUniqueMap_)) {
    other.invalidateDerivedCaches();
}

BaseUnit& BaseUnit::operator=(BaseUnit&& other) noexcept {
    if (this != &other) {
        name = std::move(other.name);
        uniques = std::move(other.uniques);
        originRuleset = std::move(other.originRuleset);
        civilopediaText = std::move(other.civilopediaText);
        cost = other.cost;
        hurryCostModifier = other.hurryCostModifier;
        requiredTech = std::move(other.requiredTech);

        movement = other.movement;
        strength = other.strength;
        rangedStrength = other.rangedStrength;
        religiousStrength = other.religiousStrength;
        range = other.range;
        interceptRange = other.interceptRange;
        unitType = std::move(other.unitType);
        requiredResource = std::move(other.requiredResource);
        replacementTextForUniques = std::move(other.replacementTextForUniques);
        promotions = std::move(other.promotions);
        obsoleteTech = std::move(other.obsoleteTech);
        upgradesTo = std::move(other.upgradesTo);
        replaces = std::move(other.replaces);
        uniqueTo = std::move(other.uniqueTo);
        attackSound = std::move(other.attackSound);

        costFunctions.setBaseUnit(this);
        ruleset_ = other.ruleset_;
        rulesetUniqueObjects_ = std::move(other.rulesetUniqueObjects_);
        rulesetUniqueMap_ = std::move(other.rulesetUniqueMap_);
        invalidateUniqueCaches();
        other.invalidateUniqueCaches();
    }
    return *this;
}

// ============================================================================
// Ruleset binding & type lookup
// ============================================================================

const UnitType& BaseUnit::type() const {
    if (typeCache_ != nullptr && cachedTypeRuleset_ == ruleset_ && cachedTypeName_ == unitType) {
        return *typeCache_;
    }
    if (ruleset_ == nullptr) {
        throw std::runtime_error("Unit " + name + " ruleset has not been initialized!");
    }
    const auto hooks = currentBaseUnitHooks();
    const UnitType* resolved = resolveRulesetUnitType(hooks, *ruleset_, unitType);
    if (resolved == nullptr) {
        throw std::runtime_error("Unit " + name + " has unit type " + unitType +
                                 " which is not present in ruleset!");
    }
    typeCache_ = resolved;
    cachedTypeRuleset_ = ruleset_;
    cachedTypeName_ = unitType;
    return *typeCache_;
}

unique::UniqueTarget BaseUnit::getUniqueTarget() const {
    return unique::UniqueTarget::Unit;
}

std::vector<std::string> BaseUnit::techsThatObsoleteThis() const {
    if (!obsoleteTech.has_value()) {
        return {};
    }
    return {*obsoleteTech};
}

std::vector<std::string> BaseUnit::techsAtWhichAutoUpgradeInProduction() const {
    return techsThatObsoleteThis();
}

std::vector<std::string> BaseUnit::techsAtWhichNoLongerAvailable() const {
    return techsThatObsoleteThis();
}

const Ruleset& BaseUnit::getRuleset() const {
    if (ruleset_ == nullptr) {
        throw std::logic_error("BaseUnit ruleset has not been initialized: " + name);
    }
    return *ruleset_;
}

void BaseUnit::setRuleset(const Ruleset& ruleset) {
    ruleset_ = &ruleset;
    invalidateDerivedCaches();

    const auto hooks = currentBaseUnitHooks();
    std::vector<std::string> list = uniques;
    if (hooks.getRulesetGlobalUnitUniques) {
        const std::vector<std::string> globalUnitUniques =
            hooks.getRulesetGlobalUnitUniques(ruleset);
        list.insert(list.end(), globalUnitUniques.begin(), globalUnitUniques.end());
    }
    const UnitType& unitTypeRef = type();
    list.insert(list.end(), unitTypeRef.uniques.begin(), unitTypeRef.uniques.end());

    rulesetUniqueObjects_ = uniqueObjectsProvider(list);
    // Has global uniques by the unique objects already
    rulesetUniqueMap_ = uniqueMapProvider(rulesetUniqueObjects_);
}

void BaseUnit::setRuleset(const Ruleset& ruleset,
                          const UnitType& resolvedUnitType,
                          const std::vector<std::string>& globalUnitUniques) {
    ruleset_ = &ruleset;
    invalidateDerivedCaches();

    typeCache_ = &resolvedUnitType;
    cachedTypeRuleset_ = &ruleset;
    cachedTypeName_ = unitType;

    std::vector<std::string> list = uniques;
    list.insert(list.end(), globalUnitUniques.begin(), globalUnitUniques.end());
    list.insert(list.end(), resolvedUnitType.uniques.begin(), resolvedUnitType.uniques.end());

    rulesetUniqueObjects_ = uniqueObjectsProvider(list);
    rulesetUniqueMap_ = uniqueMapProvider(rulesetUniqueObjects_);
}

const unique::UniqueMap& BaseUnit::uniqueMap() const {
    if (ruleset_ != nullptr) {
        return rulesetUniqueMap_;
    }
    return RulesetObject::uniqueMap();
}

void BaseUnit::invalidateUniqueCaches() const noexcept {
    RulesetObject::invalidateUniqueCaches();
    invalidateDerivedCaches();
}

void BaseUnit::invalidateDerivedCaches() const noexcept {
    typeCache_ = nullptr;
    cachedTypeName_.clear();
    cachedTypeRuleset_ = nullptr;
    cachedMatchesFilterResult_.clear();
    isGreatPersonCache_.reset();
    isLandUnitCache_.reset();
    isWaterUnitCache_.reset();
    cachedForceEvaluation_ = -1;
}

// ============================================================================
// Descriptions & Civilopedia
// ============================================================================

std::string BaseUnit::getShortDescription(
    const std::function<bool(const unique::Unique&)>& uniqueExclusionFilter) const {
    const auto hooks = currentBaseUnitHooks();
    if (hooks.getShortDescription) {
        return hooks.getShortDescription(*this, uniqueExclusionFilter);
    }

    // Mirrors BaseUnitDescriptions.getShortDescription 1:1
    std::vector<std::string> infoList;
    if (strength != 0) {
        infoList.push_back(translations::tr(strength) + kFontStrength);
    }
    if (rangedStrength != 0) {
        infoList.push_back(translations::tr(rangedStrength) + kFontRangedStrength);
    }
    if (movement != 2) {
        infoList.push_back(translations::tr(movement) + kFontMovement);
    }
    for (const std::string& promotion : promotions) {
        infoList.push_back(translations::tr(promotion));
    }
    if (!replacementTextForUniques.empty()) {
        infoList.push_back(translations::tr(replacementTextForUniques));
    } else {
        for (const unique::Unique& uniqueObj : uniqueObjects()) {
            if (uniqueObj.isHiddenToUsers()) {
                continue;
            }
            if (uniqueExclusionFilter && uniqueExclusionFilter(uniqueObj)) {
                continue;
            }
            infoList.push_back(translations::tr(uniqueObj.getDisplayText()));
        }
    }
    return gdx::str::join(infoList, ", ");
}

std::string BaseUnit::getDescription(const logic::city::City& city) const {
    const auto hooks = currentBaseUnitHooks();
    if (hooks.getDescription) {
        return hooks.getDescription(*this, city);
    }

    // Mirrors BaseUnitDescriptions.getDescription 1:1
    std::vector<std::string> lines;
    const logic::civilization::Civilization* civ = resolveCityCiv(hooks, city);
    const unique::GameContext civState =
        civ != nullptr ? resolveCivState(hooks, *civ) : unique::GameContext::emptyState();
    const gdx::OrderedMap<std::string, int> availableResources =
        (civ != nullptr && hooks.getCivResourcesByName)
            ? hooks.getCivResourcesByName(*civ)
            : gdx::OrderedMap<std::string, int>{};

    // Consumes
    for (const auto& [resourceName, amount] : getResourceRequirementsPerTurn(&civState)) {
        const int available = availableResources.getOrDefault(resourceName, 0);
        if (ruleset_ == nullptr || !hooks.getRulesetTileResourceIsStockpiled) {
            continue;
        }
        const std::optional<bool> isStockpiled =
            hooks.getRulesetTileResourceIsStockpiled(*ruleset_, resourceName);
        if (!isStockpiled.has_value()) {
            continue;
        }
        lines.push_back(
            translations::tr(getConsumesAmountString(resourceName, amount, *isStockpiled, available)));
    }

    // Costs
    for (const auto& [resourceName, amount] : getStockpiledResourceRequirements(civState)) {
        const int available = resolveCityAvailableResourceAmount(hooks, city, resourceName);
        if (ruleset_ == nullptr || !hooks.getRulesetTileResourceIsStockpiled) {
            continue;
        }
        if (!hooks.getRulesetTileResourceIsStockpiled(*ruleset_, resourceName).has_value()) {
            continue;
        }
        lines.push_back(translations::tr(getCostsAmountString(resourceName, amount, available)));
    }

    std::string strengthLine;
    if (strength != 0) {
        strengthLine += std::to_string(strength) + kFontStrength + ", ";
        if (rangedStrength != 0) {
            strengthLine += std::to_string(rangedStrength) + kFontRangedStrength + ", " +
                            std::to_string(range) + kFontRange + ", ";
        }
    }
    lines.push_back(strengthLine + std::to_string(movement) + kFontMovement);

    if (!replacementTextForUniques.empty()) {
        lines.push_back(replacementTextForUniques);
    } else {
        for (const unique::Unique& uniqueObj : uniqueObjects()) {
            if (uniqueObj.isHiddenToUsers()) {
                continue;
            }
            if (uniqueObj.type == unique::UniqueType::Unbuildable ||
                uniqueObj.type == unique::UniqueType::ConsumesResources ||
                uniqueObj.type == unique::UniqueType::CostsResources) {
                continue;
            }
            lines.push_back(translations::tr(uniqueObj.getDisplayText()));
        }
    }

    if (!promotions.empty()) {
        const std::string prefix =
            translations::tr(std::string("Free promotion") +
                             (promotions.size() == 1 ? "" : "s") + ":") +
            " ";
        std::vector<std::string> translatedPromos;
        translatedPromos.reserve(promotions.size());
        for (const std::string& promo : promotions) {
            translatedPromos.push_back(translations::tr(promo));
        }
        lines.push_back(prefix + gdx::str::join(translatedPromos, ", "));
    }

    return gdx::str::join(lines, "\n");
}

std::string BaseUnit::makeLink() const {
    return "Unit/" + name;
}

std::vector<nlohmann::json> BaseUnit::getCivilopediaTextLines(const Ruleset& ruleset) const {
    const auto hooks = currentBaseUnitHooks();
    if (hooks.getCivilopediaTextLines) {
        return hooks.getCivilopediaTextLines(*this, ruleset);
    }

    // Mirrors BaseUnitDescriptions.getBaseUnitCivilopediaTextLines 1:1
    std::vector<nlohmann::json> lines;

    // Optional pixel unit art at top
    if (hooks.getGameSettings && hooks.imageExists) {
        const std::regex pixelUnitPattern("TileSets/[^/]+/Units/" + escapeRegexLiteral(name));
        bool alreadyHasPixelArt = false;
        for (const nlohmann::json& entry : civilopediaText) {
            if (entry.is_object()) {
                const auto it = entry.find("extraImage");
                if (it != entry.end() && it->is_string() &&
                    std::regex_match(it->get_ref<const std::string&>(), pixelUnitPattern)) {
                    alreadyHasPixelArt = true;
                    break;
                }
            }
        }
        if (!alreadyHasPixelArt) {
            if (const metadata::GameSettings* settings = hooks.getGameSettings();
                settings != nullptr && settings->unitSet.has_value() &&
                !settings->unitSet->empty() && settings->pediaUnitArtSize >= 1.0f) {
                const std::string imageName = "TileSets/" + *settings->unitSet + "/Units/" + name;
                if (hooks.imageExists(imageName)) {
                    lines.push_back(nlohmann::json{
                        {"extraImage", imageName},
                        {"imageSize", settings->pediaUnitArtSize},
                        {"centered", true}
                    });
                    lines.push_back(nlohmann::json{
                        {"separator", true},
                        {"color", "GRAY"}
                    });
                }
            }
        }
    }

    // Do not call type() here - coming from main menu BaseUnit may not be bound to ruleset yet
    const UnitType* resolvedUnitType = resolveRulesetUnitType(hooks, ruleset, unitType);
    const std::string unitTypeLink =
        resolvedUnitType != nullptr ? resolvedUnitType->makeLink() : std::string{};
    lines.push_back(makeFormattedLineJson("{Unit type}: {" + unitType + "}", unitTypeLink));

    std::vector<std::string> stats;
    if (strength != 0) {
        stats.push_back(std::to_string(strength) + kFontStrength);
    }
    if (rangedStrength != 0) {
        stats.push_back(std::to_string(rangedStrength) + kFontRangedStrength);
        stats.push_back(std::to_string(range) + kFontRange);
    }
    if (movement != 0 && !(resolvedUnitType != nullptr && resolvedUnitType->isAirUnit())) {
        stats.push_back(std::to_string(movement) + kFontMovement);
    }
    if (!stats.empty()) {
        lines.push_back(makeFormattedLineJson(gdx::str::join(stats, ", ")));
    }

    if (cost > 0) {
        stats.clear();
        stats.push_back(std::to_string(cost) + kFontProduction);
        if (canBePurchasedWithStat(nullptr, stats::Stat::Gold)) {
            stats.push_back(std::to_string(getCivilopediaGoldCost()) + kFontGold);
        }
        lines.push_back(makeFormattedLineJson("{Cost}: " + gdx::str::join(stats, "/")));
    }

    if (interceptRange > 0) {
        lines.push_back(
            makeFormattedLineJson("Air Intercept Range: [" + std::to_string(interceptRange) + "]"));
    }

    if (!replacementTextForUniques.empty()) {
        lines.push_back(nlohmann::json::object());
        lines.push_back(makeFormattedLineJson(replacementTextForUniques));
    } else {
        bool emittedSpace = false;
        for (const unique::Unique& uniqueObj : uniqueObjects()) {
            if (uniqueObj.isHiddenToUsers()) {
                continue;
            }
            if (!emittedSpace) {
                emittedSpace = true;
                lines.push_back(nlohmann::json::object());
            }
            lines.push_back(
                makeUniqueFormattedLineJson(ruleset, uniqueObj, hooks, /*colorConsumesResources=*/true));
        }
    }

    if (requiredResource.has_value()) {
        lines.push_back(nlohmann::json::object());
        bool isStockpiled = false;
        if (hooks.getRulesetTileResourceIsStockpiled) {
            if (const auto res = hooks.getRulesetTileResourceIsStockpiled(ruleset, *requiredResource);
                res.has_value()) {
                isStockpiled = *res;
            }
        }
        lines.push_back(makeFormattedLineJson(
            getConsumesAmountString(*requiredResource, 1, isStockpiled),
            "Resources/" + *requiredResource,
            0,
            "#F42"));
    }

    if (uniqueTo.has_value()) {
        lines.push_back(nlohmann::json::object());
        lines.push_back(makeFormattedLineJson("Unique to [" + *uniqueTo + "]",
                                              "Nation/" + *uniqueTo));
        if (replaces.has_value()) {
            lines.push_back(makeFormattedLineJson("Replaces [" + *replaces + "]",
                                                  "Unit/" + *replaces,
                                                  1));
        }
    }

    if (requiredTech.has_value() || upgradesTo.has_value() || obsoleteTech.has_value()) {
        lines.push_back(nlohmann::json::object());
    }
    if (requiredTech.has_value()) {
        lines.push_back(makeFormattedLineJson("Required tech: [" + *requiredTech + "]",
                                              "Technology/" + *requiredTech));
    }

    const std::vector<const BaseUnit*> allUnits = resolveRulesetUnits(hooks, ruleset);
    std::vector<std::string> canUpgradeFrom;
    for (const BaseUnit* other : allUnits) {
        if (other == nullptr) {
            continue;
        }
        const bool upgradesHere =
            (other->upgradesTo.has_value() && *other->upgradesTo == name) ||
            (other->upgradesTo.has_value() && replaces.has_value() &&
             *other->upgradesTo == *replaces);
        const bool nationMatches = !other->uniqueTo.has_value() || other->uniqueTo == uniqueTo;
        if (upgradesHere && nationMatches) {
            canUpgradeFrom.push_back(other->name);
        }
    }
    if (!canUpgradeFrom.empty()) {
        if (canUpgradeFrom.size() == 1) {
            const std::string& fromUnit = canUpgradeFrom.front();
            lines.push_back(
                makeFormattedLineJson("Can upgrade from [" + fromUnit + "]", "Unit/" + fromUnit));
        } else {
            lines.push_back(nlohmann::json::object());
            lines.push_back(makeFormattedLineJson("Can upgrade from:"));
            std::sort(canUpgradeFrom.begin(), canUpgradeFrom.end());
            for (const std::string& fromUnit : canUpgradeFrom) {
                lines.push_back(makeFormattedLineJson(fromUnit, "Unit/" + fromUnit, 2));
            }
            lines.push_back(nlohmann::json::object());
        }
    }

    if (upgradesTo.has_value()) {
        lines.push_back(
            makeFormattedLineJson("Upgrades to [" + *upgradesTo + "]", "Unit/" + *upgradesTo));
    }
    if (obsoleteTech.has_value()) {
        lines.push_back(makeFormattedLineJson("Obsolete with [" + *obsoleteTech + "]",
                                              "Technology/" + *obsoleteTech));
    }

    if (!promotions.empty()) {
        lines.push_back(nlohmann::json::object());
        std::size_t idx = 0;
        const std::size_t total = promotions.size();
        for (const std::string& promo : promotions) {
            std::string prefix;
            if (total == 1) {
                prefix = "{Free promotion:} ";
            } else if (idx == 0) {
                prefix = "{Free promotions:} ";
            }
            const std::string suffix = (total == 1 || idx == total - 1) ? "" : ",";
            lines.push_back(makeFormattedLineJson(
                prefix + "{" + translations::tr(promo) + "}" + suffix,
                "Promotions/" + promo,
                idx == 0 ? 0 : 1));
            ++idx;
        }
    }

    std::vector<const BaseUnit*> seeAlso;
    for (const BaseUnit* other : allUnits) {
        if (other == nullptr) {
            continue;
        }
        if ((other->replaces.has_value() && *other->replaces == name) ||
            other->hasUniquesMentioning(name)) {
            seeAlso.push_back(other);
        }
    }
    if (!seeAlso.empty()) {
        lines.push_back(nlohmann::json::object());
        lines.push_back(makeFormattedLineJson("{See also}:"));
        for (const BaseUnit* other : seeAlso) {
            lines.push_back(makeFormattedLineJson(other->name, other->makeLink(), 1));
        }
    }

    return lines;
}

BaseUnitSubCategory BaseUnit::getSubCategory(const Ruleset& ruleset) const {
    const auto hooks = currentBaseUnitHooks();
    if (hooks.getSubCategory) {
        return hooks.getSubCategory(ruleset, *this);
    }

    // Mirrors CivilopediaSubCategory.byConstructionEra(ruleset, this) 1:1
    if (requiredTech.has_value()) {
        const auto uniqueHooks = unique::IHasUniques::getRuntimeHooks();
        const tech::Technology* reqTechObj = resolveRulesetTechnology(hooks, ruleset, *requiredTech);
        if (reqTechObj != nullptr && uniqueHooks.getTechnologyEraName) {
            if (const auto eraName = uniqueHooks.getTechnologyEraName(*reqTechObj);
                eraName.has_value()) {
                if (hooks.getRulesetEraInfo) {
                    if (const auto info = hooks.getRulesetEraInfo(ruleset, *eraName);
                        info.has_value()) {
                        return BaseUnitSubCategory{info->first, info->second};
                    }
                }
                if (uniqueHooks.getRulesetEra && uniqueHooks.getEraNumber) {
                    if (const tech::Era* eraObj = uniqueHooks.getRulesetEra(ruleset, *eraName);
                        eraObj != nullptr) {
                        return BaseUnitSubCategory{uniqueHooks.getEraNumber(*eraObj), *eraName};
                    }
                }
            }
        }
    }

    if (hasUnique(unique::UniqueType::ReligiousUnit)) {
        return BaseUnitSubCategory{1001, "Religious"};
    }

    const auto onlyAvailable =
        getMatchingUniques(unique::UniqueType::OnlyAvailable,
                           unique::GameContext::ignoreConditionalsContext());
    if (!onlyAvailable.empty() && onlyAvailable.front() != nullptr &&
        onlyAvailable.front()->hasModifier(unique::UniqueType::ConditionalReligionEnabled)) {
        return BaseUnitSubCategory{1001, "Religious"};
    }

    if (isGreatPerson()) {
        return BaseUnitSubCategory{1000, "Great People"};
    }

    const bool isLimitedByOtherThanTech =
        hasUnique(unique::UniqueType::Unavailable,
                  unique::GameContext::ignoreConditionalsContext()) ||
        hasUnique(unique::UniqueType::OnlyAvailable,
                  unique::GameContext::ignoreConditionalsContext());
    if (isLimitedByOtherThanTech || hasUnique(unique::UniqueType::IndicatesCapital)) {
        return BaseUnitSubCategory{2000, "Other"};
    }

    if (hooks.getRulesetFirstEraInfo) {
        if (const auto firstEra = hooks.getRulesetFirstEraInfo(ruleset); firstEra.has_value()) {
            return BaseUnitSubCategory{firstEra->first, firstEra->second};
        }
    }

    return BaseUnitSubCategory{0, ""};
}

int BaseUnit::getSortGroup(const Ruleset& ruleset) const {
    return getSubCategory(ruleset).sortGroup;
}

bool BaseUnit::isUnavailableBySettings(const logic::GameInfo& gameInfo) const {
    if (unique::IHasUniques::isUnavailableBySettings(gameInfo)) {
        return true;
    }

    bool nuclearWeaponsEnabled = true;
    const auto hooks = currentBaseUnitHooks();
    if (hooks.isGameInfoNuclearWeaponsEnabled) {
        nuclearWeaponsEnabled = hooks.isGameInfoNuclearWeaponsEnabled(gameInfo);
    } else {
        const auto condHooks = unique::Conditionals::getRuntimeHooks();
        if (condHooks.getGameInfoParameters) {
            if (const metadata::GameParameters* params = condHooks.getGameInfoParameters(gameInfo);
                params != nullptr) {
                nuclearWeaponsEnabled = params->nuclearWeaponsEnabled;
            }
        }
    }

    return !nuclearWeaponsEnabled && isNuclearWeapon();
}

bool BaseUnit::matchesPersonalityFilter(const std::string& filter,
                                        const unique::GameContext& gameContext) const {
    return matchesFilter(filter, &gameContext);
}

// ============================================================================
// Upgrades & MapUnit spawning
// ============================================================================

std::vector<std::string> BaseUnit::getUpgradeUnits(const unique::GameContext& gameContext) const {
    std::vector<std::string> result;
    if (upgradesTo.has_value()) {
        result.push_back(*upgradesTo);
    }
    for (const unique::Unique* uniqueObj :
         getMatchingUniques(unique::UniqueType::CanUpgrade, gameContext)) {
        if (uniqueObj != nullptr && !uniqueObj->params.empty()) {
            result.push_back(uniqueObj->params[0]);
        }
    }
    return result;
}

std::vector<const BaseUnit*> BaseUnit::getRulesetUpgradeUnits(
    const unique::GameContext& gameContext) const {
    if (ruleset_ == nullptr) {
        return {};
    }
    const auto hooks = currentBaseUnitHooks();
    std::vector<const BaseUnit*> result;
    for (const std::string& unitName : getUpgradeUnits(gameContext)) {
        if (const BaseUnit* resolved = resolveRulesetUnit(hooks, *ruleset_, unitName);
            resolved != nullptr) {
            result.push_back(resolved);
        }
    }
    return result;
}

std::shared_ptr<logic::map::mapunit::MapUnit> BaseUnit::newMapUnit(
    logic::civilization::Civilization& civInfo,
    std::optional<int> unitId) const {
    const auto hooks = currentBaseUnitHooks();
    if (hooks.createMapUnit) {
        return hooks.createMapUnit(*this, civInfo, unitId);
    }
    return nullptr;
}

// ============================================================================
// Unique queries
// ============================================================================

bool BaseUnit::hasUnique(unique::UniqueType uniqueType) const {
    return hasUnique(uniqueType, unique::GameContext::emptyState());
}

bool BaseUnit::hasUnique(unique::UniqueType uniqueType, const unique::GameContext& state) const {
    if (ruleset_ != nullptr) {
        return rulesetUniqueMap_.hasUnique(uniqueType, state);
    }
    return RulesetObject::hasUnique(uniqueType, state);
}

bool BaseUnit::hasUnique(unique::UniqueType uniqueType, const unique::GameContext* state) const {
    const unique::GameContext& gameContext =
        state != nullptr ? *state : unique::GameContext::emptyState();
    return hasUnique(uniqueType, gameContext);
}

bool BaseUnit::hasTagUnique(std::string_view uniqueTag) const {
    if (ruleset_ != nullptr) {
        return rulesetUniqueMap_.hasTagUnique(uniqueTag);
    }
    return RulesetObject::hasTagUnique(uniqueTag);
}

bool BaseUnit::hasTagUnique(std::string_view uniqueTag, const unique::GameContext& state) const {
    if (ruleset_ != nullptr) {
        return rulesetUniqueMap_.hasUnique(uniqueTag, state);
    }
    return RulesetObject::hasTagUnique(uniqueTag, state);
}

bool BaseUnit::hasTagUnique(std::string_view uniqueTag, const unique::GameContext* state) const {
    const unique::GameContext& gameContext =
        state != nullptr ? *state : unique::GameContext::emptyState();
    return hasTagUnique(uniqueTag, gameContext);
}

std::vector<const unique::Unique*> BaseUnit::getMatchingUniques(
    unique::UniqueType uniqueType,
    const unique::GameContext& state) const {
    if (ruleset_ != nullptr) {
        return rulesetUniqueMap_.getMatchingUniques(uniqueType, state);
    }
    return RulesetObject::getMatchingUniques(uniqueType, state);
}

std::vector<const unique::Unique*> BaseUnit::getMatchingTagUniques(
    std::string_view uniqueTag,
    const unique::GameContext& state) const {
    if (ruleset_ != nullptr) {
        return rulesetUniqueMap_.getMatchingTagUniques(uniqueTag, state);
    }
    return RulesetObject::getMatchingTagUniques(uniqueTag, state);
}

// ============================================================================
// Cost & purchasing
// ============================================================================

int BaseUnit::getProductionCost(const logic::civilization::Civilization& civInfo,
                                const logic::city::City* city) const {
    return costFunctions.getProductionCost(civInfo, city);
}

bool BaseUnit::canBePurchasedWithStat(const logic::city::City* city, stats::Stat stat) const {
    return PurchaseReasonUtil::purchasable(canBePurchasedWithStatReasons(city, stat));
}

PurchaseReason BaseUnit::canBePurchasedWithStatReasons(const logic::city::City* city,
                                                       stats::Stat stat) const {
    if (city == nullptr) {
        return INonPerpetualConstruction::canBePurchasedWithStatReasons(nullptr, stat);
    }
    if (hasUnique(unique::UniqueType::CannotBePurchased)) {
        return PurchaseReason::Unpurchasable;
    }

    const auto hooks = currentBaseUnitHooks();
    if (hooks.getCityConstructions) {
        if (const logic::city::CityConstructions* cityConstructions =
                hooks.getCityConstructions(*city);
            cityConstructions != nullptr) {
            const std::vector<std::string> queueWithout =
                resolveQueueWithoutOneOf(*cityConstructions, name);
            const std::vector<RejectionReason> reasons =
                getRejectionReasons(*cityConstructions, queueWithout);
            if (std::any_of(reasons.begin(), reasons.end(), [](const RejectionReason& r) {
                    return r.type != RejectionReasonType::Unbuildable;
                })) {
                return PurchaseReason::NotAllowed;
            }
        }
    } else if (const logic::civilization::Civilization* civ = resolveCityCiv(hooks, *city);
               civ != nullptr) {
        const std::vector<RejectionReason> reasons =
            getRejectionReasons(*civ, city, Counter<std::string>::zero(), nullptr);
        if (std::any_of(reasons.begin(), reasons.end(), [](const RejectionReason& r) {
                return r.type != RejectionReasonType::Unbuildable;
            })) {
            return PurchaseReason::NotAllowed;
        }
    }

    if (costFunctions.canBePurchasedWithStat(*city, stat)) {
        return PurchaseReason::UniqueAllowed;
    }
    return INonPerpetualConstruction::canBePurchasedWithStatReasons(city, stat);
}

std::optional<float> BaseUnit::getBaseBuyCost(const logic::city::City& city,
                                              stats::Stat stat) const {
    const std::vector<float> specificCosts = costFunctions.getBaseBuyCosts(city, stat);
    if (!specificCosts.empty()) {
        return *std::min_element(specificCosts.begin(), specificCosts.end());
    }
    return INonPerpetualConstruction::getBaseBuyCost(city, stat);
}

std::optional<int> BaseUnit::getStatBuyCost(const logic::city::City& city,
                                            stats::Stat stat) const {
    return costFunctions.getStatBuyCost(city, stat);
}

int BaseUnit::getDisbandGold(const logic::civilization::Civilization& civInfo) const {
    return static_cast<int>(getBaseGoldCost(civInfo, nullptr)) / 20;
}

// ============================================================================
// Display & rejection reasons
// ============================================================================

bool BaseUnit::shouldBeDisplayed(const logic::city::CityConstructions& cityConstructions,
                                 const std::vector<std::string>& queue) const {
    const std::vector<RejectionReason> rejectionReasons =
        getRejectionReasons(cityConstructions, queue);

    const auto hooks = currentBaseUnitHooks();
    const logic::city::City* city =
        hooks.getCityConstructionsCity ? hooks.getCityConstructionsCity(cityConstructions) : nullptr;

    const unique::GameContext cityState =
        city != nullptr ? resolveCityState(hooks, *city) : unique::GameContext::emptyState();

    if (hasUnique(unique::UniqueType::ShowsWhenUnbuilable, cityState) &&
        std::none_of(rejectionReasons.begin(), rejectionReasons.end(),
                     [](const RejectionReason& r) { return r.isNeverVisible(); })) {
        return true;
    }

    if (std::none_of(rejectionReasons.begin(), rejectionReasons.end(),
                     [](const RejectionReason& r) { return !r.shouldShow; })) {
        return true;
    }

    if (city != nullptr && canBePurchasedWithAnyStat(*city) &&
        std::all_of(rejectionReasons.begin(), rejectionReasons.end(),
                    [](const RejectionReason& r) {
                        return r.type == RejectionReasonType::Unbuildable;
                    })) {
        return true;
    }

    return false;
}

std::vector<RejectionReason> BaseUnit::getRejectionReasons(
    const logic::city::CityConstructions& cityConstructions,
    const std::vector<std::string>& ownQueue) const {
    const auto hooks = currentBaseUnitHooks();
    const logic::city::City* city =
        hooks.getCityConstructionsCity ? hooks.getCityConstructionsCity(cityConstructions) : nullptr;
    if (city == nullptr) {
        return {};
    }
    const logic::civilization::Civilization* civ = resolveCityCiv(hooks, *city);
    if (civ == nullptr) {
        return {};
    }
    return getRejectionReasons(*civ, city, Counter<std::string>::zero(), &ownQueue);
}

std::vector<RejectionReason> BaseUnit::getRejectionReasons(
    const logic::civilization::Civilization& civ,
    const logic::city::City* city,
    const Counter<std::string>& additionalResources,
    const std::vector<std::string>* ownQueue) const {
    std::vector<RejectionReason> reasons;
    const auto hooks = currentBaseUnitHooks();

    const unique::GameContext stateForConditionals =
        city != nullptr ? resolveCityState(hooks, *city) : resolveCivState(hooks, civ);

    if (city != nullptr && isWaterUnit() && !(hooks.isCityNaval && hooks.isCityNaval(*city))) {
        reasons.push_back(
            RejectionReasonTypeUtil::toInstance(RejectionReasonType::WaterUnitsInCoastalCities));
    }

    for (const unique::Unique* uniqueObj :
         getMatchingUniques(unique::UniqueType::OnlyAvailable,
                            unique::GameContext::ignoreConditionalsContext())) {
        if (uniqueObj == nullptr) {
            continue;
        }
        auto subReasons = notMetRejections(*uniqueObj, civ, city, /*built=*/false);
        reasons.insert(reasons.end(),
                       std::make_move_iterator(subReasons.begin()),
                       std::make_move_iterator(subReasons.end()));
    }

    for (const unique::Unique* uniqueObj :
         getMatchingUniques(unique::UniqueType::CanOnlyBeBuiltWhen,
                            unique::GameContext::ignoreConditionalsContext())) {
        if (uniqueObj == nullptr) {
            continue;
        }
        auto subReasons = notMetRejections(*uniqueObj, civ, city, /*built=*/true);
        reasons.insert(reasons.end(),
                       std::make_move_iterator(subReasons.begin()),
                       std::make_move_iterator(subReasons.end()));
    }

    for (const unique::Unique* uniqueObj :
         getMatchingUniques(unique::UniqueType::Unavailable, stateForConditionals)) {
        if (uniqueObj != nullptr) {
            reasons.push_back(
                RejectionReasonTypeUtil::toInstance(RejectionReasonType::ShouldNotBeDisplayed));
        }
    }

    if (city != nullptr) {
        const int cityPopulation = hooks.getCityPopulation ? hooks.getCityPopulation(*city) : 0;
        for (const unique::Unique* uniqueObj :
             getMatchingUniques(unique::UniqueType::RequiresPopulation)) {
            if (uniqueObj != nullptr && !uniqueObj->params.empty() &&
                parseIntStrict(uniqueObj->params[0]) > cityPopulation) {
                reasons.push_back(RejectionReasonTypeUtil::toInstance(
                    RejectionReasonType::PopulationRequirement, uniqueObj->getDisplayText()));
            }
        }
    }

    for (const std::string& reqTech : requiredTechs()) {
        if (!resolveIsCivTechResearched(hooks, civ, reqTech)) {
            reasons.push_back(RejectionReasonTypeUtil::toInstance(
                RejectionReasonType::RequiresTech, reqTech + " not researched"));
        }
    }

    for (const std::string& obsTech : techsAtWhichNoLongerAvailable()) {
        if (resolveIsCivTechResearched(hooks, civ, obsTech)) {
            reasons.push_back(RejectionReasonTypeUtil::toInstance(
                RejectionReasonType::Obsoleted, "Obsolete by " + obsTech));
        }
    }

    if (uniqueTo.has_value() && !resolveCivMatchesFilter(hooks, civ, *uniqueTo, stateForConditionals)) {
        reasons.push_back(RejectionReasonTypeUtil::toInstance(
            RejectionReasonType::UniqueToOtherNation, "Unique to " + *uniqueTo));
    }

    if (hooks.getCivUniqueUnits) {
        const std::vector<const BaseUnit*> uniqueUnits = hooks.getCivUniqueUnits(civ);
        if (std::any_of(uniqueUnits.begin(), uniqueUnits.end(), [this](const BaseUnit* u) {
                return u != nullptr && u->replaces.has_value() && *u->replaces == name;
            })) {
            reasons.push_back(RejectionReasonTypeUtil::toInstance(
                RejectionReasonType::ReplacedByOurUnique, "Our unique unit replaces this"));
        }
    }

    bool disabledBySetting = false;
    if (hooks.isUnavailableBySettingsCached) {
        disabledBySetting = hooks.isUnavailableBySettingsCached(civ, *this);
    } else {
        const auto ctxHooks = unique::GameContext::getRuntimeHooks();
        if (ctxHooks.getCivGameInfo) {
            if (const logic::GameInfo* gameInfo = ctxHooks.getCivGameInfo(&civ);
                gameInfo != nullptr) {
                disabledBySetting = isUnavailableBySettings(*gameInfo);
            }
        }
    }
    if (disabledBySetting) {
        reasons.push_back(
            RejectionReasonTypeUtil::toInstance(RejectionReasonType::DisabledBySetting));
    }

    if (hasUnique(unique::UniqueType::Unbuildable, stateForConditionals)) {
        reasons.push_back(RejectionReasonTypeUtil::toInstance(RejectionReasonType::Unbuildable));
    }

    const bool isCityState =
        hooks.isCivCityState
            ? hooks.isCivCityState(civ)
            : (BaseUnitCost::getRuntimeHooks().isCivCityState
                   ? BaseUnitCost::getRuntimeHooks().isCivCityState(civ)
                   : false);
    const bool isOneCityChallenger =
        hooks.isCivOneCityChallenger ? hooks.isCivOneCityChallenger(civ) : false;
    if ((isCityState || isOneCityChallenger) &&
        hasUnique(unique::UniqueType::FoundCity,
                  unique::GameContext::ignoreConditionalsContext())) {
        reasons.push_back(
            RejectionReasonTypeUtil::toInstance(RejectionReasonType::NoSettlerForOneCityPlayers));
    }

    const auto maxBuildableUniques =
        getMatchingUniques(unique::UniqueType::MaxNumberBuildable, stateForConditionals);
    if (!maxBuildableUniques.empty() && hooks.countConstructedObjects) {
        const int constructedCount = hooks.countConstructedObjects(civ, *this, city, ownQueue);
        if (std::any_of(maxBuildableUniques.begin(), maxBuildableUniques.end(),
                        [constructedCount](const unique::Unique* u) {
                            return u != nullptr && !u->params.empty() &&
                                   constructedCount >= parseIntStrict(u->params[0]);
                        })) {
            reasons.push_back(
                RejectionReasonTypeUtil::toInstance(RejectionReasonType::MaxNumberBuildable));
        }
    }

    const bool isBarbarian = hooks.isCivBarbarian ? hooks.isCivBarbarian(civ) : false;
    if (!isBarbarian) { // Barbarians do not need resources
        Counter<std::string> civResources =
            hooks.getCivResourcesByName
                ? Counter<std::string>(hooks.getCivResourcesByName(civ))
                : Counter<std::string>{};
        civResources += additionalResources;

        for (const auto& [resource, requiredAmount] :
             getResourceRequirementsPerTurn(&stateForConditionals)) {
            const int availableAmount = civResources[resource];
            if (availableAmount < requiredAmount) {
                const std::string message =
                    getNeedMoreAmountString(resource, requiredAmount - availableAmount);
                reasons.push_back(RejectionReasonTypeUtil::toInstance(
                    RejectionReasonType::ConsumesResources, message));
            }
        }

        // If we have already paid the unit costs, we do not need to pay it again
        const int workDone =
            (city != nullptr && hooks.getCityWorkDone) ? hooks.getCityWorkDone(*city, name) : 0;
        if (city == nullptr || workDone == 0) {
            for (const auto& [resourceName, amount] :
                 getStockpiledResourceRequirements(stateForConditionals)) {
                const int availableResources =
                    city != nullptr
                        ? resolveCityAvailableResourceAmount(hooks, *city, resourceName)
                        : resolveCivResourceAmount(hooks, civ, resourceName);
                if (availableResources < amount) {
                    reasons.push_back(RejectionReasonTypeUtil::toInstance(
                        RejectionReasonType::ConsumesResources,
                        getNeedMoreAmountString(resourceName, amount - availableResources)));
                }
            }
        }
    }

    if (hooks.getCivMatchingUniques) {
        for (const unique::Unique* uniqueObj :
             hooks.getCivMatchingUniques(civ, unique::UniqueType::CannotBuildUnits,
                                         stateForConditionals)) {
            if (uniqueObj != nullptr && !uniqueObj->params.empty() &&
                matchesFilter(uniqueObj->params[0], &stateForConditionals)) {
                reasons.push_back(
                    RejectionReasonTypeUtil::toInstance(RejectionReasonType::CannotBeBuilt));
            }
        }
    }

    if (city != nullptr && isAirUnit() && !canUnitEnterTile(*city)) {
        // Not actually added to civ so does not require destroy
        reasons.push_back(
            RejectionReasonTypeUtil::toInstance(RejectionReasonType::NoPlaceToPutUnit));
    }

    return reasons;
}

bool BaseUnit::canUnitEnterTile(const logic::city::City& city) const {
    const auto hooks = currentBaseUnitHooks();
    if (hooks.canUnitEnterTile) {
        return hooks.canUnitEnterTile(*this, city);
    }
    if (hooks.createMapUnit && hooks.canMapUnitMoveToCityCenter) {
        logic::civilization::Civilization* civ =
            resolveCityCivMutable(hooks, const_cast<logic::city::City&>(city));
        if (civ != nullptr) {
            const auto fakeUnit = newMapUnit(*civ, NO_ID);
            if (fakeUnit != nullptr) {
                return hooks.canMapUnitMoveToCityCenter(*fakeUnit, city);
            }
        }
    }
    return true;
}

std::vector<RejectionReason> BaseUnit::notMetRejections(
    const unique::Unique& uniqueObj,
    const logic::civilization::Civilization& civ,
    const logic::city::City* city,
    bool built) const {
    std::vector<RejectionReason> reasons;
    const auto hooks = currentBaseUnitHooks();
    const unique::GameContext state =
        city != nullptr ? resolveCityState(hooks, *city) : resolveCivState(hooks, civ);

    for (const unique::Unique& conditional : uniqueObj.modifiers) {
        // Yield a rejection only when conditionals are NOT met
        if (unique::Conditionals::conditionalApplies(&uniqueObj, conditional, state)) {
            continue;
        }
        if (conditional.type == unique::UniqueType::ConditionalBuildingBuiltAmount &&
            conditional.params.size() >= 3) {
            const std::string building =
                hooks.getCivEquivalentBuildingName
                    ? hooks.getCivEquivalentBuildingName(civ, conditional.params[0])
                    : conditional.params[0];
            const int amount = parseIntStrict(conditional.params[1]);
            const std::string& cityFilter = conditional.params[2];

            int numberOfCities = 0;
            if (hooks.getCivCities) {
                for (logic::city::City* civCity : hooks.getCivCities(civ)) {
                    if (civCity != nullptr &&
                        resolveCityContainsBuildingOrEquivalent(hooks, *civCity, building) &&
                        resolveCityMatchesFilter(hooks, *civCity, cityFilter)) {
                        ++numberOfCities;
                    }
                }
            }
            if (numberOfCities < amount) {
                // Preserves exact upstream BaseUnit.kt formatting string
                reasons.push_back(RejectionReasonTypeUtil::toInstance(
                    RejectionReasonType::RequiresBuildingInSomeCities,
                    "Requires a [" + building + "] in at least [" + std::to_string(amount) +
                        "] cities (" + std::to_string(numberOfCities) + "/" +
                        std::to_string(numberOfCities) + ")"));
            }
        } else if (conditional.type == unique::UniqueType::ConditionalBuildingBuiltAll &&
                   conditional.params.size() >= 2) {
            const std::string building =
                hooks.getCivEquivalentBuildingName
                    ? hooks.getCivEquivalentBuildingName(civ, conditional.params[0])
                    : conditional.params[0];
            const std::string& cityFilter = conditional.params[1];

            std::vector<logic::city::City*> missingCities;
            if (hooks.getCivCities) {
                for (logic::city::City* civCity : hooks.getCivCities(civ)) {
                    if (civCity == nullptr) {
                        continue;
                    }
                    const bool isPuppet = hooks.isCityPuppet ? hooks.isCityPuppet(*civCity) : false;
                    if (resolveCityMatchesFilter(hooks, *civCity, cityFilter) && !isPuppet &&
                        !resolveCityContainsBuildingOrEquivalent(hooks, *civCity, building)) {
                        missingCities.push_back(civCity);
                    }
                }
            }
            if (!missingCities.empty()) {
                auto extraData =
                    std::make_shared<RejectionReason::RequiresBuildingInAllCitiesExtraData>(
                        building, std::move(missingCities));
                reasons.push_back(RejectionReasonTypeUtil::toInstance(
                    RejectionReasonType::RequiresBuildingInAllCities,
                    "Requires a [" + building + "] in all [" + cityFilter + "] cities",
                    RejectionReasonTypeUtil::shouldShow(
                        RejectionReasonType::RequiresBuildingInAllCities),
                    std::move(extraData)));
            }
        } else {
            if (built) {
                reasons.push_back(RejectionReasonTypeUtil::toInstance(
                    RejectionReasonType::CanOnlyBeBuiltInSpecificCities,
                    uniqueObj.getDisplayText()));
            } else {
                reasons.push_back(
                    RejectionReasonTypeUtil::toInstance(RejectionReasonType::ShouldNotBeDisplayed));
            }
        }
    }

    return reasons;
}

bool BaseUnit::isBuildable(const logic::civilization::Civilization& civInfo) const {
    return getRejectionReasons(civInfo).empty();
}

bool BaseUnit::isBuildable(const logic::city::CityConstructions& cityConstructions) const {
    return getRejectionReasons(cityConstructions).empty();
}

// ============================================================================
// Construction & bonuses
// ============================================================================

logic::map::mapunit::MapUnit* BaseUnit::construct(
    logic::city::CityConstructions& cityConstructions,
    std::optional<stats::Stat> boughtWith) const {
    const auto hooks = currentBaseUnitHooks();
    logic::city::City* city =
        hooks.getCityConstructionsCityMutable
            ? hooks.getCityConstructionsCityMutable(cityConstructions)
            : (hooks.getCityConstructionsCity
                   ? const_cast<logic::city::City*>(
                         hooks.getCityConstructionsCity(cityConstructions))
                   : nullptr);
    if (city == nullptr) {
        return nullptr;
    }

    logic::civilization::Civilization* civInfo = resolveCityCivMutable(hooks, *city);
    if (civInfo == nullptr || !hooks.addUnitToCity) {
        return nullptr;
    }

    logic::map::mapunit::MapUnit* unit = hooks.addUnitToCity(*this, *civInfo, *city);
    if (unit == nullptr) {
        // Could not place the unit, so there is actually no unit
        return nullptr;
    }

    // Movement penalty
    bool godMode = false;
    if (hooks.isCivGodMode) {
        godMode = hooks.isCivGodMode(*civInfo);
    } else {
        const auto ctxHooks = unique::GameContext::getRuntimeHooks();
        const auto condHooks = unique::Conditionals::getRuntimeHooks();
        if (ctxHooks.getCivGameInfo && condHooks.getGameInfoParameters) {
            if (const logic::GameInfo* gameInfo = ctxHooks.getCivGameInfo(civInfo);
                gameInfo != nullptr) {
                if (const metadata::GameParameters* params =
                        condHooks.getGameInfoParameters(*gameInfo);
                    params != nullptr) {
                    godMode = params->godMode;
                }
            }
        }
    }

    const bool canMoveImmediately =
        hooks.mapUnitHasUnique &&
        hooks.mapUnitHasUnique(*unit, unique::UniqueType::CanMoveImmediatelyOnceBought);

    if (boughtWith.has_value() && !godMode && !canMoveImmediately &&
        hooks.setMapUnitCurrentMovement) {
        hooks.setMapUnitCurrentMovement(*unit, 0.0f);
    }

    addConstructionBonuses(*unit, cityConstructions);
    return unit;
}

std::optional<std::string> BaseUnit::automaticallyUpgradedInProductionToUnitByTech(
    std::string_view techName) const {
    for (const std::string& obsTech : techsAtWhichAutoUpgradeInProduction()) {
        if (obsTech == techName) {
            return upgradesTo;
        }
    }
    return std::nullopt;
}

void BaseUnit::addConstructionBonuses(
    logic::map::mapunit::MapUnit& unit,
    const logic::city::CityConstructions& cityConstructions) const {
    const auto hooks = currentBaseUnitHooks();
    const logic::city::City* city =
        hooks.getCityConstructionsCity ? hooks.getCityConstructionsCity(cityConstructions) : nullptr;
    if (city == nullptr) {
        return;
    }

    const logic::civilization::Civilization* civInfo = resolveCityCiv(hooks, *city);
    const unique::GameContext cityState = resolveCityState(hooks, *city);

    int xp = 0;
    for (const unique::Unique* uniqueObj :
         resolveCityMatchingUniques(hooks, *city, unique::UniqueType::UnitStartingExperience,
                                    cityState)) {
        if (uniqueObj == nullptr || uniqueObj->params.size() < 3) {
            continue;
        }
        const bool unitMatches =
            hooks.mapUnitMatchesFilter && hooks.mapUnitMatchesFilter(unit, uniqueObj->params[0]);
        if (unitMatches && resolveCityMatchesInFilter(hooks, *city, uniqueObj->params[2])) {
            xp += parseIntStrict(uniqueObj->params[1]);
        }
    }
    if (hooks.setMapUnitPromotionsXp) {
        hooks.setMapUnitPromotionsXp(unit, xp);
    }

    const Ruleset* activeRuleset =
        (civInfo != nullptr && hooks.getCivRuleset) ? hooks.getCivRuleset(*civInfo) : ruleset_;
    const std::string unitTypeName =
        hooks.getMapUnitTypeName ? hooks.getMapUnitTypeName(unit) : unitType;

    for (const unique::Unique* uniqueObj :
         resolveCityMatchingUniques(hooks, *city, unique::UniqueType::UnitStartingPromotions,
                                    cityState)) {
        if (uniqueObj == nullptr || uniqueObj->params.size() < 3) {
            continue;
        }
        if (!resolveCityMatchesInFilter(hooks, *city, uniqueObj->params[1])) {
            continue;
        }

        const std::string& filter = uniqueObj->params[0];
        const std::string& promotionName = uniqueObj->params.back();

        bool isRelevantPromotion = false;
        if (filter == "relevant" && activeRuleset != nullptr) {
            const std::vector<const Promotion*> allPromos =
                resolveRulesetPromotions(hooks, *activeRuleset);
            isRelevantPromotion = std::any_of(
                allPromos.begin(),
                allPromos.end(),
                [&promotionName, &unitTypeName](const Promotion* promo) {
                    return promo != nullptr && promo->name == promotionName &&
                           gdx::contains(promo->unitTypes, unitTypeName);
                });
        }

        const bool unitMatches =
            hooks.mapUnitMatchesFilter && hooks.mapUnitMatchesFilter(unit, filter);
        if ((isRelevantPromotion || unitMatches) && hooks.addMapUnitPromotion) {
            hooks.addMapUnitPromotion(unit, promotionName, /*isFree=*/true);
        }
    }
}

const BaseUnit& BaseUnit::getReplacedUnit(const Ruleset& ruleset) const {
    if (!replaces.has_value()) {
        return *this;
    }
    const auto hooks = currentBaseUnitHooks();
    const BaseUnit* replaced = resolveRulesetUnit(hooks, ruleset, *replaces);
    if (replaced == nullptr) {
        throw std::out_of_range("Replaced unit not found in ruleset: " + *replaces);
    }
    return *replaced;
}

// ============================================================================
// Filter matching
// ============================================================================

bool BaseUnit::matchesFilter(std::string_view filter,
                             const unique::GameContext* state,
                             bool multiFilter) const {
    auto matchToken = [this, state](std::string_view token) -> bool {
        const std::string key(token);
        auto it = cachedMatchesFilterResult_.find(key);
        if (it == cachedMatchesFilterResult_.end()) {
            const bool matched = matchesSingleFilter(token, state);
            it = cachedMatchesFilterResult_.emplace(key, matched).first;
        }
        if (it->second) {
            return true;
        }
        if (state != nullptr) {
            return hasTagUnique(token, *state);
        }
        return hasTagUnique(token);
    };

    if (multiFilter) {
        return evalMultiFilter(filter, matchToken);
    }
    return matchToken(filter);
}

bool BaseUnit::matchesSingleFilter(std::string_view filter,
                                   const unique::GameContext* state) const {
    // All constant cases first for performance
    if (filter == "all" || filter == "All") {
        return true;
    }
    if (filter == "Melee") {
        return isMelee();
    }
    if (filter == "Ranged") {
        return isRanged();
    }
    if (filter == "Civilian") {
        return isCivilian();
    }
    if (filter == "Military") {
        return isMilitary();
    }
    if (filter == "Land") {
        return isLandUnit();
    }
    if (filter == "Water") {
        return isWaterUnit();
    }
    if (filter == "Air") {
        return isAirUnit();
    }
    if (filter == "non-air") {
        return !isAirUnit();
    }
    if (filter == "Nuclear Weapon") {
        return isNuclearWeapon();
    }
    if (filter == "Great Person") {
        return isGreatPerson();
    }
    if (filter == "Religious") {
        return hasUnique(unique::UniqueType::ReligiousUnit);
    }

    if (filter == unitType) {
        return true;
    }
    if (filter == name) {
        return true;
    }
    if (replaces.has_value() && filter == *replaces) {
        return true;
    }

    if (ruleset_ != nullptr) {
        const auto hooks = currentBaseUnitHooks();
        const auto condHooks = unique::Conditionals::getRuntimeHooks();
        for (const std::string& reqTech : requiredTechs()) {
            const tech::Technology* techObj = resolveRulesetTechnology(hooks, *ruleset_, reqTech);
            if (techObj == nullptr) {
                continue;
            }
            if (hooks.technologyMatchesFilter) {
                if (hooks.technologyMatchesFilter(*techObj, filter, state, /*multiFilter=*/false)) {
                    return true;
                }
            } else if (condHooks.technologyMatchesFilter) {
                if (condHooks.technologyMatchesFilter(*techObj, filter)) {
                    return true;
                }
            }
        }
    }

    // Deprecated adjective + " units" form: e.g. "military units" -> "Military" (invariant locale)
    if (gdx::str::endsWith(filter, " units")) {
        std::string normalized = gdx::str::toLower(gdx::str::removeSuffix(filter, " units"));
        if (!normalized.empty()) {
            normalized[0] =
                static_cast<char>(std::toupper(static_cast<unsigned char>(normalized[0])));
        }
        if (matchesFilter(normalized, nullptr, /*multiFilter=*/false)) {
            return true;
        }
    }

    return false;
}

// ============================================================================
// Classification, resources & force evaluation
// ============================================================================

bool BaseUnit::isCityFounder() const {
    return hasUnique(unique::UniqueType::FoundCity,
                     unique::GameContext::ignoreConditionalsContext());
}

bool BaseUnit::isGreatPerson() const {
    if (!isGreatPersonCache_.has_value()) {
        isGreatPersonCache_ = !getMatchingUniques(unique::UniqueType::GreatPerson).empty();
    }
    return *isGreatPersonCache_;
}

bool BaseUnit::isGreatPersonOfType(std::string_view typeName) const {
    for (const unique::Unique* uniqueObj : getMatchingUniques(unique::UniqueType::GreatPerson)) {
        if (uniqueObj != nullptr && !uniqueObj->params.empty() &&
            uniqueObj->params[0] == typeName) {
            return true;
        }
    }
    return false;
}

bool BaseUnit::isNuclearWeapon() const {
    return hasUnique(unique::UniqueType::NuclearWeapon,
                     unique::GameContext::ignoreConditionalsContext());
}

Counter<std::string> BaseUnit::getResourceRequirementsPerTurn(
    const unique::GameContext* state) const {
    Counter<std::string> resourceRequirements;
    if (requiredResource.has_value()) {
        resourceRequirements[*requiredResource] = 1;
    }
    const unique::GameContext& gameContext =
        state != nullptr ? *state : unique::GameContext::emptyState();
    for (const unique::Unique* uniqueObj :
         getMatchingUniques(unique::UniqueType::ConsumesResources, gameContext)) {
        if (uniqueObj != nullptr && uniqueObj->params.size() >= 2) {
            resourceRequirements.add(uniqueObj->params[1], parseIntStrict(uniqueObj->params[0]));
        }
    }
    return resourceRequirements;
}

bool BaseUnit::isLandUnit() const {
    if (!isLandUnitCache_.has_value()) {
        isLandUnitCache_ = type().isLandUnit();
    }
    return *isLandUnitCache_;
}

bool BaseUnit::isWaterUnit() const {
    if (!isWaterUnitCache_.has_value()) {
        isWaterUnitCache_ = type().isWaterUnit();
    }
    return *isWaterUnitCache_;
}

bool BaseUnit::isAirUnit() const {
    return type().isAirUnit();
}

bool BaseUnit::isProbablySiegeUnit() const {
    if (!isRanged()) {
        return false;
    }
    for (const unique::Unique* uniqueObj :
         getMatchingUniques(unique::UniqueType::Strength,
                            unique::GameContext::ignoreConditionalsContext())) {
        if (uniqueObj != nullptr && !uniqueObj->params.empty() &&
            parseIntStrict(uniqueObj->params[0]) > 0 &&
            uniqueObj->hasModifier(unique::UniqueType::ConditionalVsCity)) {
            return true;
        }
    }
    return false;
}

int BaseUnit::getForceEvaluation() const {
    if (cachedForceEvaluation_ < 0) {
        cachedForceEvaluation_ = evaluateForce();
    }
    return cachedForceEvaluation_;
}

int BaseUnit::evaluateForce() const {
    if (strength == 0 && rangedStrength == 0) {
        return 0;
    }

    float power = std::pow(static_cast<float>(strength), 1.5f);
    float rangedPower = std::pow(static_cast<float>(rangedStrength), 1.45f);

    // Value ranged naval units less
    if (ruleset_ != nullptr && isWaterUnit()) {
        rangedPower /= 2.0f;
    }
    if (rangedPower > 0.0f) {
        power = rangedPower;
    }

    // Replicates the formula from Civ V, which is a lower multiplier than probably intended.
    power = power * std::pow(static_cast<float>(movement), 0.3f);

    if (hasUnique(unique::UniqueType::SelfDestructs)) {
        power /= 2.0f;
    }
    if (isNuclearWeapon()) {
        power += 4000.0f;
    }

    // Collect all uniques from unit + ruleset/unitType + free starting promotions
    std::vector<const unique::Unique*> allUniques;
    if (ruleset_ != nullptr) {
        allUniques.reserve(rulesetUniqueObjects_.size());
        for (const unique::Unique& uniqueObj : rulesetUniqueObjects_) {
            allUniques.push_back(&uniqueObj);
        }
        const auto hooks = currentBaseUnitHooks();
        for (const std::string& promoName : promotions) {
            if (const Promotion* promo = resolveRulesetPromotion(hooks, *ruleset_, promoName);
                promo != nullptr) {
                for (const unique::Unique& promoUnique : promo->uniqueObjects()) {
                    allUniques.push_back(&promoUnique);
                }
            }
        }
    } else {
        for (const unique::Unique& uniqueObj : uniqueObjects()) {
            allUniques.push_back(&uniqueObj);
        }
    }

    // When we have multiple conditional strength bonuses, only the last/highest one counts
    float highestConditionalPowerBonus = 1.0f;

    for (const unique::Unique* uniqueObj : allUniques) {
        if (uniqueObj == nullptr || !uniqueObj->type.has_value()) {
            continue;
        }
        switch (*uniqueObj->type) {
            case unique::UniqueType::Strength: {
                if (uniqueObj->params.empty()) {
                    break;
                }
                const int amount = parseIntStrict(uniqueObj->params[0]);
                if (amount <= 0) {
                    continue;
                }
                if (uniqueObj->hasModifier(unique::UniqueType::ConditionalVsUnits)) {
                    // Bonus vs some units - a quarter of the bonus
                    highestConditionalPowerBonus = floatToPercent(static_cast<float>(amount) / 4.0f);
                } else if (std::any_of(uniqueObj->modifiers.begin(), uniqueObj->modifiers.end(),
                                       [](const unique::Unique& mod) {
                                           return mod.type == unique::UniqueType::ConditionalVsCity ||
                                                  mod.type == unique::UniqueType::ConditionalAttacking ||
                                                  mod.type == unique::UniqueType::ConditionalDefending ||
                                                  mod.type ==
                                                      unique::UniqueType::ConditionalFightingInTiles;
                                       })) {
                    // City Attack / Attack / Defense / Terrain or Feature - half the bonus
                    highestConditionalPowerBonus = floatToPercent(static_cast<float>(amount) / 2.0f);
                } else {
                    // Static bonus
                    highestConditionalPowerBonus = floatToPercent(static_cast<float>(amount));
                }
                break;
            }
            case unique::UniqueType::StrengthNearCapital: {
                if (!uniqueObj->params.empty()) {
                    const int amount = parseIntStrict(uniqueObj->params[0]);
                    if (amount > 0) {
                        power *= floatToPercent(static_cast<float>(amount) / 4.0f);
                    }
                }
                break;
            }
            case unique::UniqueType::MayParadrop: {
                // Paradrop - 25% bonus
                power *= 1.25f;
                break;
            }
            case unique::UniqueType::MustSetUp: {
                // Must set up - 20% penalty
                power /= 1.20f;
                break;
            }
            case unique::UniqueType::AdditionalAttacks: {
                // Extra attacks - 20% bonus per extra attack (if sufficient movement)
                if (!uniqueObj->params.empty()) {
                    const int additionalAttacks = parseIntStrict(uniqueObj->params[0]);
                    const bool isAir = ruleset_ != nullptr && isAirUnit();
                    const int limit = isAir ? std::numeric_limits<int>::max() : (movement - 1);
                    power *= floatToPercent(
                        20.0f * static_cast<float>(std::min(additionalAttacks, limit)));
                }
                break;
            }
            default:
                break;
        }
    }

    power *= highestConditionalPowerBonus;
    return static_cast<int>(power);
}

// ============================================================================
// Cloning, equality & JSON serialization
// ============================================================================

BaseUnit BaseUnit::clone() const {
    return BaseUnit(*this);
}

bool BaseUnit::equals(const BaseUnit& other) const {
    return equalsRulesetObject(other) &&
           cost == other.cost &&
           hurryCostModifier == other.hurryCostModifier &&
           requiredTech == other.requiredTech &&
           movement == other.movement &&
           strength == other.strength &&
           rangedStrength == other.rangedStrength &&
           religiousStrength == other.religiousStrength &&
           range == other.range &&
           interceptRange == other.interceptRange &&
           unitType == other.unitType &&
           requiredResource == other.requiredResource &&
           replacementTextForUniques == other.replacementTextForUniques &&
           promotions == other.promotions &&
           obsoleteTech == other.obsoleteTech &&
           upgradesTo == other.upgradesTo &&
           replaces == other.replaces &&
           uniqueTo == other.uniqueTo &&
           attackSound == other.attackSound;
}

nlohmann::json BaseUnit::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    writeToJson(j);
    return j;
}

void BaseUnit::writeToJson(nlohmann::json& j) const {
    RulesetObject::writeToJson(j);

    if (cost != -1) {
        j["cost"] = cost;
    }
    if (hurryCostModifier != 0) {
        j["hurryCostModifier"] = hurryCostModifier;
    }
    if (movement != 0) {
        j["movement"] = movement;
    }
    if (strength != 0) {
        j["strength"] = strength;
    }
    if (rangedStrength != 0) {
        j["rangedStrength"] = rangedStrength;
    }
    if (religiousStrength != 0) {
        j["religiousStrength"] = religiousStrength;
    }
    if (range != 2) {
        j["range"] = range;
    }
    if (interceptRange != 0) {
        j["interceptRange"] = interceptRange;
    }
    if (!unitType.empty()) {
        j["unitType"] = unitType;
    }
    if (requiredTech.has_value()) {
        j["requiredTech"] = *requiredTech;
    }
    if (requiredResource.has_value()) {
        j["requiredResource"] = *requiredResource;
    }
    if (!replacementTextForUniques.empty()) {
        j["replacementTextForUniques"] = replacementTextForUniques;
    }
    if (!promotions.empty()) {
        j["promotions"] = promotions.toVector();
    }
    if (obsoleteTech.has_value()) {
        j["obsoleteTech"] = *obsoleteTech;
    }
    if (upgradesTo.has_value()) {
        j["upgradesTo"] = *upgradesTo;
    }
    if (replaces.has_value()) {
        j["replaces"] = *replaces;
    }
    if (uniqueTo.has_value()) {
        j["uniqueTo"] = *uniqueTo;
    }
    if (attackSound.has_value()) {
        j["attackSound"] = *attackSound;
    }
}

void BaseUnit::loadFromJson(const nlohmann::json& j) {
    RulesetObject::loadFromJson(j);

    cost = -1;
    hurryCostModifier = 0;
    movement = 0;
    strength = 0;
    rangedStrength = 0;
    religiousStrength = 0;
    range = 2;
    interceptRange = 0;
    unitType.clear();
    requiredTech.reset();
    requiredResource.reset();
    replacementTextForUniques.clear();
    promotions.clear();
    obsoleteTech.reset();
    upgradesTo.reset();
    replaces.reset();
    uniqueTo.reset();
    attackSound.reset();

    ruleset_ = nullptr;
    rulesetUniqueObjects_.clear();
    rulesetUniqueMap_.clear();
    invalidateDerivedCaches();

    if (!j.is_object()) {
        return;
    }

    auto readInt = [&](const char* key, int& target, int fallback) {
        if (const auto it = j.find(key); it != j.end() && !it->is_null()) {
            target = parseJsonInt(*it, fallback);
        }
    };
    auto readString = [&](const char* key, std::string& target) {
        if (const auto it = j.find(key); it != j.end() && it->is_string()) {
            target = it->get<std::string>();
        }
    };
    auto readOptionalString = [&](const char* key, std::optional<std::string>& target) {
        if (const auto it = j.find(key); it != j.end() && it->is_string()) {
            target = it->get<std::string>();
        }
    };

    readInt("cost", cost, -1);
    readInt("hurryCostModifier", hurryCostModifier, 0);
    readInt("movement", movement, 0);
    readInt("strength", strength, 0);
    readInt("rangedStrength", rangedStrength, 0);
    readInt("religiousStrength", religiousStrength, 0);
    readInt("range", range, 2);
    readInt("interceptRange", interceptRange, 0);
    readString("unitType", unitType);
    readOptionalString("requiredTech", requiredTech);
    readOptionalString("requiredResource", requiredResource);
    readString("replacementTextForUniques", replacementTextForUniques);

    if (const auto it = j.find("promotions"); it != j.end() && it->is_array()) {
        for (const auto& elem : *it) {
            if (elem.is_string()) {
                promotions.insert(elem.get<std::string>());
            }
        }
    }

    readOptionalString("obsoleteTech", obsoleteTech);
    readOptionalString("upgradesTo", upgradesTo);
    readOptionalString("replaces", replaces);
    readOptionalString("uniqueTo", uniqueTo);
    readOptionalString("attackSound", attackSound);
}

BaseUnit BaseUnit::fromJson(const nlohmann::json& j) {
    BaseUnit result;
    result.loadFromJson(j);
    return result;
}

void BaseUnit::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(baseUnitHooksMutex());
    baseUnitHooksSlot() = std::move(hooks);
}

BaseUnit::RuntimeHooks BaseUnit::getRuntimeHooks() {
    return currentBaseUnitHooks();
}

void BaseUnit::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(baseUnitHooksMutex());
    baseUnitHooksSlot() = RuntimeHooks{};
}

void to_json(nlohmann::json& j, const BaseUnit& unit) {
    j = unit.toJson();
}

void from_json(const nlohmann::json& j, BaseUnit& unit) {
    unit.loadFromJson(j);
}

} // namespace unciv::models::ruleset::unit
