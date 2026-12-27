#include "unciv/models/ruleset/IConstruction.hpp"

#include <algorithm>
#include <cmath>
#include <mutex>
#include <ostream>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace unciv::models::ruleset {

namespace {

// --- PurchaseReason metadata ---

std::size_t purchaseReasonIndex(PurchaseReason reason) {
    const int raw = static_cast<int>(reason);
    if (raw < 0 || raw >= static_cast<int>(PURCHASE_REASON_COUNT)) {
        throw std::invalid_argument("Invalid PurchaseReason enum value");
    }
    return static_cast<std::size_t>(raw);
}

struct PurchaseReasonMetadata {
    PurchaseReason reason;
    std::string name;
    bool purchasable;
};

const std::array<PurchaseReasonMetadata, PURCHASE_REASON_COUNT>& purchaseReasonTable() {
    static const std::array<PurchaseReasonMetadata, PURCHASE_REASON_COUNT> kTable = {{
        {PurchaseReason::Allowed, "Allowed", true},
        {PurchaseReason::Invalid, "Invalid", false},
        {PurchaseReason::Unpurchasable, "Unpurchasable", false},
        {PurchaseReason::UniqueAllowed, "UniqueAllowed", true},
        {PurchaseReason::Other, "Other", false},
        {PurchaseReason::OtherAllowed, "OtherAllowed", true},
        {PurchaseReason::NotAllowed, "NotAllowed", false}
    }};
    return kTable;
}

const std::unordered_map<std::string, PurchaseReason>& purchaseReasonNameMap() {
    static const std::unordered_map<std::string, PurchaseReason> kMap = [] {
        std::unordered_map<std::string, PurchaseReason> map;
        map.reserve(PURCHASE_REASON_COUNT);
        for (const auto& meta : purchaseReasonTable()) {
            map.emplace(meta.name, meta.reason);
        }
        return map;
    }();
    return kMap;
}

// --- RejectionReasonType metadata ---

std::size_t rejectionReasonTypeIndex(RejectionReasonType type) {
    const int raw = static_cast<int>(type);
    if (raw < 0 || raw >= static_cast<int>(REJECTION_REASON_TYPE_COUNT)) {
        throw std::invalid_argument("Invalid RejectionReasonType enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<RejectionReasonTypeMetadata, REJECTION_REASON_TYPE_COUNT>&
rejectionReasonTypeTable() {
    static const std::array<RejectionReasonTypeMetadata, REJECTION_REASON_TYPE_COUNT> kTable = {{
        {RejectionReasonType::AlreadyBuilt, "AlreadyBuilt", false,
         "Building already built in this city"},
        {RejectionReasonType::Unbuildable, "Unbuildable", false,
         "Unbuildable"},
        {RejectionReasonType::CanOnlyBePurchased, "CanOnlyBePurchased", true,
         "Can only be purchased"},
        {RejectionReasonType::ShouldNotBeDisplayed, "ShouldNotBeDisplayed", false,
         "Should not be displayed"},

        {RejectionReasonType::DisabledBySetting, "DisabledBySetting", false,
         "Disabled by setting"},
        {RejectionReasonType::HiddenWithoutVictory, "HiddenWithoutVictory", false,
         "Hidden because a victory type has been disabled"},

        {RejectionReasonType::MustBeOnTile, "MustBeOnTile", false,
         "Must be on a specific tile"},
        {RejectionReasonType::MustNotBeOnTile, "MustNotBeOnTile", false,
         "Must not be on a specific tile"},
        {RejectionReasonType::MustBeNextToTile, "MustBeNextToTile", false,
         "Must be next to a specific tile"},
        {RejectionReasonType::MustNotBeNextToTile, "MustNotBeNextToTile", false,
         "Must not be next to a specific tile"},
        {RejectionReasonType::MustOwnTile, "MustOwnTile", false,
         "Must own a specific tile close by"},
        {RejectionReasonType::WaterUnitsInCoastalCities, "WaterUnitsInCoastalCities", false,
         "May only built water units in coastal cities"},
        {RejectionReasonType::CanOnlyBeBuiltInSpecificCities, "CanOnlyBeBuiltInSpecificCities",
         false, "Build requirements not met in this city"},
        {RejectionReasonType::MaxNumberBuildable, "MaxNumberBuildable", false,
         "Maximum number have been built or are being constructed"},

        {RejectionReasonType::UniqueToOtherNation, "UniqueToOtherNation", false,
         "Unique to another nation"},
        {RejectionReasonType::ReplacedByOurUnique, "ReplacedByOurUnique", false,
         "Our unique replaces this"},
        {RejectionReasonType::CannotBeBuilt, "CannotBeBuilt", false,
         "Cannot be built by this nation"},

        {RejectionReasonType::Obsoleted, "Obsoleted", false,
         "Obsolete"},
        {RejectionReasonType::RequiresTech, "RequiresTech", false,
         "Required tech not researched"},
        {RejectionReasonType::RequiresPolicy, "RequiresPolicy", false,
         "Requires a specific policy!"},
        {RejectionReasonType::MorePolicyBranches, "MorePolicyBranches", false,
         "Hidden until more policy branches are fully adopted"},

        {RejectionReasonType::RequiresNearbyResource, "RequiresNearbyResource", false,
         "Requires a certain resource being exploited nearby"},
        {RejectionReasonType::CannotBeBuiltWith, "CannotBeBuiltWith", false,
         "Cannot be built at the same time as another building already built"},

        {RejectionReasonType::RequiresBuildingInThisCity, "RequiresBuildingInThisCity", true,
         "Requires a specific building in this city!"},
        {RejectionReasonType::RequiresBuildingInAllCities, "RequiresBuildingInAllCities", true,
         "Requires a specific building in all cities!"},
        {RejectionReasonType::RequiresBuildingInSomeCities, "RequiresBuildingInSomeCities", true,
         "Requires a specific building in more cities!"},
        {RejectionReasonType::RequiresBuildingInSomeCity, "RequiresBuildingInSomeCity", true,
         "Requires a specific building anywhere in your empire!"},

        {RejectionReasonType::NoSuchImprovement, "NoSuchImprovement", false,
         "No such improvement exists in the ruleset"},
        {RejectionReasonType::NoTileCanContainImprovement, "NoTileCanContainImprovement", false,
         "No tile can contain this improvement"},

        {RejectionReasonType::WonderAlreadyBuilt, "WonderAlreadyBuilt", false,
         "Wonder already built"},
        {RejectionReasonType::NationalWonderAlreadyBuilt, "NationalWonderAlreadyBuilt", false,
         "National Wonder already built"},
        {RejectionReasonType::InternationalProjectAlreadyBuilt,
         "InternationalProjectAlreadyBuilt", false, "International Project already built"},
        {RejectionReasonType::WonderBeingBuiltElsewhere, "WonderBeingBuiltElsewhere", true,
         "Wonder is being built elsewhere"},
        {RejectionReasonType::CityStateWonder, "CityStateWonder", false,
         "No Wonders for city-states"},
        {RejectionReasonType::PuppetWonder, "PuppetWonder", false,
         "No Wonders for Puppets"},
        {RejectionReasonType::WonderDisabledEra, "WonderDisabledEra", false,
         "This Wonder is disabled when starting in this era"},

        {RejectionReasonType::ConsumesResources, "ConsumesResources", true,
         "Consumes resources which you are lacking"},

        {RejectionReasonType::PopulationRequirement, "PopulationRequirement", true,
         "Requires more population"},

        {RejectionReasonType::NoSettlerForOneCityPlayers, "NoSettlerForOneCityPlayers", false,
         "No settlers for city-states or one-city challengers"},
        {RejectionReasonType::NoPlaceToPutUnit, "NoPlaceToPutUnit", true,
         "No space to place this unit"}
    }};
    return kTable;
}

const std::unordered_map<std::string, RejectionReasonType>& rejectionReasonTypeNameMap() {
    static const std::unordered_map<std::string, RejectionReasonType> kMap = [] {
        std::unordered_map<std::string, RejectionReasonType> map;
        map.reserve(REJECTION_REASON_TYPE_COUNT);
        for (const auto& meta : rejectionReasonTypeTable()) {
            map.emplace(meta.name, meta.type);
        }
        return map;
    }();
    return kMap;
}

const std::vector<RejectionReason>& defaultRejectionReasonInstances() {
    static const std::vector<RejectionReason> kInstances = [] {
        std::vector<RejectionReason> list;
        list.reserve(REJECTION_REASON_TYPE_COUNT);
        for (const auto& meta : rejectionReasonTypeTable()) {
            list.emplace_back(meta.type, meta.errorMessage, meta.shouldShow, nullptr);
        }
        return list;
    }();
    return kInstances;
}

// --- RuntimeHooks storage ---

std::mutex& constructionHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

IConstruction::RuntimeHooks& constructionHooksSlot() {
    static IConstruction::RuntimeHooks hooks;
    return hooks;
}

IConstruction::RuntimeHooks currentConstructionHooks() {
    std::lock_guard<std::mutex> lock(constructionHooksMutex());
    return constructionHooksSlot();
}

// --- Numeric helpers ---

float intToPercent(int value) noexcept {
    return 1.0f + static_cast<float>(value) / 100.0f;
}

int parseIntStrict(std::string_view text) {
    const auto parsed = gdx::str::toIntOrNull(text);
    if (!parsed.has_value()) {
        throw std::invalid_argument("Invalid integer value: " + std::string(text));
    }
    return *parsed;
}

unique::GameContext resolveCityState(const IConstruction::RuntimeHooks& hooks,
                                     const logic::city::City& city) {
    if (hooks.getCityState) {
        return hooks.getCityState(city);
    }
    return unique::GameContext(const_cast<logic::city::City*>(&city));
}

const logic::civilization::Civilization* resolveCityCiv(
    const IConstruction::RuntimeHooks& hooks,
    const logic::city::City& city) {
    if (hooks.getCityCiv) {
        return hooks.getCityCiv(city);
    }
    const auto ctxHooks = unique::GameContext::getRuntimeHooks();
    if (ctxHooks.getCityCiv) {
        return ctxHooks.getCityCiv(&city);
    }
    return nullptr;
}

std::vector<std::string> resolveConstructionQueue(
    const IConstruction::RuntimeHooks& hooks,
    const logic::city::CityConstructions& cityConstructions) {
    if (hooks.getConstructionQueue) {
        return hooks.getConstructionQueue(cityConstructions);
    }
    return {};
}

std::vector<std::string> resolveQueueWithoutOneOf(
    const IConstruction::RuntimeHooks& hooks,
    const logic::city::CityConstructions& cityConstructions,
    const std::string& constructionName) {
    if (hooks.queueWithoutOneOf) {
        return hooks.queueWithoutOneOf(cityConstructions, constructionName);
    }
    std::vector<std::string> queue = resolveConstructionQueue(hooks, cityConstructions);
    const auto it = std::find(queue.begin(), queue.end(), constructionName);
    if (it != queue.end()) {
        queue.erase(it);
    }
    return queue;
}

} // namespace

// ============================================================================
// PurchaseReasonUtil & free helpers
// ============================================================================

const std::array<PurchaseReason, PURCHASE_REASON_COUNT>& PurchaseReasonUtil::entries() {
    static const std::array<PurchaseReason, PURCHASE_REASON_COUNT> kEntries = {
        PurchaseReason::Allowed,
        PurchaseReason::Invalid,
        PurchaseReason::Unpurchasable,
        PurchaseReason::UniqueAllowed,
        PurchaseReason::Other,
        PurchaseReason::OtherAllowed,
        PurchaseReason::NotAllowed
    };
    return kEntries;
}

const std::array<PurchaseReason, PURCHASE_REASON_COUNT>& PurchaseReasonUtil::values() {
    return entries();
}

bool PurchaseReasonUtil::purchasable(PurchaseReason reason) {
    return purchaseReasonTable()[purchaseReasonIndex(reason)].purchasable;
}

const std::string& PurchaseReasonUtil::name(PurchaseReason reason) {
    return purchaseReasonTable()[purchaseReasonIndex(reason)].name;
}

PurchaseReason PurchaseReasonUtil::valueOf(std::string_view reasonName) {
    const auto parsed = safeValueOf(reasonName);
    if (!parsed.has_value()) {
        throw std::invalid_argument("No enum constant unciv::models::ruleset::PurchaseReason." +
                                    std::string(reasonName));
    }
    return *parsed;
}

std::optional<PurchaseReason> PurchaseReasonUtil::safeValueOf(std::string_view reasonName) {
    const auto& map = purchaseReasonNameMap();
    const auto it = map.find(std::string(reasonName));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool PurchaseReasonUtil::isValid(std::string_view reasonName) {
    return safeValueOf(reasonName).has_value();
}

const gdx::OrderedSet<std::string>& PurchaseReasonUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = [] {
        gdx::OrderedSet<std::string> out;
        for (const auto& meta : purchaseReasonTable()) {
            out.insert(meta.name);
        }
        return out;
    }();
    return kNames;
}

nlohmann::json PurchaseReasonUtil::toJson(PurchaseReason reason) {
    return nlohmann::json(name(reason));
}

PurchaseReason PurchaseReasonUtil::fromJson(const nlohmann::json& j) {
    if (!j.is_string()) {
        throw std::invalid_argument("Expected JSON string for PurchaseReason");
    }
    return valueOf(j.get<std::string>());
}

bool isPurchaseReasonPurchasable(PurchaseReason reason) {
    return PurchaseReasonUtil::purchasable(reason);
}

const std::string& purchaseReasonName(PurchaseReason reason) {
    return PurchaseReasonUtil::name(reason);
}

PurchaseReason purchaseReasonValueOf(std::string_view reasonName) {
    return PurchaseReasonUtil::valueOf(reasonName);
}

std::optional<PurchaseReason> purchaseReasonSafeValueOf(std::string_view reasonName) {
    return PurchaseReasonUtil::safeValueOf(reasonName);
}

std::ostream& operator<<(std::ostream& os, PurchaseReason reason) {
    return os << PurchaseReasonUtil::name(reason);
}

void to_json(nlohmann::json& j, PurchaseReason reason) {
    j = PurchaseReasonUtil::name(reason);
}

void from_json(const nlohmann::json& j, PurchaseReason& reason) {
    reason = PurchaseReasonUtil::fromJson(j);
}

// ============================================================================
// RejectionReason
// ============================================================================

RejectionReason::RequiresBuildingInAllCitiesExtraData::RequiresBuildingInAllCitiesExtraData(
    std::string requiredBuilding,
    std::vector<logic::city::City*> missingCities)
    : required(std::move(requiredBuilding)),
      cities(std::move(missingCities)) {}

RejectionReason::RejectionReason(RejectionReasonType reasonType)
    : type(reasonType),
      errorMessage(RejectionReasonTypeUtil::errorMessage(reasonType)),
      shouldShow(RejectionReasonTypeUtil::shouldShow(reasonType)),
      extraData(nullptr) {}

RejectionReason::RejectionReason(RejectionReasonType reasonType, std::string message)
    : type(reasonType),
      errorMessage(std::move(message)),
      shouldShow(RejectionReasonTypeUtil::shouldShow(reasonType)),
      extraData(nullptr) {}

RejectionReason::RejectionReason(RejectionReasonType reasonType,
                                 std::string message,
                                 bool showInUi,
                                 std::shared_ptr<const IExtraData> extra)
    : type(reasonType),
      errorMessage(std::move(message)),
      shouldShow(showInUi),
      extraData(std::move(extra)) {}

bool RejectionReason::techPolicyEraWonderRequirements() const {
    return techPolicyEraWonderRequirementsSet().contains(type);
}

bool RejectionReason::hasAReasonToBeRemovedFromQueue() const {
    return reasonsToDefinitivelyRemoveFromQueue().contains(type);
}

bool RejectionReason::isImportantRejection() const {
    return gdx::contains(orderedImportantRejectionTypes(), type);
}

bool RejectionReason::isConstructionRejection() const {
    return gdx::contains(constructionRejectionReasonTypes(), type);
}

bool RejectionReason::isNeverVisible() const {
    return gdx::contains(neverVisibleTypes(), type);
}

int RejectionReason::getRejectionPrecedence() const {
    const auto& list = orderedImportantRejectionTypes();
    for (std::size_t i = 0; i < list.size(); ++i) {
        if (list[i] == type) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

bool RejectionReason::operator==(const RejectionReason& other) const {
    if (type != other.type || errorMessage != other.errorMessage ||
        shouldShow != other.shouldShow) {
        return false;
    }
    if (extraData == other.extraData) {
        return true;
    }
    if (extraData == nullptr || other.extraData == nullptr) {
        return false;
    }
    const auto* lhsAllCities =
        dynamic_cast<const RequiresBuildingInAllCitiesExtraData*>(extraData.get());
    const auto* rhsAllCities =
        dynamic_cast<const RequiresBuildingInAllCitiesExtraData*>(other.extraData.get());
    if (lhsAllCities != nullptr && rhsAllCities != nullptr) {
        return *lhsAllCities == *rhsAllCities;
    }
    return false;
}

nlohmann::json RejectionReason::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    j["type"] = RejectionReasonTypeUtil::name(type);
    if (errorMessage != RejectionReasonTypeUtil::errorMessage(type)) {
        j["errorMessage"] = errorMessage;
    }
    if (shouldShow != RejectionReasonTypeUtil::shouldShow(type)) {
        j["shouldShow"] = shouldShow;
    }
    return j;
}

RejectionReason RejectionReason::fromJson(const nlohmann::json& j) {
    if (j.is_string()) {
        return RejectionReason(RejectionReasonTypeUtil::valueOf(j.get<std::string>()));
    }
    if (!j.is_object()) {
        throw std::invalid_argument("Expected JSON object or string for RejectionReason");
    }
    const auto typeIt = j.find("type");
    if (typeIt == j.end() || !typeIt->is_string()) {
        throw std::invalid_argument("Missing or invalid 'type' field in RejectionReason JSON");
    }
    const RejectionReasonType parsedType =
        RejectionReasonTypeUtil::valueOf(typeIt->get<std::string>());
    std::string msg = RejectionReasonTypeUtil::errorMessage(parsedType);
    if (const auto msgIt = j.find("errorMessage"); msgIt != j.end() && msgIt->is_string()) {
        msg = msgIt->get<std::string>();
    }
    bool show = RejectionReasonTypeUtil::shouldShow(parsedType);
    if (const auto showIt = j.find("shouldShow"); showIt != j.end() && showIt->is_boolean()) {
        show = showIt->get<bool>();
    }
    return RejectionReason(parsedType, std::move(msg), show, nullptr);
}

const gdx::OrderedSet<RejectionReasonType>& RejectionReason::techPolicyEraWonderRequirementsSet() {
    static const gdx::OrderedSet<RejectionReasonType> kSet = {
        RejectionReasonType::Obsoleted,
        RejectionReasonType::RequiresTech,
        RejectionReasonType::RequiresPolicy,
        RejectionReasonType::MorePolicyBranches,
        RejectionReasonType::RequiresBuildingInSomeCity
    };
    return kSet;
}

const gdx::OrderedSet<RejectionReasonType>& RejectionReason::reasonsToDefinitivelyRemoveFromQueue() {
    static const gdx::OrderedSet<RejectionReasonType> kSet = {
        RejectionReasonType::Obsoleted,
        RejectionReasonType::WonderAlreadyBuilt,
        RejectionReasonType::NationalWonderAlreadyBuilt,
        RejectionReasonType::InternationalProjectAlreadyBuilt,
        RejectionReasonType::CannotBeBuiltWith,
        RejectionReasonType::MaxNumberBuildable
    };
    return kSet;
}

const std::vector<RejectionReasonType>& RejectionReason::orderedImportantRejectionTypes() {
    static const std::vector<RejectionReasonType> kList = {
        RejectionReasonType::ShouldNotBeDisplayed,
        RejectionReasonType::WonderBeingBuiltElsewhere,
        RejectionReasonType::RequiresBuildingInAllCities,
        RejectionReasonType::RequiresBuildingInThisCity,
        RejectionReasonType::RequiresBuildingInSomeCity,
        RejectionReasonType::RequiresBuildingInSomeCities,
        RejectionReasonType::CanOnlyBeBuiltInSpecificCities,
        RejectionReasonType::PopulationRequirement,
        RejectionReasonType::ConsumesResources,
        RejectionReasonType::CanOnlyBePurchased,
        RejectionReasonType::MaxNumberBuildable,
        RejectionReasonType::NoPlaceToPutUnit
    };
    return kList;
}

const std::vector<RejectionReasonType>& RejectionReason::constructionRejectionReasonTypes() {
    static const std::vector<RejectionReasonType> kList = {
        RejectionReasonType::Unbuildable,
        RejectionReasonType::CannotBeBuilt,
        RejectionReasonType::CanOnlyBeBuiltInSpecificCities
    };
    return kList;
}

const std::vector<RejectionReasonType>& RejectionReason::neverVisibleTypes() {
    static const std::vector<RejectionReasonType> kList = {
        RejectionReasonType::AlreadyBuilt,
        RejectionReasonType::WonderAlreadyBuilt,
        RejectionReasonType::NationalWonderAlreadyBuilt,
        RejectionReasonType::InternationalProjectAlreadyBuilt,
        RejectionReasonType::DisabledBySetting,
        RejectionReasonType::UniqueToOtherNation,
        RejectionReasonType::ReplacedByOurUnique,
        RejectionReasonType::Obsoleted,
        RejectionReasonType::WonderBeingBuiltElsewhere,
        RejectionReasonType::RequiresTech,
        RejectionReasonType::NoSettlerForOneCityPlayers,
        RejectionReasonType::WaterUnitsInCoastalCities
    };
    return kList;
}

void to_json(nlohmann::json& j, const RejectionReason& reason) {
    j = reason.toJson();
}

void from_json(const nlohmann::json& j, RejectionReason& reason) {
    reason = RejectionReason::fromJson(j);
}

// ============================================================================
// RejectionReasonTypeUtil & free helpers
// ============================================================================

const std::array<RejectionReasonType, REJECTION_REASON_TYPE_COUNT>&
RejectionReasonTypeUtil::entries() {
    static const std::array<RejectionReasonType, REJECTION_REASON_TYPE_COUNT> kEntries = {
        RejectionReasonType::AlreadyBuilt,
        RejectionReasonType::Unbuildable,
        RejectionReasonType::CanOnlyBePurchased,
        RejectionReasonType::ShouldNotBeDisplayed,

        RejectionReasonType::DisabledBySetting,
        RejectionReasonType::HiddenWithoutVictory,

        RejectionReasonType::MustBeOnTile,
        RejectionReasonType::MustNotBeOnTile,
        RejectionReasonType::MustBeNextToTile,
        RejectionReasonType::MustNotBeNextToTile,
        RejectionReasonType::MustOwnTile,
        RejectionReasonType::WaterUnitsInCoastalCities,
        RejectionReasonType::CanOnlyBeBuiltInSpecificCities,
        RejectionReasonType::MaxNumberBuildable,

        RejectionReasonType::UniqueToOtherNation,
        RejectionReasonType::ReplacedByOurUnique,
        RejectionReasonType::CannotBeBuilt,

        RejectionReasonType::Obsoleted,
        RejectionReasonType::RequiresTech,
        RejectionReasonType::RequiresPolicy,
        RejectionReasonType::MorePolicyBranches,

        RejectionReasonType::RequiresNearbyResource,
        RejectionReasonType::CannotBeBuiltWith,

        RejectionReasonType::RequiresBuildingInThisCity,
        RejectionReasonType::RequiresBuildingInAllCities,
        RejectionReasonType::RequiresBuildingInSomeCities,
        RejectionReasonType::RequiresBuildingInSomeCity,

        RejectionReasonType::NoSuchImprovement,
        RejectionReasonType::NoTileCanContainImprovement,

        RejectionReasonType::WonderAlreadyBuilt,
        RejectionReasonType::NationalWonderAlreadyBuilt,
        RejectionReasonType::InternationalProjectAlreadyBuilt,
        RejectionReasonType::WonderBeingBuiltElsewhere,
        RejectionReasonType::CityStateWonder,
        RejectionReasonType::PuppetWonder,
        RejectionReasonType::WonderDisabledEra,

        RejectionReasonType::ConsumesResources,

        RejectionReasonType::PopulationRequirement,

        RejectionReasonType::NoSettlerForOneCityPlayers,
        RejectionReasonType::NoPlaceToPutUnit
    };
    return kEntries;
}

const std::array<RejectionReasonType, REJECTION_REASON_TYPE_COUNT>&
RejectionReasonTypeUtil::values() {
    return entries();
}

const RejectionReasonTypeMetadata& RejectionReasonTypeUtil::metadata(RejectionReasonType type) {
    return rejectionReasonTypeTable()[rejectionReasonTypeIndex(type)];
}

const std::string& RejectionReasonTypeUtil::name(RejectionReasonType type) {
    return metadata(type).name;
}

bool RejectionReasonTypeUtil::shouldShow(RejectionReasonType type) {
    return metadata(type).shouldShow;
}

const std::string& RejectionReasonTypeUtil::errorMessage(RejectionReasonType type) {
    return metadata(type).errorMessage;
}

const RejectionReason& RejectionReasonTypeUtil::defaultInstance(RejectionReasonType type) {
    return defaultRejectionReasonInstances()[rejectionReasonTypeIndex(type)];
}

const RejectionReason& RejectionReasonTypeUtil::toInstance(RejectionReasonType type) {
    return defaultInstance(type);
}

RejectionReason RejectionReasonTypeUtil::toInstance(RejectionReasonType type,
                                                    std::string customErrorMessage) {
    return RejectionReason(type, std::move(customErrorMessage), shouldShow(type), nullptr);
}

RejectionReason RejectionReasonTypeUtil::toInstance(
    RejectionReasonType type,
    std::string customErrorMessage,
    bool customShouldShow,
    std::shared_ptr<const RejectionReason::IExtraData> extraData) {
    return RejectionReason(type, std::move(customErrorMessage), customShouldShow,
                           std::move(extraData));
}

RejectionReason RejectionReasonTypeUtil::toInstance(
    RejectionReasonType type,
    std::optional<std::string> customErrorMessage,
    std::optional<bool> customShouldShow,
    std::shared_ptr<const RejectionReason::IExtraData> extraData) {
    return RejectionReason(
        type,
        customErrorMessage.has_value() ? std::move(*customErrorMessage) : errorMessage(type),
        customShouldShow.has_value() ? *customShouldShow : shouldShow(type),
        std::move(extraData));
}

RejectionReasonType RejectionReasonTypeUtil::valueOf(std::string_view typeName) {
    const auto parsed = safeValueOf(typeName);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant unciv::models::ruleset::RejectionReasonType." +
            std::string(typeName));
    }
    return *parsed;
}

std::optional<RejectionReasonType> RejectionReasonTypeUtil::safeValueOf(std::string_view typeName) {
    const auto& map = rejectionReasonTypeNameMap();
    const auto it = map.find(std::string(typeName));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool RejectionReasonTypeUtil::isValid(std::string_view typeName) {
    return safeValueOf(typeName).has_value();
}

const gdx::OrderedSet<std::string>& RejectionReasonTypeUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = [] {
        gdx::OrderedSet<std::string> out;
        for (const auto& meta : rejectionReasonTypeTable()) {
            out.insert(meta.name);
        }
        return out;
    }();
    return kNames;
}

nlohmann::json RejectionReasonTypeUtil::toJson(RejectionReasonType type) {
    return nlohmann::json(name(type));
}

RejectionReasonType RejectionReasonTypeUtil::fromJson(const nlohmann::json& j) {
    if (!j.is_string()) {
        throw std::invalid_argument("Expected JSON string for RejectionReasonType");
    }
    return valueOf(j.get<std::string>());
}

const std::string& rejectionReasonTypeName(RejectionReasonType type) {
    return RejectionReasonTypeUtil::name(type);
}

bool rejectionReasonShouldShow(RejectionReasonType type) {
    return RejectionReasonTypeUtil::shouldShow(type);
}

const std::string& rejectionReasonErrorMessage(RejectionReasonType type) {
    return RejectionReasonTypeUtil::errorMessage(type);
}

const RejectionReason& rejectionReasonDefaultInstance(RejectionReasonType type) {
    return RejectionReasonTypeUtil::defaultInstance(type);
}

RejectionReasonType rejectionReasonTypeValueOf(std::string_view typeName) {
    return RejectionReasonTypeUtil::valueOf(typeName);
}

std::optional<RejectionReasonType> rejectionReasonTypeSafeValueOf(std::string_view typeName) {
    return RejectionReasonTypeUtil::safeValueOf(typeName);
}

std::ostream& operator<<(std::ostream& os, RejectionReasonType type) {
    return os << RejectionReasonTypeUtil::name(type);
}

void to_json(nlohmann::json& j, RejectionReasonType type) {
    j = RejectionReasonTypeUtil::name(type);
}

void from_json(const nlohmann::json& j, RejectionReasonType& type) {
    type = RejectionReasonTypeUtil::fromJson(j);
}

// ============================================================================
// IConstruction
// ============================================================================

void IConstruction::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(constructionHooksMutex());
    constructionHooksSlot() = std::move(hooks);
}

IConstruction::RuntimeHooks IConstruction::getRuntimeHooks() {
    return currentConstructionHooks();
}

void IConstruction::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(constructionHooksMutex());
    constructionHooksSlot() = RuntimeHooks{};
}

bool IConstruction::shouldBeDisplayed(
    const logic::city::CityConstructions& cityConstructions) const {
    const auto hooks = currentConstructionHooks();
    const std::vector<std::string> queue = resolveConstructionQueue(hooks, cityConstructions);
    return shouldBeDisplayed(cityConstructions, queue);
}

// ============================================================================
// INonPerpetualConstruction
// ============================================================================

INonPerpetualConstruction& INonPerpetualConstruction::operator=(
    const INonPerpetualConstruction& other) {
    if (this != &other) {
        stats::INamed::operator=(other);
        uniques = other.uniques;
        invalidateUniqueCaches();
        cost = other.cost;
        hurryCostModifier = other.hurryCostModifier;
        requiredTech = other.requiredTech;
    }
    return *this;
}

INonPerpetualConstruction& INonPerpetualConstruction::operator=(
    INonPerpetualConstruction&& other) noexcept {
    if (this != &other) {
        stats::INamed::operator=(std::move(other));
        uniques = std::move(other.uniques);
        invalidateUniqueCaches();
        other.invalidateUniqueCaches();
        cost = other.cost;
        hurryCostModifier = other.hurryCostModifier;
        requiredTech = std::move(other.requiredTech);
    }
    return *this;
}

std::vector<std::string> INonPerpetualConstruction::legacyRequiredTechs() const {
    const auto& tech = getRequiredTech();
    if (!tech.has_value()) {
        return {};
    }
    return {*tech};
}

std::vector<RejectionReason> INonPerpetualConstruction::getRejectionReasons(
    const logic::city::CityConstructions& cityConstructions) const {
    const auto hooks = currentConstructionHooks();
    const std::vector<std::string> ownQueue = resolveConstructionQueue(hooks, cityConstructions);
    return getRejectionReasons(cityConstructions, ownQueue);
}

bool INonPerpetualConstruction::isBuildable(
    const logic::city::CityConstructions& cityConstructions,
    const std::vector<std::string>& ownQueue) const {
    return getRejectionReasons(cityConstructions, ownQueue).empty();
}

bool INonPerpetualConstruction::canBePurchasedWithStat(const logic::city::City* city,
                                                       stats::Stat stat) const {
    return PurchaseReasonUtil::purchasable(canBePurchasedWithStatReasons(city, stat));
}

PurchaseReason INonPerpetualConstruction::canBePurchasedWithStatReasons(
    const logic::city::City* city,
    stats::Stat stat) const {
    const auto hooks = currentConstructionHooks();
    const unique::GameContext gameContext =
        city != nullptr ? resolveCityState(hooks, *city) : unique::GameContext::emptyState();

    if (stat == stats::Stat::Production || stat == stats::Stat::Happiness) {
        return PurchaseReason::Invalid;
    }
    if (hasUnique(unique::UniqueType::CannotBePurchased, gameContext)) {
        return PurchaseReason::Unpurchasable;
    }

    const std::string& statName = stats::StatUtil::name(stat);

    // Can be purchased with [Stat] [inCityFilter]
    for (const unique::Unique* unique :
         getMatchingUniques(unique::UniqueType::CanBePurchasedWithStat,
                            unique::GameContext::ignoreConditionalsContext())) {
        if (unique == nullptr || unique->params.empty()) {
            continue;
        }
        if (unique->params[0] != statName) {
            continue;
        }
        if (city == nullptr) {
            return PurchaseReason::UniqueAllowed;
        }
        if (unique->params.size() >= 2 && unique->conditionalsApply(gameContext) &&
            hooks.cityMatchesInFilter && hooks.cityMatchesInFilter(*city, unique->params[1])) {
            return PurchaseReason::UniqueAllowed;
        }
    }

    // Can be purchased for [amount] [Stat] [inCityFilter]
    for (const unique::Unique* unique :
         getMatchingUniques(unique::UniqueType::CanBePurchasedForAmountStat,
                            unique::GameContext::ignoreConditionalsContext())) {
        if (unique == nullptr || unique->params.size() < 2) {
            continue;
        }
        if (unique->params[1] != statName) {
            continue;
        }
        if (city == nullptr) {
            return PurchaseReason::UniqueAllowed;
        }
        if (unique->params.size() >= 3 && unique->conditionalsApply(gameContext) &&
            hooks.cityMatchesInFilter && hooks.cityMatchesInFilter(*city, unique->params[2])) {
            return PurchaseReason::UniqueAllowed;
        }
    }

    if (stat == stats::Stat::Gold && !hasUnique(unique::UniqueType::Unbuildable, gameContext)) {
        return PurchaseReason::Allowed;
    }
    return PurchaseReason::NotAllowed;
}

bool INonPerpetualConstruction::isPurchasable(
    const logic::city::CityConstructions& cityConstructions) const {
    const auto hooks = currentConstructionHooks();
    // Buying a queued entry takes it out of the queue, so it must not count against itself.
    const std::vector<std::string> queueWithout =
        resolveQueueWithoutOneOf(hooks, cityConstructions, name);
    const std::vector<RejectionReason> rejectionReasons =
        getRejectionReasons(cityConstructions, queueWithout);
    return std::all_of(rejectionReasons.begin(), rejectionReasons.end(),
                       [](const RejectionReason& reason) {
                           return reason.type == RejectionReasonType::Unbuildable;
                       });
}

bool INonPerpetualConstruction::canBePurchasedWithAnyStat(const logic::city::City& city) const {
    for (stats::Stat stat : stats::StatUtil::statsUsableToBuy()) {
        if (canBePurchasedWithStat(&city, stat)) {
            return true;
        }
    }
    return false;
}

int INonPerpetualConstruction::getCivilopediaGoldCost() const {
    // Same as getBaseGoldCost, but without game-specific modifiers.
    const double base = 30.0 * static_cast<double>(static_cast<float>(getCost()));
    const double raw =
        std::pow(base, 0.75) * static_cast<double>(intToPercent(getHurryCostModifier())) / 10.0;
    return static_cast<int>(raw) * 10;
}

double INonPerpetualConstruction::getBaseGoldCost(
    const logic::civilization::Civilization& civInfo,
    const logic::city::City* city) const {
    // https://forums.civfanatics.com/threads/rush-buying-formula.393892/
    const double base = 30.0 * static_cast<double>(getProductionCost(civInfo, city));
    return std::pow(base, 0.75) * static_cast<double>(intToPercent(getHurryCostModifier()));
}

std::optional<float> INonPerpetualConstruction::getBaseBuyCost(const logic::city::City& city,
                                                               stats::Stat stat) const {
    const auto hooks = currentConstructionHooks();
    const unique::GameContext conditionalState = resolveCityState(hooks, city);
    const std::string& statName = stats::StatUtil::name(stat);

    const auto getSpeedStatModifier = [&]() -> float {
        return hooks.getCitySpeedStatCostModifier
                   ? hooks.getCitySpeedStatCostModifier(city, stat)
                   : 1.0f;
    };

    // Can be purchased for [amount] [Stat] [inCityFilter]
    std::optional<int> lowestAmount;
    for (const unique::Unique* unique :
         getMatchingUniques(unique::UniqueType::CanBePurchasedForAmountStat, conditionalState)) {
        if (unique == nullptr || unique->params.size() < 3) {
            continue;
        }
        if (unique->params[1] != statName) {
            continue;
        }
        if (!hooks.cityMatchesInFilter || !hooks.cityMatchesInFilter(city, unique->params[2])) {
            continue;
        }
        const int amount = parseIntStrict(unique->params[0]);
        if (!lowestAmount.has_value() || amount < *lowestAmount) {
            lowestAmount = amount;
        }
    }
    if (lowestAmount.has_value()) {
        return static_cast<float>(*lowestAmount) * getSpeedStatModifier();
    }

    if (stat == stats::Stat::Gold) {
        const logic::civilization::Civilization* civ = resolveCityCiv(hooks, city);
        if (civ == nullptr) {
            return std::nullopt;
        }
        return static_cast<float>(getBaseGoldCost(*civ, &city));
    }

    // Can be purchased with [Stat] [inCityFilter]
    for (const unique::Unique* unique :
         getMatchingUniques(unique::UniqueType::CanBePurchasedWithStat, conditionalState)) {
        if (unique == nullptr || unique->params.size() < 2) {
            continue;
        }
        if (unique->params[0] != statName) {
            continue;
        }
        if (hooks.cityMatchesInFilter && hooks.cityMatchesInFilter(city, unique->params[1])) {
            const int baseUnitBuyCost =
                hooks.getCityEraBaseUnitBuyCost ? hooks.getCityEraBaseUnitBuyCost(city) : 200;
            return static_cast<float>(baseUnitBuyCost) * getSpeedStatModifier();
        }
    }

    return std::nullopt;
}

int INonPerpetualConstruction::getCostForConstructionsIncreasingInPrice(
    int baseCost,
    int increaseCost,
    int previouslyBought) const {
    const float increaseFactor =
        (static_cast<float>(increaseCost) / 2.0f) *
        static_cast<float>(previouslyBought * previouslyBought + previouslyBought);
    return static_cast<int>(static_cast<float>(baseCost) + increaseFactor);
}

std::vector<const unique::Unique*> INonPerpetualConstruction::getMatchingUniquesNotConflicting(
    unique::UniqueType uniqueType,
    const unique::GameContext& gameContext) const {
    return getMatchingUniques(uniqueType, gameContext);
}

gdx::OrderedSet<std::string> INonPerpetualConstruction::requiredResources(
    const unique::GameContext& state) const {
    gdx::OrderedSet<std::string> result;
    const Counter<std::string> perTurn = getResourceRequirementsPerTurn(&state);
    for (const auto& [resourceName, amount] : perTurn) {
        (void)amount;
        result.insert(resourceName);
    }
    for (const unique::Unique* unique :
         getMatchingUniques(unique::UniqueType::CostsResources, state)) {
        if (unique != nullptr && unique->params.size() >= 2) {
            result.insert(unique->params[1]);
        }
    }
    return result;
}

Counter<std::string> INonPerpetualConstruction::getStockpiledResourceRequirements(
    const unique::GameContext& state) const {
    Counter<std::string> counter;
    const auto hooks = currentConstructionHooks();
    for (const unique::Unique* unique :
         getMatchingUniquesNotConflicting(unique::UniqueType::CostsResources, state)) {
        if (unique == nullptr || unique->params.size() < 2) {
            continue;
        }
        int amount = parseIntStrict(unique->params[0]);
        if (unique->isModifiedByGameSpeed() && state.gameInfo != nullptr &&
            hooks.getGameInfoSpeedModifier) {
            amount = static_cast<int>(static_cast<float>(amount) *
                                      hooks.getGameInfoSpeedModifier(*state.gameInfo));
        }
        counter.add(unique->params[1], amount);
    }
    return counter;
}

} // namespace unciv::models::ruleset
