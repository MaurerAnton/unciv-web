#include "unciv/models/ruleset/tile/ResourceSupplyList.hpp"

#include "unciv/models/ruleset/tile/Terrain.hpp"

#include <algorithm>
#include <cstdint>
#include <mutex>
#include <ostream>
#include <utility>

namespace unciv::models::ruleset::tile {

namespace {

constexpr std::string_view kConstCityStates = "City-States";
constexpr std::size_t kInitialCapacity = 24;

std::mutex& supplyListHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

ResourceSupplyList::RuntimeHooks& supplyListHooksSlot() {
    static ResourceSupplyList::RuntimeHooks hooks;
    return hooks;
}

ResourceSupplyList::RuntimeHooks currentSupplyListHooks() {
    std::lock_guard<std::mutex> lock(supplyListHooksMutex());
    return supplyListHooksSlot();
}

int parseJsonInt(const nlohmann::json& elem, int fallback) {
    if (elem.is_number_integer()) {
        return elem.get<int>();
    }
    if (elem.is_number_unsigned()) {
        return static_cast<int>(elem.get<std::uint64_t>());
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
        const auto it = elem.find("value");
        if (it != elem.end()) {
            return parseJsonInt(*it, fallback);
        }
    }
    return fallback;
}

} // namespace

// ============================================================================
// ResourceSupplyList::ResourceSupply
// ============================================================================

ResourceSupplyList::ResourceSupply::ResourceSupply(TileResource resourceValue,
                                                   std::string originValue,
                                                   int amountValue)
    : resource(std::move(resourceValue)),
      origin(std::move(originValue)),
      amount(amountValue) {}

bool ResourceSupplyList::ResourceSupply::isCityStateOrTradeOrigin() const {
    return (origin == kConstCityStates || origin == "Trade") && amount > 0;
}

std::string ResourceSupplyList::ResourceSupply::toString() const {
    return std::to_string(amount) + " " + resource.name + " from " + origin;
}

ResourceSupplyList::ResourceSupply ResourceSupplyList::ResourceSupply::copy() const {
    return ResourceSupply(*this);
}

bool ResourceSupplyList::ResourceSupply::operator==(const ResourceSupply& other) const {
    return resource == other.resource &&
           origin == other.origin &&
           amount == other.amount;
}

nlohmann::json ResourceSupplyList::ResourceSupply::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    j["resource"] = resource.toJson();
    j["origin"] = origin;
    j["amount"] = amount;
    return j;
}

ResourceSupplyList::ResourceSupply ResourceSupplyList::ResourceSupply::fromJson(
    const nlohmann::json& j) {
    ResourceSupply result;
    if (!j.is_object()) {
        return result;
    }
    if (const auto it = j.find("resource"); it != j.end()) {
        if (it->is_object()) {
            result.resource = TileResource::fromJson(*it);
        } else if (it->is_string()) {
            result.resource = TileResource(it->get<std::string>());
        }
    }
    if (const auto it = j.find("origin"); it != j.end() && it->is_string()) {
        result.origin = it->get<std::string>();
    }
    if (const auto it = j.find("amount"); it != j.end() && !it->is_null()) {
        result.amount = parseJsonInt(*it, 0);
    }
    return result;
}

// ============================================================================
// ResourceSupplyList
// ============================================================================

const ResourceSupplyList ResourceSupplyList::emptyList{};

const ResourceSupplyList& ResourceSupplyList::getEmptyList() {
    static const ResourceSupplyList kEmpty;
    return kEmpty;
}

ResourceSupplyList::ResourceSupplyList(bool keepZeroAmounts)
    : keepZeroAmounts_(keepZeroAmounts) {
    entries_.reserve(kInitialCapacity);
}

bool ResourceSupplyList::remove(const ResourceSupply& element) {
    const auto it = std::find(entries_.begin(), entries_.end(), element);
    if (it == entries_.end()) {
        return false;
    }
    entries_.erase(it);
    return true;
}

const ResourceSupplyList::ResourceSupply* ResourceSupplyList::get(
    const TileResource& resource,
    std::string_view origin) const {
    for (const ResourceSupply& entry : entries_) {
        if (entry.resource.name == resource.name && entry.origin == origin) {
            return &entry;
        }
    }
    return nullptr;
}

ResourceSupplyList::ResourceSupply* ResourceSupplyList::get(const TileResource& resource,
                                                            std::string_view origin) {
    for (ResourceSupply& entry : entries_) {
        if (entry.resource.name == resource.name && entry.origin == origin) {
            return &entry;
        }
    }
    return nullptr;
}

int ResourceSupplyList::sumBy(std::string_view resourceName) const {
    int total = 0;
    for (const ResourceSupply& entry : entries_) {
        if (entry.resource.name == resourceName) {
            total += entry.amount;
        }
    }
    return total;
}

int ResourceSupplyList::sumBy(const TileResource& resource) const {
    int total = 0;
    for (const ResourceSupply& entry : entries_) {
        if (entry.resource == resource) {
            total += entry.amount;
        }
    }
    return total;
}

std::vector<std::string> ResourceSupplyList::origins() const {
    gdx::OrderedSet<std::string> distinctOrigins;
    for (const ResourceSupply& entry : entries_) {
        distinctOrigins.insert(entry.origin);
    }
    return distinctOrigins.toVector();
}

bool ResourceSupplyList::add(const ResourceSupply& element) {
    for (auto it = entries_.begin(); it != entries_.end(); ++it) {
        if (it->resource.name == element.resource.name && it->origin == element.origin) {
            it->amount += element.amount;
            if (keepZeroAmounts_ || it->amount != 0) {
                return false;
            }
            entries_.erase(it);
            return true;
        }
    }

    if (!keepZeroAmounts_ && element.amount == 0) {
        return false;
    }
    entries_.push_back(element);
    return true;
}

void ResourceSupplyList::add(const TileResource& resource,
                             const std::string& origin,
                             int amount) {
    add(ResourceSupply(resource, origin, amount));
}

void ResourceSupplyList::add(const TileResource* resource,
                             const std::string& origin,
                             int amount) {
    if (resource == nullptr) {
        return;
    }
    add(*resource, origin, amount);
}

void ResourceSupplyList::add(const ResourceSupplyList& resourceSupplyList) {
    if (this == &resourceSupplyList) {
        const Container snapshot = entries_;
        for (const ResourceSupply& entry : snapshot) {
            add(entry);
        }
        return;
    }
    for (const ResourceSupply& entry : resourceSupplyList.entries_) {
        add(entry);
    }
}

const TileResource* ResourceSupplyList::resolveRulesetTileResource(
    const Ruleset& ruleset,
    std::string_view resourceName) const {
    const auto hooks = currentSupplyListHooks();
    if (hooks.getRulesetTileResource) {
        return hooks.getRulesetTileResource(ruleset, resourceName);
    }
    const auto terrainHooks = Terrain::getRuntimeHooks();
    if (terrainHooks.getRulesetTileResources) {
        for (const TileResource* res : terrainHooks.getRulesetTileResources(ruleset)) {
            if (res != nullptr && res->name == resourceName) {
                return res;
            }
        }
    }
    return nullptr;
}

void ResourceSupplyList::subtractResourceRequirements(
    const Counter<std::string>& resourceRequirements,
    const Ruleset& ruleset,
    const std::string& origin) {
    for (const auto& [resourceName, amount] : resourceRequirements) {
        const TileResource* resource = resolveRulesetTileResource(ruleset, resourceName);
        if (resource == nullptr) {
            continue;
        }
        add(*resource, origin, -amount);
    }
}

void ResourceSupplyList::subtractResourceRequirements(
    const gdx::OrderedMap<std::string, int>& resourceRequirements,
    const Ruleset& ruleset,
    const std::string& origin) {
    for (const auto& [resourceName, amount] : resourceRequirements) {
        const TileResource* resource = resolveRulesetTileResource(ruleset, resourceName);
        if (resource == nullptr) {
            continue;
        }
        add(*resource, origin, -amount);
    }
}

void ResourceSupplyList::subtractResourceRequirements(
    const std::unordered_map<std::string, int>& resourceRequirements,
    const Ruleset& ruleset,
    const std::string& origin) {
    for (const auto& [resourceName, amount] : resourceRequirements) {
        const TileResource* resource = resolveRulesetTileResource(ruleset, resourceName);
        if (resource == nullptr) {
            continue;
        }
        add(*resource, origin, -amount);
    }
}

void ResourceSupplyList::subtractResourceRequirements(
    const std::map<std::string, int>& resourceRequirements,
    const Ruleset& ruleset,
    const std::string& origin) {
    for (const auto& [resourceName, amount] : resourceRequirements) {
        const TileResource* resource = resolveRulesetTileResource(ruleset, resourceName);
        if (resource == nullptr) {
            continue;
        }
        add(*resource, origin, -amount);
    }
}

ResourceSupplyList& ResourceSupplyList::addByResource(const ResourceSupplyList& fromList,
                                                      const std::string& newOrigin) {
    if (this == &fromList) {
        const Container snapshot = entries_;
        for (const ResourceSupply& entry : snapshot) {
            add(entry.resource, newOrigin, entry.amount);
        }
        return *this;
    }
    for (const ResourceSupply& entry : fromList.entries_) {
        add(entry.resource, newOrigin, entry.amount);
    }
    return *this;
}

void ResourceSupplyList::addPositiveByResource(const ResourceSupplyList& fromList,
                                               const std::string& newOrigin) {
    if (this == &fromList) {
        const Container snapshot = entries_;
        for (const ResourceSupply& entry : snapshot) {
            if (entry.amount > 0) {
                add(entry.resource, newOrigin, entry.amount);
            }
        }
        return;
    }
    for (const ResourceSupply& entry : fromList.entries_) {
        if (entry.amount > 0) {
            add(entry.resource, newOrigin, entry.amount);
        }
    }
}

ResourceSupplyList ResourceSupplyList::sumByResource(const std::string& newOrigin) const {
    ResourceSupplyList list(keepZeroAmounts_);
    list.addByResource(*this, newOrigin);
    return list;
}

ResourceSupplyList& ResourceSupplyList::removeAll(std::string_view origin) {
    entries_.erase(
        std::remove_if(entries_.begin(), entries_.end(),
                       [&](const ResourceSupply& entry) { return entry.origin == origin; }),
        entries_.end());
    return *this;
}

void ResourceSupplyList::applyModifiers(const gdx::OrderedMap<std::string, float>& modifiers) {
    if (modifiers.empty()) {
        return;
    }
    for (ResourceSupply& entry : entries_) {
        const float* modifier = modifiers.getPtr(entry.resource.name);
        if (modifier == nullptr) {
            continue;
        }
        entry.amount = static_cast<int>(static_cast<float>(entry.amount) * (*modifier));
    }
}

void ResourceSupplyList::applyModifiers(const std::unordered_map<std::string, float>& modifiers) {
    if (modifiers.empty()) {
        return;
    }
    for (ResourceSupply& entry : entries_) {
        const auto it = modifiers.find(entry.resource.name);
        if (it == modifiers.end()) {
            continue;
        }
        entry.amount = static_cast<int>(static_cast<float>(entry.amount) * it->second);
    }
}

void ResourceSupplyList::applyModifiers(const std::map<std::string, float>& modifiers) {
    if (modifiers.empty()) {
        return;
    }
    for (ResourceSupply& entry : entries_) {
        const auto it = modifiers.find(entry.resource.name);
        if (it == modifiers.end()) {
            continue;
        }
        entry.amount = static_cast<int>(static_cast<float>(entry.amount) * it->second);
    }
}

bool ResourceSupplyList::operator==(const ResourceSupplyList& other) const {
    return entries_ == other.entries_;
}

nlohmann::json ResourceSupplyList::toJson() const {
    nlohmann::json arr = nlohmann::json::array();
    for (const ResourceSupply& entry : entries_) {
        arr.push_back(entry.toJson());
    }
    return arr;
}

void ResourceSupplyList::loadFromJson(const nlohmann::json& j) {
    entries_.clear();
    if (j.is_array()) {
        for (const auto& elem : j) {
            add(ResourceSupply::fromJson(elem));
        }
    } else if (j.is_object()) {
        if (const auto it = j.find("keepZeroAmounts"); it != j.end() && it->is_boolean()) {
            keepZeroAmounts_ = it->get<bool>();
        }
        if (const auto it = j.find("entries"); it != j.end() && it->is_array()) {
            for (const auto& elem : *it) {
                add(ResourceSupply::fromJson(elem));
            }
        }
    }
}

ResourceSupplyList ResourceSupplyList::fromJson(const nlohmann::json& j) {
    ResourceSupplyList result;
    result.loadFromJson(j);
    return result;
}

void ResourceSupplyList::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(supplyListHooksMutex());
    supplyListHooksSlot() = std::move(hooks);
}

ResourceSupplyList::RuntimeHooks ResourceSupplyList::getRuntimeHooks() {
    return currentSupplyListHooks();
}

void ResourceSupplyList::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(supplyListHooksMutex());
    supplyListHooksSlot() = RuntimeHooks{};
}

std::ostream& operator<<(std::ostream& os, const ResourceSupplyList::ResourceSupply& supply) {
    return os << supply.toString();
}

void to_json(nlohmann::json& j, const ResourceSupplyList::ResourceSupply& supply) {
    j = supply.toJson();
}

void from_json(const nlohmann::json& j, ResourceSupplyList::ResourceSupply& supply) {
    supply = ResourceSupplyList::ResourceSupply::fromJson(j);
}

void to_json(nlohmann::json& j, const ResourceSupplyList& list) {
    j = list.toJson();
}

void from_json(const nlohmann::json& j, ResourceSupplyList& list) {
    list.loadFromJson(j);
}

} // namespace unciv::models::ruleset::tile
