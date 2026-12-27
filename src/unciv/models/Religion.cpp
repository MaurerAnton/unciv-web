#include "unciv/models/Religion.hpp"

#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActionModifiers.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"

#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::models {

namespace {

using ruleset::Belief;
using ruleset::BeliefType;
using ruleset::BeliefTypeUtil;
using ruleset::Ruleset;
using ruleset::unique::Conditionals;
using ruleset::unique::GameContext;
using ruleset::unique::Unique;
using ruleset::unique::UniqueMap;
using ruleset::unique::UniqueTriggerActivation;
using ruleset::unique::UniqueType;

// MultiFilter evaluation mirroring com.unciv.logic.MultiFilter 1:1.
constexpr char kAndPrefixChar = '{';
constexpr std::string_view kAndSeparator = "} {";
constexpr char kAndSuffixChar = '}';
constexpr std::string_view kNotPrefix = "non-[";
constexpr char kNotSuffixChar = ']';

bool isMultiFilterAnd(std::string_view input) noexcept {
    return !input.empty() &&
           input.front() == kAndPrefixChar &&
           input.back() == kAndSuffixChar &&
           input.find(kAndSeparator) != std::string_view::npos;
}

bool isMultiFilterNot(std::string_view input) noexcept {
    return input.size() >= kNotPrefix.size() + 1 &&
           input.back() == kNotSuffixChar &&
           input.substr(0, kNotPrefix.size()) == kNotPrefix;
}

template <typename FilterFn>
bool evalMultiFilter(std::string_view input, const FilterFn& filterFunction) {
    if (isMultiFilterAnd(input)) {
        const std::string_view inner = input.substr(1, input.size() - 2);
        std::size_t pos = 0;
        while (pos <= inner.size()) {
            const std::size_t sep = inner.find(kAndSeparator, pos);
            if (sep == std::string_view::npos) {
                return evalMultiFilter(inner.substr(pos), filterFunction);
            }
            if (!evalMultiFilter(inner.substr(pos, sep - pos), filterFunction)) {
                return false;
            }
            pos = sep + kAndSeparator.size();
        }
        return true;
    }
    if (isMultiFilterNot(input)) {
        const std::string_view inner =
            input.substr(kNotPrefix.size(), input.size() - kNotPrefix.size() - 1);
        return !evalMultiFilter(inner, filterFunction);
    }
    return filterFunction(input);
}

std::mutex& religionHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

Religion::RuntimeHooks& religionHooksSlot() {
    static Religion::RuntimeHooks hooks;
    return hooks;
}

Religion::RuntimeHooks currentReligionHooks() {
    std::lock_guard<std::mutex> lock(religionHooksMutex());
    return religionHooksSlot();
}

const Ruleset* resolveGameInfoRuleset(const Religion::RuntimeHooks& hooks,
                                      const logic::GameInfo& gameInfo) {
    if (hooks.getGameInfoRuleset) {
        return hooks.getGameInfoRuleset(gameInfo);
    }
    if (const auto tileHooks = logic::map::tile::Tile::getRuntimeHooks();
        tileHooks.getGameInfoRuleset) {
        return tileHooks.getGameInfoRuleset(gameInfo);
    }
    if (const auto unitHooks = logic::map::mapunit::MapUnit::getRuntimeHooks();
        unitHooks.getGameInfoRuleset) {
        return unitHooks.getGameInfoRuleset(gameInfo);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.getGameInfoRuleset) {
        return condHooks.getGameInfoRuleset(gameInfo);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getGameInfoRuleset) {
        return triggerHooks.getGameInfoRuleset(&gameInfo);
    }
    if (const auto actionHooks = logic::map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.getGameInfoRuleset) {
        return actionHooks.getGameInfoRuleset(gameInfo);
    }
    return nullptr;
}

logic::civilization::Civilization* resolveGameInfoCivilization(
    const Religion::RuntimeHooks& hooks,
    logic::GameInfo& gameInfo,
    const std::string& civName) {
    if (hooks.getGameInfoCivilization) {
        return hooks.getGameInfoCivilization(gameInfo, civName);
    }
    if (const auto tileHooks = logic::map::tile::Tile::getRuntimeHooks();
        tileHooks.getGameInfoCivilization) {
        return tileHooks.getGameInfoCivilization(gameInfo, civName);
    }
    if (const auto unitHooks = logic::map::mapunit::MapUnit::getRuntimeHooks();
        unitHooks.getGameInfoCivilization) {
        return unitHooks.getGameInfoCivilization(gameInfo, civName);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivilizationOrNull) {
        return triggerHooks.getCivilizationOrNull(&gameInfo, civName);
    }
    return nullptr;
}

std::string resolveCivId(const Religion::RuntimeHooks& hooks,
                         const logic::civilization::Civilization& civ) {
    if (hooks.getCivId) {
        return hooks.getCivId(civ);
    }
    if (const auto tileHooks = logic::map::tile::Tile::getRuntimeHooks(); tileHooks.getCivId) {
        return tileHooks.getCivId(civ);
    }
    if (const auto unitHooks = logic::map::mapunit::MapUnit::getRuntimeHooks(); unitHooks.getCivId) {
        return unitHooks.getCivId(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks(); triggerHooks.getCivId) {
        return triggerHooks.getCivId(&civ);
    }
    if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getCivId) {
        if (auto id = ctxHooks.getCivId(&civ)) {
            return *id;
        }
    }
    return {};
}

bool resolveCivKnows(const Religion::RuntimeHooks& hooks,
                     const logic::civilization::Civilization& civ,
                     const logic::civilization::Civilization& other) {
    if (hooks.civKnowsCiv) {
        return hooks.civKnowsCiv(civ, other);
    }
    if (const auto tileHooks = logic::map::tile::Tile::getRuntimeHooks(); tileHooks.civKnowsCiv) {
        return tileHooks.civKnowsCiv(civ, other);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.civKnowsCiv) {
        return triggerHooks.civKnowsCiv(&civ, &other);
    }
    return false;
}

bool resolveCivAtWar(const Religion::RuntimeHooks& hooks,
                     const logic::civilization::Civilization& civ,
                     const logic::civilization::Civilization& other) {
    if (hooks.isCivAtWarWith) {
        return hooks.isCivAtWarWith(civ, other);
    }
    if (const auto tileHooks = logic::map::tile::Tile::getRuntimeHooks();
        tileHooks.isCivAtWarWith) {
        return tileHooks.isCivAtWarWith(civ, other);
    }
    if (const auto unitHooks = logic::map::mapunit::MapUnit::getRuntimeHooks();
        unitHooks.isCivAtWarWith) {
        return unitHooks.isCivAtWarWith(civ, other);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.isCivAtWarWith) {
        return triggerHooks.isCivAtWarWith(&civ, &other);
    }
    return false;
}

void readStringSetFromJson(const nlohmann::json& j, gdx::OrderedSet<std::string>& out) {
    out.clear();
    const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(j);
    if (unwrapped.is_array()) {
        for (const auto& elem : unwrapped) {
            const nlohmann::json& item = unciv::json::detail::unwrapGdxValue(elem);
            if (item.is_string()) {
                out.insert(item.get<std::string>());
            }
        }
    } else if (unwrapped.is_object()) {
        if (const auto itemsIt = unwrapped.find("items");
            itemsIt != unwrapped.end() && itemsIt->is_array()) {
            for (const auto& elem : *itemsIt) {
                const nlohmann::json& item = unciv::json::detail::unwrapGdxValue(elem);
                if (item.is_string()) {
                    out.insert(item.get<std::string>());
                }
            }
        }
    }
}

} // namespace

// ============================================================================
// Lifecycle
// ============================================================================

Religion::Religion(std::string nameValue,
                   logic::GameInfo& gameInfoRef,
                   logic::civilization::Civilization& foundingCivRef,
                   int foundingTurnValue)
    : Religion(std::move(nameValue), &gameInfoRef, &foundingCivRef, foundingTurnValue) {}

Religion::Religion(std::string nameValue,
                   logic::GameInfo* gameInfoPtr,
                   logic::civilization::Civilization* foundingCivPtr,
                   int foundingTurnValue)
    : INamed(std::move(nameValue)),
      foundingTurn(foundingTurnValue),
      gameInfo(gameInfoPtr),
      foundingCivCache_(foundingCivPtr) {
    if (foundingCivPtr != nullptr) {
        foundingCivName_ = resolveCivId(currentReligionHooks(), *foundingCivPtr);
    }
}

Religion::Religion(std::string nameValue,
                   logic::GameInfo& gameInfoRef,
                   std::string foundingCivNameValue,
                   int foundingTurnValue)
    : Religion(std::move(nameValue), &gameInfoRef, std::move(foundingCivNameValue), foundingTurnValue) {}

Religion::Religion(std::string nameValue,
                   logic::GameInfo* gameInfoPtr,
                   std::string foundingCivNameValue,
                   int foundingTurnValue)
    : INamed(std::move(nameValue)),
      foundingTurn(foundingTurnValue),
      gameInfo(gameInfoPtr),
      foundingCivName_(std::move(foundingCivNameValue)) {}

Religion::Religion(const Religion& other)
    : INamed(other),
      displayName(other.displayName),
      foundingTurn(other.foundingTurn),
      founderBeliefUniqueMap(other.founderBeliefUniqueMap),
      followerBeliefUniqueMap(other.followerBeliefUniqueMap),
      gameInfo(other.gameInfo),
      founderBeliefs_(other.founderBeliefs_),
      followerBeliefs_(other.followerBeliefs_),
      foundingCivName_(other.foundingCivName_),
      foundingCivCache_(other.foundingCivCache_),
      buildingsPurchasableByBeliefsCache_(std::nullopt) {}

Religion& Religion::operator=(const Religion& other) {
    if (this == &other) {
        return *this;
    }
    INamed::operator=(other);
    displayName = other.displayName;
    foundingTurn = other.foundingTurn;
    founderBeliefUniqueMap = other.founderBeliefUniqueMap;
    followerBeliefUniqueMap = other.followerBeliefUniqueMap;
    gameInfo = other.gameInfo;
    founderBeliefs_ = other.founderBeliefs_;
    followerBeliefs_ = other.followerBeliefs_;
    foundingCivName_ = other.foundingCivName_;
    foundingCivCache_ = other.foundingCivCache_;
    buildingsPurchasableByBeliefsCache_.reset();
    return *this;
}

Religion::Religion(Religion&& other) noexcept
    : INamed(std::move(other)),
      displayName(std::move(other.displayName)),
      foundingTurn(other.foundingTurn),
      founderBeliefUniqueMap(std::move(other.founderBeliefUniqueMap)),
      followerBeliefUniqueMap(std::move(other.followerBeliefUniqueMap)),
      gameInfo(other.gameInfo),
      founderBeliefs_(std::move(other.founderBeliefs_)),
      followerBeliefs_(std::move(other.followerBeliefs_)),
      foundingCivName_(std::move(other.foundingCivName_)),
      foundingCivCache_(other.foundingCivCache_),
      buildingsPurchasableByBeliefsCache_(std::move(other.buildingsPurchasableByBeliefsCache_)) {
    other.gameInfo = nullptr;
    other.foundingCivCache_ = nullptr;
}

Religion& Religion::operator=(Religion&& other) noexcept {
    if (this == &other) {
        return *this;
    }
    INamed::operator=(std::move(other));
    displayName = std::move(other.displayName);
    foundingTurn = other.foundingTurn;
    founderBeliefUniqueMap = std::move(other.founderBeliefUniqueMap);
    followerBeliefUniqueMap = std::move(other.followerBeliefUniqueMap);
    gameInfo = other.gameInfo;
    founderBeliefs_ = std::move(other.founderBeliefs_);
    followerBeliefs_ = std::move(other.followerBeliefs_);
    foundingCivName_ = std::move(other.foundingCivName_);
    foundingCivCache_ = other.foundingCivCache_;
    buildingsPurchasableByBeliefsCache_ = std::move(other.buildingsPurchasableByBeliefsCache_);
    other.gameInfo = nullptr;
    other.foundingCivCache_ = nullptr;
    return *this;
}

// ============================================================================
// Property accessors
// ============================================================================

logic::civilization::Civilization* Religion::foundingCivPtr() const {
    if (foundingCivCache_ == nullptr && gameInfo != nullptr) {
        foundingCivCache_ =
            resolveGameInfoCivilization(currentReligionHooks(), *gameInfo, foundingCivName_);
    }
    return foundingCivCache_;
}

logic::civilization::Civilization& Religion::foundingCiv() const {
    logic::civilization::Civilization* civ = foundingCivPtr();
    if (civ == nullptr) {
        throw std::logic_error("Religion::foundingCiv: founding civilization '" +
                               foundingCivName_ + "' is not initialized or cannot be resolved");
    }
    return *civ;
}

const std::vector<std::string>& Religion::buildingsPurchasableByBeliefs() const {
    if (!buildingsPurchasableByBeliefsCache_.has_value()) {
        buildingsPurchasableByBeliefsCache_ = unlockedBuildingsPurchasable();
    }
    return *buildingsPurchasableByBeliefsCache_;
}

void Religion::invalidateCaches() const noexcept {
    foundingCivCache_ = nullptr;
    buildingsPurchasableByBeliefsCache_.reset();
}

// ============================================================================
// State-changing methods
// ============================================================================

Religion Religion::clone() const {
    Religion toReturn(name, gameInfo, foundingCivName_, foundingTurn);
    toReturn.displayName = displayName;
    for (const std::string& belief : founderBeliefs_) {
        toReturn.founderBeliefs_.insert(belief);
    }
    for (const std::string& belief : followerBeliefs_) {
        toReturn.followerBeliefs_.insert(belief);
    }
    return toReturn;
}

void Religion::setTransients(logic::GameInfo& gameInfoRef) {
    setTransients(&gameInfoRef);
}

void Religion::setTransients(logic::GameInfo* gameInfoPtr) {
    gameInfo = gameInfoPtr;
    foundingCivCache_ = nullptr;
    buildingsPurchasableByBeliefsCache_.reset();
    updateUniqueMaps();
}

void Religion::updateUniqueMaps() {
    UniqueMap newFollowerMap;
    for (const Belief* belief : mapToExistingBeliefs(followerBeliefs_)) {
        newFollowerMap.addUniques(belief->uniqueObjects());
    }
    followerBeliefUniqueMap = std::move(newFollowerMap);

    UniqueMap newFounderMap;
    for (const Belief* belief : mapToExistingBeliefs(founderBeliefs_)) {
        newFounderMap.addUniques(belief->uniqueObjects());
    }
    founderBeliefUniqueMap = std::move(newFounderMap);
    buildingsPurchasableByBeliefsCache_.reset();
}

void Religion::addBeliefs(const std::vector<const Belief*>& beliefs) {
    for (const Belief* belief : beliefs) {
        if (belief == nullptr) {
            continue;
        }
        switch (belief->type) {
            case BeliefType::Founder:
            case BeliefType::Enhancer:
                founderBeliefs_.insert(belief->name);
                break;
            case BeliefType::Pantheon:
            case BeliefType::Follower:
                followerBeliefs_.insert(belief->name);
                break;
            default:
                // 'None' and 'Any' are not valid for beliefs; they are used for internal purposes.
                continue;
        }
    }
    updateUniqueMaps();
}

void Religion::addBeliefs(const std::vector<Belief>& beliefs) {
    std::vector<const Belief*> ptrs;
    ptrs.reserve(beliefs.size());
    for (const Belief& belief : beliefs) {
        ptrs.push_back(&belief);
    }
    addBeliefs(ptrs);
}

void Religion::addBelief(const Belief& belief) {
    addBeliefs(std::vector<const Belief*>{&belief});
}

void Religion::addBelief(std::string_view beliefName) {
    const Ruleset* ruleset = resolveRuleset();
    if (ruleset == nullptr) {
        return;
    }
    if (const Belief* belief = ruleset->beliefs.getPtr(std::string(beliefName))) {
        addBelief(*belief);
    }
}

// ============================================================================
// Pure / readonly queries
// ============================================================================

const Ruleset* Religion::resolveRuleset() const {
    if (gameInfo == nullptr) {
        return nullptr;
    }
    return resolveGameInfoRuleset(currentReligionHooks(), *gameInfo);
}

std::string Religion::getIconName() const {
    return isPantheon() ? std::string("Pantheon") : name;
}

std::string Religion::getReligionDisplayName() const {
    return displayName.has_value() ? *displayName : name;
}

std::vector<const Belief*> Religion::mapToExistingBeliefs(
    const gdx::OrderedSet<std::string>& beliefs) const {
    std::vector<const Belief*> result;
    const Ruleset* ruleset = resolveRuleset();
    if (ruleset == nullptr) {
        return result;
    }
    result.reserve(beliefs.size());
    for (const std::string& beliefName : beliefs) {
        if (const Belief* belief = ruleset->beliefs.getPtr(beliefName)) {
            result.push_back(belief);
        }
    }
    return result;
}

std::vector<const Belief*> Religion::getBeliefs(BeliefType beliefType) const {
    if (beliefType == BeliefType::Any) {
        gdx::OrderedSet<std::string> combined = founderBeliefs_;
        for (const std::string& belief : followerBeliefs_) {
            combined.insert(belief);
        }
        return mapToExistingBeliefs(combined);
    }

    const gdx::OrderedSet<std::string>* targetSet = nullptr;
    if (BeliefTypeUtil::isFollower(beliefType)) {
        targetSet = &followerBeliefs_;
    } else if (BeliefTypeUtil::isFounder(beliefType)) {
        targetSet = &founderBeliefs_;
    } else {
        throw std::invalid_argument("Religion::getBeliefs called with invalid BeliefType");
    }

    std::vector<const Belief*> matched;
    for (const Belief* belief : mapToExistingBeliefs(*targetSet)) {
        if (belief->type == beliefType) {
            matched.push_back(belief);
        }
    }
    return matched;
}

std::vector<const Belief*> Religion::getAllBeliefsOrdered() const {
    std::vector<const Belief*> ordered;
    const auto followerExisting = mapToExistingBeliefs(followerBeliefs_);
    const auto founderExisting = mapToExistingBeliefs(founderBeliefs_);
    ordered.reserve(followerExisting.size() + founderExisting.size());

    for (const Belief* belief : followerExisting) {
        if (belief->type == BeliefType::Pantheon) {
            ordered.push_back(belief);
        }
    }
    for (const Belief* belief : founderExisting) {
        if (belief->type == BeliefType::Founder) {
            ordered.push_back(belief);
        }
    }
    for (const Belief* belief : followerExisting) {
        if (belief->type == BeliefType::Follower) {
            ordered.push_back(belief);
        }
    }
    for (const Belief* belief : founderExisting) {
        if (belief->type == BeliefType::Enhancer) {
            ordered.push_back(belief);
        }
    }
    return ordered;
}

bool Religion::hasBelief(std::string_view belief) const {
    const std::string key(belief);
    return followerBeliefs_.contains(key) || founderBeliefs_.contains(key);
}

bool Religion::isPantheon() const {
    return !getBeliefs(BeliefType::Pantheon).empty() && !isMajorReligion();
}

bool Religion::isMajorReligion() const {
    return !getBeliefs(BeliefType::Founder).empty();
}

bool Religion::isEnhancedReligion() const {
    return !getBeliefs(BeliefType::Enhancer).empty();
}

bool Religion::matchesFilter(std::string_view filter,
                             const GameContext& state,
                             const logic::civilization::Civilization* civ) const {
    return evalMultiFilter(filter, [&](std::string_view singleFilter) {
        return matchesSingleFilter(singleFilter, state, civ);
    });
}

bool Religion::matchesSingleFilter(std::string_view filter,
                                   const GameContext& state,
                                   const logic::civilization::Civilization* civ) const {
    if (filter == "any") {
        return true;
    }
    if (filter == "major") {
        return isMajorReligion();
    }
    if (filter == "enhanced") {
        return isEnhancedReligion();
    }
    if (filter == "your") {
        const logic::civilization::Civilization* founding = foundingCivPtr();
        return civ != nullptr && founding != nullptr && civ == founding;
    }
    if (filter == "foreign") {
        const logic::civilization::Civilization* founding = foundingCivPtr();
        return civ != nullptr && founding != nullptr && civ != founding;
    }
    if (filter == "enemy") {
        if (civ == nullptr) {
            return false;
        }
        const logic::civilization::Civilization* founding = foundingCivPtr();
        if (founding == nullptr) {
            return false;
        }
        const RuntimeHooks hooks = currentReligionHooks();
        return resolveCivKnows(hooks, *civ, *founding) && resolveCivAtWar(hooks, *civ, *founding);
    }

    if (filter == name) {
        return true;
    }
    for (const Belief* belief : getBeliefs(BeliefType::Any)) {
        if (belief->name == filter) {
            return true;
        }
    }
    if (founderBeliefUniqueMap.hasMatchingTagUnique(filter, state)) {
        return true;
    }
    if (followerBeliefUniqueMap.hasMatchingTagUnique(filter, state)) {
        return true;
    }
    return false;
}

std::vector<std::string> Religion::unlockedBuildingsPurchasable() const {
    std::vector<std::string> result;
    const Ruleset* ruleset = resolveRuleset();
    if (ruleset == nullptr) {
        return result;
    }

    for (const Belief* belief : getAllBeliefsOrdered()) {
        for (const Unique* unique : belief->getMatchingUniques(UniqueType::BuyBuildingsWithStat)) {
            if (!unique->params.empty() && ruleset->buildings.contains(unique->params[0])) {
                result.push_back(unique->params[0]);
            }
        }
        for (const Unique* unique :
             belief->getMatchingUniques(UniqueType::BuyBuildingsForAmountStat)) {
            if (!unique->params.empty() && ruleset->buildings.contains(unique->params[0])) {
                result.push_back(unique->params[0]);
            }
        }
        for (const Unique* unique :
             belief->getMatchingUniques(UniqueType::BuyBuildingsIncreasingCost)) {
            if (!unique->params.empty() && ruleset->buildings.contains(unique->params[0])) {
                result.push_back(unique->params[0]);
            }
        }
    }
    return result;
}

// ============================================================================
// Equality & JSON serialization
// ============================================================================

bool Religion::equals(const Religion& other) const {
    return name == other.name &&
           displayName == other.displayName &&
           foundingTurn == other.foundingTurn &&
           foundingCivName_ == other.foundingCivName_ &&
           founderBeliefs_ == other.founderBeliefs_ &&
           followerBeliefs_ == other.followerBeliefs_;
}

nlohmann::json Religion::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    if (!name.empty()) {
        j["name"] = name;
    }
    if (displayName.has_value()) {
        j["displayName"] = *displayName;
    }
    if (foundingTurn != 0) {
        j["foundingTurn"] = foundingTurn;
    }
    if (!founderBeliefs_.empty()) {
        nlohmann::json arr = nlohmann::json::array();
        for (const std::string& belief : founderBeliefs_) {
            arr.push_back(belief);
        }
        j["founderBeliefs"] = std::move(arr);
    }
    if (!followerBeliefs_.empty()) {
        nlohmann::json arr = nlohmann::json::array();
        for (const std::string& belief : followerBeliefs_) {
            arr.push_back(belief);
        }
        j["followerBeliefs"] = std::move(arr);
    }
    if (!foundingCivName_.empty()) {
        j["foundingCivName"] = foundingCivName_;
    }
    return j;
}

void Religion::loadFromJson(const nlohmann::json& j) {
    name.clear();
    displayName.reset();
    foundingTurn = 0;
    founderBeliefs_.clear();
    followerBeliefs_.clear();
    foundingCivName_.clear();
    founderBeliefUniqueMap.clear();
    followerBeliefUniqueMap.clear();
    foundingCivCache_ = nullptr;
    buildingsPurchasableByBeliefsCache_.reset();

    const nlohmann::json& obj = unciv::json::detail::unwrapGdxValue(j);
    if (!obj.is_object()) {
        return;
    }

    if (const auto it = obj.find("name"); it != obj.end()) {
        const nlohmann::json& v = unciv::json::detail::unwrapGdxValue(*it);
        if (v.is_string()) {
            name = v.get<std::string>();
        }
    }
    if (const auto it = obj.find("displayName"); it != obj.end() && !it->is_null()) {
        const nlohmann::json& v = unciv::json::detail::unwrapGdxValue(*it);
        if (v.is_string()) {
            displayName = v.get<std::string>();
        }
    }
    if (const auto it = obj.find("foundingTurn"); it != obj.end()) {
        const nlohmann::json& v = unciv::json::detail::unwrapGdxValue(*it);
        if (v.is_number_integer()) {
            foundingTurn = v.get<int>();
        } else if (v.is_number_float()) {
            foundingTurn = static_cast<int>(v.get<double>());
        } else if (v.is_string()) {
            if (auto parsed = gdx::str::toIntOrNull(v.get_ref<const std::string&>())) {
                foundingTurn = *parsed;
            }
        }
    }
    if (const auto it = obj.find("founderBeliefs"); it != obj.end()) {
        readStringSetFromJson(*it, founderBeliefs_);
    }
    if (const auto it = obj.find("followerBeliefs"); it != obj.end()) {
        readStringSetFromJson(*it, followerBeliefs_);
    }
    if (const auto it = obj.find("foundingCivName"); it != obj.end()) {
        const nlohmann::json& v = unciv::json::detail::unwrapGdxValue(*it);
        if (v.is_string()) {
            foundingCivName_ = v.get<std::string>();
        }
    }
}

Religion Religion::fromJson(const nlohmann::json& j) {
    Religion religion;
    religion.loadFromJson(j);
    return religion;
}

void to_json(nlohmann::json& j, const Religion& religion) {
    j = religion.toJson();
}

void from_json(const nlohmann::json& j, Religion& religion) {
    religion.loadFromJson(j);
}

// ============================================================================
// Runtime hook management
// ============================================================================

void Religion::registerRuntimeHooks() {
    {
        auto hooks = Conditionals::getRuntimeHooks();
        if (!hooks.religionHasBelief) {
            hooks.religionHasBelief = [](const Religion& religion, std::string_view beliefName) {
                return religion.hasBelief(beliefName);
            };
        }
        if (!hooks.religionMatchesFilter) {
            hooks.religionMatchesFilter = [](const Religion& religion,
                                             std::string_view filter,
                                             const GameContext& state,
                                             const logic::civilization::Civilization* civ) {
                return religion.matchesFilter(filter, state, civ);
            };
        }
        if (!hooks.isReligionMajor) {
            hooks.isReligionMajor = [](const Religion& religion) {
                return religion.isMajorReligion();
            };
        }
        if (!hooks.isReligionEnhanced) {
            hooks.isReligionEnhanced = [](const Religion& religion) {
                return religion.isEnhancedReligion();
            };
        }
        Conditionals::setRuntimeHooks(std::move(hooks));
    }

    {
        auto hooks = logic::map::mapunit::actions::getUnitActionRuntimeHooks();
        if (!hooks.getReligionDisplayName) {
            hooks.getReligionDisplayName = [](const Religion& religion) {
                return religion.getReligionDisplayName();
            };
        }
        if (!hooks.isReligionPantheon) {
            hooks.isReligionPantheon = [](const Religion& religion) {
                return religion.isPantheon();
            };
        }
        if (!hooks.getReligionFoundingCiv) {
            hooks.getReligionFoundingCiv = [](const Religion& religion) {
                return religion.foundingCivPtr();
            };
        }
        logic::map::mapunit::actions::setUnitActionRuntimeHooks(std::move(hooks));
    }
}

void Religion::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(religionHooksMutex());
    religionHooksSlot() = std::move(hooks);
}

Religion::RuntimeHooks Religion::getRuntimeHooks() {
    return currentReligionHooks();
}

void Religion::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(religionHooksMutex());
    religionHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::models
