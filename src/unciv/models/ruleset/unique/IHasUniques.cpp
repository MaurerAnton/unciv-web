#include "unciv/models/ruleset/unique/IHasUniques.hpp"

#include "unciv/models/ruleset/tech/TechColumn.hpp"

#include <iterator>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::models::ruleset::unique {

namespace {

std::mutex& hasUniquesHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

IHasUniques::RuntimeHooks& hasUniquesHooksSlot() {
    static IHasUniques::RuntimeHooks hooks;
    return hooks;
}

IHasUniques::RuntimeHooks currentHasUniquesHooks() {
    std::lock_guard<std::mutex> lock(hasUniquesHooksMutex());
    return hasUniquesHooksSlot();
}

float stringToPercent(std::string_view text) {
    const auto parsed = gdx::str::toFloatOrNull(text);
    if (!parsed.has_value()) {
        throw std::invalid_argument("Invalid percentage value: " + std::string(text));
    }
    return 1.0f + (*parsed / 100.0f);
}

bool evaluateConditionalWithHooks(const IHasUniques::RuntimeHooks& hooks,
                                  const Unique* unique,
                                  const Unique& conditional,
                                  const GameContext& gameContext) {
    if (hooks.conditionalApplies) {
        return hooks.conditionalApplies(unique, conditional, gameContext);
    }
    return Unique::evaluateConditional(unique, conditional, gameContext);
}

} // namespace

void IHasUniques::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(hasUniquesHooksMutex());
    hasUniquesHooksSlot() = std::move(hooks);
}

IHasUniques::RuntimeHooks IHasUniques::getRuntimeHooks() {
    return currentHasUniquesHooks();
}

void IHasUniques::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(hasUniquesHooksMutex());
    hasUniquesHooksSlot() = RuntimeHooks{};
}

IHasUniques::IHasUniques(const IHasUniques& other)
    : stats::INamed(other),
      uniques(other.uniques),
      uniqueObjectsCache_(std::nullopt),
      uniqueMapCache_(std::nullopt) {}

IHasUniques& IHasUniques::operator=(const IHasUniques& other) {
    if (this != &other) {
        stats::INamed::operator=(other);
        uniques = other.uniques;
        invalidateUniqueCaches();
    }
    return *this;
}

IHasUniques::IHasUniques(IHasUniques&& other) noexcept
    : stats::INamed(std::move(other)),
      uniques(std::move(other.uniques)),
      uniqueObjectsCache_(std::nullopt),
      uniqueMapCache_(std::nullopt) {
    other.invalidateUniqueCaches();
}

IHasUniques& IHasUniques::operator=(IHasUniques&& other) noexcept {
    if (this != &other) {
        stats::INamed::operator=(std::move(other));
        uniques = std::move(other.uniques);
        invalidateUniqueCaches();
        other.invalidateUniqueCaches();
    }
    return *this;
}

const std::vector<Unique>& IHasUniques::uniqueObjects() const {
    if (!uniqueObjectsCache_.has_value()) {
        uniqueObjectsCache_.emplace(uniqueObjectsProvider());
    }
    return *uniqueObjectsCache_;
}

const UniqueMap& IHasUniques::uniqueMap() const {
    if (!uniqueMapCache_.has_value()) {
        uniqueMapCache_.emplace(uniqueMapProvider());
    }
    return *uniqueMapCache_;
}

void IHasUniques::invalidateUniqueCaches() const noexcept {
    uniqueObjectsCache_.reset();
    uniqueMapCache_.reset();
}

std::vector<Unique> IHasUniques::uniqueObjectsProvider() const {
    return uniqueObjectsProvider(uniques);
}

UniqueMap IHasUniques::uniqueMapProvider() const {
    return uniqueMapProvider(uniqueObjects());
}

std::vector<Unique> IHasUniques::uniqueObjectsProvider(
    const std::vector<std::string>& rawUniques) const {
    if (rawUniques.empty()) {
        return {};
    }
    const UniqueTarget target = getUniqueTarget();
    std::vector<Unique> result;
    result.reserve(rawUniques.size());
    for (const std::string& uniqueText : rawUniques) {
        result.emplace_back(uniqueText, target, name);
    }
    return result;
}

UniqueMap IHasUniques::uniqueMapProvider(const std::vector<Unique>& objects) {
    UniqueMap newUniqueMap;
    if (!objects.empty()) {
        newUniqueMap.addUniques(objects);
    }
    return newUniqueMap;
}

std::vector<const Unique*> IHasUniques::getMatchingUniques(UniqueType uniqueType,
                                                           const GameContext& state) const {
    return uniqueMap().getMatchingUniques(uniqueType, state);
}

std::vector<const Unique*> IHasUniques::getMatchingTagUniques(std::string_view uniqueTag,
                                                              const GameContext& state) const {
    return uniqueMap().getMatchingTagUniques(uniqueTag, state);
}

bool IHasUniques::hasUnique(UniqueType uniqueType) const {
    return uniqueMap().hasMatchingUnique(uniqueType, GameContext::emptyState());
}

bool IHasUniques::hasUnique(UniqueType uniqueType, const GameContext& state) const {
    return uniqueMap().hasMatchingUnique(uniqueType, state);
}

bool IHasUniques::hasUnique(UniqueType uniqueType, const GameContext* state) const {
    return uniqueMap().hasMatchingUnique(
        uniqueType, state != nullptr ? *state : GameContext::emptyState());
}

bool IHasUniques::hasTagUnique(std::string_view uniqueTag) const {
    return uniqueMap().hasTagUnique(uniqueTag);
}

bool IHasUniques::hasTagUnique(std::string_view uniqueTag, const GameContext& state) const {
    return uniqueMap().hasMatchingTagUnique(uniqueTag, state);
}

bool IHasUniques::hasTagUnique(std::string_view uniqueTag, const GameContext* state) const {
    return uniqueMap().hasMatchingTagUnique(
        uniqueTag, state != nullptr ? *state : GameContext::emptyState());
}

bool IHasUniques::hasUniquesMentioning(std::string_view targetName) const {
    for (const Unique& unique : uniqueObjects()) {
        for (const std::string& param : unique.params) {
            if (param == targetName) {
                return true;
            }
        }
    }
    return false;
}

std::vector<std::string> IHasUniques::techsRequiredByUniques() const {
    std::vector<const Unique*> availabilityUniques =
        getMatchingUniques(UniqueType::OnlyAvailable, GameContext::ignoreConditionalsContext());
    const std::vector<const Unique*> canOnlyBeBuiltUniques =
        getMatchingUniques(UniqueType::CanOnlyBeBuiltWhen, GameContext::ignoreConditionalsContext());
    availabilityUniques.insert(availabilityUniques.end(),
                               canOnlyBeBuiltUniques.begin(),
                               canOnlyBeBuiltUniques.end());

    std::vector<std::string> result;
    for (const Unique* unique : availabilityUniques) {
        if (unique == nullptr) {
            continue;
        }
        // Currently an OnlyAvailableWhen can have multiple conditionals, implicitly a conjunction.
        // Therefore, if any of its several conditionals is a ConditionalTech, then that tech is required.
        for (const Unique& modifier : unique->modifiers) {
            if (modifier.type == UniqueType::ConditionalTech && !modifier.params.empty()) {
                result.push_back(modifier.params[0]);
            }
        }
    }
    return result;
}

std::vector<std::string> IHasUniques::legacyRequiredTechs() const {
    return {};
}

std::vector<std::string> IHasUniques::requiredTechs() const {
    std::vector<std::string> result = legacyRequiredTechs();
    std::vector<std::string> fromUniques = techsRequiredByUniques();
    result.insert(result.end(),
                  std::make_move_iterator(fromUniques.begin()),
                  std::make_move_iterator(fromUniques.end()));
    return result;
}

std::vector<const tech::Technology*> IHasUniques::requiredTechnologies(
    const Ruleset& ruleset) const {
    const auto hooks = currentHasUniquesHooks();
    const std::vector<std::string> techNames = requiredTechs();
    std::vector<const tech::Technology*> result;
    result.reserve(techNames.size());
    for (const std::string& techName : techNames) {
        if (hooks.getRulesetTechnology) {
            result.push_back(hooks.getRulesetTechnology(ruleset, techName));
        } else {
            result.push_back(nullptr);
        }
    }
    return result;
}

const tech::Era* IHasUniques::era(const Ruleset& ruleset) const {
    const auto hooks = currentHasUniquesHooks();
    const std::vector<const tech::Technology*> reqTechs = requiredTechnologies(ruleset);
    if (reqTechs.empty()) {
        return nullptr;
    }

    bool hasMax = false;
    const tech::Era* maxEra = nullptr;
    int maxEraNumber = 0;

    for (const tech::Technology* techPtr : reqTechs) {
        std::optional<std::string> eraName;
        if (techPtr != nullptr && hooks.getTechnologyEraName) {
            eraName = hooks.getTechnologyEraName(*techPtr);
        }
        const tech::Era* candidateEra = nullptr;
        if (eraName.has_value() && hooks.getRulesetEra) {
            candidateEra = hooks.getRulesetEra(ruleset, *eraName);
        }
        const int candidateEraNumber =
            (candidateEra != nullptr && hooks.getEraNumber) ? hooks.getEraNumber(*candidateEra) : 0;

        if (!hasMax || candidateEraNumber > maxEraNumber) {
            hasMax = true;
            maxEra = candidateEra;
            maxEraNumber = candidateEraNumber;
        }
    }

    return maxEra;
}

const tech::TechColumn* IHasUniques::techColumn(const Ruleset& ruleset) const {
    const auto hooks = currentHasUniquesHooks();
    const std::vector<const tech::Technology*> reqTechs = requiredTechnologies(ruleset);

    const tech::TechColumn* maxColumn = nullptr;
    for (const tech::Technology* techPtr : reqTechs) {
        if (techPtr == nullptr || !hooks.getTechnologyColumn) {
            continue;
        }
        const tech::TechColumn* col = hooks.getTechnologyColumn(*techPtr);
        if (col == nullptr) {
            continue;
        }
        if (maxColumn == nullptr || col->columnNumber > maxColumn->columnNumber) {
            maxColumn = col;
        }
    }
    return maxColumn;
}

bool IHasUniques::availableInEra(const Ruleset& ruleset, const std::string& requestedEra) const {
    const tech::Era* eraAvailable = era(ruleset);
    if (eraAvailable == nullptr) {
        return true; // No technologies are required, so available in the starting era.
    }
    const auto hooks = currentHasUniquesHooks();
    if (!hooks.getRulesetEra || !hooks.getEraNumber) {
        return false;
    }
    const tech::Era* requestedEraObj = hooks.getRulesetEra(ruleset, requestedEra);
    if (requestedEraObj == nullptr) {
        throw std::out_of_range("Requested era not found in ruleset: " + requestedEra);
    }
    return hooks.getEraNumber(*eraAvailable) <= hooks.getEraNumber(*requestedEraObj);
}

bool IHasUniques::isPersonalityFilterable() const {
    return false;
}

bool IHasUniques::matchesPersonalityFilter(const std::string& filter,
                                           const GameContext& gameContext) const {
    (void)filter;
    (void)gameContext;
    return false;
}

float IHasUniques::getWeightForAiDecision(const GameContext& gameContext) const {
    float weight = 1.0f;
    for (const Unique* unique : getMatchingUniques(UniqueType::AiChoiceWeight, gameContext)) {
        if (unique != nullptr && !unique->params.empty()) {
            weight *= stringToPercent(unique->params[0]);
        }
    }

    const auto hooks = currentHasUniquesHooks();
    const bool isUnitOrBuilding =
        isPersonalityFilterable() ||
        (hooks.isBaseUnitOrBuilding && hooks.isBaseUnitOrBuilding(*this));
    if (!isUnitOrBuilding) {
        return weight;
    }

    if (gameContext.civInfo == nullptr || !hooks.getCivPersonality ||
        !hooks.getPersonalityMatchingUniques) {
        return weight;
    }

    const nation::Personality* personality = hooks.getCivPersonality(*gameContext.civInfo);
    if (personality == nullptr) {
        return weight;
    }

    for (const Unique* unique :
         hooks.getPersonalityMatchingUniques(*personality, UniqueType::PersonalityAiWeight,
                                             gameContext)) {
        if (unique == nullptr || unique->params.size() < 2) {
            continue;
        }
        const float factor = stringToPercent(unique->params[0]);
        const bool matched =
            matchesPersonalityFilter(unique->params[1], gameContext) ||
            (hooks.matchesBaseUnitOrBuildingFilter &&
             hooks.matchesBaseUnitOrBuildingFilter(*this, unique->params[1], gameContext));
        if (matched) {
            weight *= factor;
        }
    }

    return weight;
}

bool IHasUniques::isAvailable(const GameContext& gameContext) const {
    const std::vector<const Unique*> onlyAvailableUniques =
        getMatchingUniques(UniqueType::OnlyAvailable, GameContext::ignoreConditionalsContext());
    for (const Unique* unique : onlyAvailableUniques) {
        if (unique != nullptr && !unique->conditionalsApply(gameContext)) {
            return false;
        }
    }
    return getMatchingUniques(UniqueType::Unavailable, gameContext).empty();
}

bool IHasUniques::isUnavailableBySettings(const logic::GameInfo& gameInfo) const {
    GameContext::Params params;
    params.gameInfo = const_cast<logic::GameInfo*>(&gameInfo);
    const GameContext gameContext(params);

    const auto hooks = currentHasUniquesHooks();

    for (const Unique* unique :
         getMatchingUniques(UniqueType::Unavailable, GameContext::ignoreConditionalsContext())) {
        if (unique == nullptr) {
            continue;
        }
        for (const Unique& modifier : unique->modifiers) {
            if (modifier.type.has_value() && isGameBasedConditional(*modifier.type) &&
                evaluateConditionalWithHooks(hooks, nullptr, modifier, gameContext)) {
                return true;
            }
        }
    }

    for (const Unique* unique :
         getMatchingUniques(UniqueType::OnlyAvailable, GameContext::ignoreConditionalsContext())) {
        if (unique == nullptr) {
            continue;
        }
        for (const Unique& modifier : unique->modifiers) {
            if (modifier.type.has_value() && isGameBasedConditional(*modifier.type) &&
                !evaluateConditionalWithHooks(hooks, nullptr, modifier, gameContext)) {
                return true;
            }
        }
    }

    return false;
}

bool IHasUniques::isHiddenFromCivilopedia(const logic::GameInfo* gameInfo,
                                          const Ruleset* ruleset) const {
    GameContext::Params params;
    params.gameInfo = const_cast<logic::GameInfo*>(gameInfo);
    if (hasUnique(UniqueType::HiddenFromCivilopedia, GameContext(params))) {
        return true;
    }
    if (gameInfo != nullptr && isUnavailableBySettings(*gameInfo)) {
        return true;
    }
    if (gameInfo == nullptr && ruleset != nullptr) {
        const auto hooks = currentHasUniquesHooks();
        const bool hasReligion = hooks.rulesetHasBeliefs ? hooks.rulesetHasBeliefs(*ruleset) : false;
        if (shouldBeHiddenIfNoGameLoaded(
                hasReligion,
                UniqueType::ConditionalReligionEnabled,
                UniqueType::ConditionalReligionDisabled)) {
            return true;
        }

        const bool hasEspionage =
            hooks.rulesetHasEspionageSpyNames ? hooks.rulesetHasEspionageSpyNames(*ruleset) : false;
        if (shouldBeHiddenIfNoGameLoaded(
                hasEspionage,
                UniqueType::ConditionalEspionageEnabled,
                UniqueType::ConditionalEspionageDisabled)) {
            return true;
        }
    }
    return false;
}

bool IHasUniques::isHiddenFromCivilopedia(const Ruleset& ruleset) const {
    const auto hooks = currentHasUniquesHooks();
    const logic::GameInfo* currentGameInfo =
        hooks.getCurrentGameInfoOrNull ? hooks.getCurrentGameInfoOrNull() : nullptr;
    return isHiddenFromCivilopedia(currentGameInfo, &ruleset);
}

bool IHasUniques::shouldBeHiddenIfNoGameLoaded(bool hasFeature,
                                               UniqueType enabler,
                                               UniqueType disabler) const {
    for (const Unique* unique :
         getMatchingUniques(UniqueType::OnlyAvailable, GameContext::ignoreConditionalsContext())) {
        if (unique == nullptr) {
            continue;
        }
        if (unique->hasModifier(enabler)) {
            return !hasFeature;
        }
        if (unique->hasModifier(disabler)) {
            return hasFeature;
        }
    }
    for (const Unique* unique :
         getMatchingUniques(UniqueType::Unavailable, GameContext::ignoreConditionalsContext())) {
        if (unique == nullptr) {
            continue;
        }
        if (unique->hasModifier(enabler)) {
            return hasFeature;
        }
        if (unique->hasModifier(disabler)) {
            return !hasFeature;
        }
    }
    return false;
}

const gdx::OrderedSet<UniqueType>& IHasUniques::gameBasedConditionals() {
    static const gdx::OrderedSet<UniqueType> kSet = {
        UniqueType::ConditionalVictoryDisabled,
        UniqueType::ConditionalVictoryEnabled,
        UniqueType::ConditionalSpeed,
        UniqueType::ConditionalDifficulty,
        UniqueType::ConditionalDifficultyOrHigher,
        UniqueType::ConditionalDifficultyOrLower,
        UniqueType::ConditionalReligionEnabled,
        UniqueType::ConditionalReligionDisabled,
        UniqueType::ConditionalEspionageEnabled,
        UniqueType::ConditionalEspionageDisabled
    };
    return kSet;
}

bool IHasUniques::isGameBasedConditional(UniqueType type) noexcept {
    switch (type) {
        case UniqueType::ConditionalVictoryDisabled:
        case UniqueType::ConditionalVictoryEnabled:
        case UniqueType::ConditionalSpeed:
        case UniqueType::ConditionalDifficulty:
        case UniqueType::ConditionalDifficultyOrHigher:
        case UniqueType::ConditionalDifficultyOrLower:
        case UniqueType::ConditionalReligionEnabled:
        case UniqueType::ConditionalReligionDisabled:
        case UniqueType::ConditionalEspionageEnabled:
        case UniqueType::ConditionalEspionageDisabled:
            return true;
        default:
            return false;
    }
}

} // namespace unciv::models::ruleset::unique
