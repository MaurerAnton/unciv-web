#include "unciv/models/ruleset/unit/UnitType.hpp"

#include "unciv/models/translations/TranslationExtensions.hpp"

#include <mutex>
#include <ostream>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace unciv::models::ruleset::unit {

namespace {

std::size_t movementTypeIndex(UnitMovementType type) {
    const int raw = static_cast<int>(type);
    if (raw < 0 || raw >= static_cast<int>(UNIT_MOVEMENT_TYPE_COUNT)) {
        throw std::invalid_argument("Invalid UnitMovementType enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<std::string, UNIT_MOVEMENT_TYPE_COUNT>& movementTypeNamesTable() {
    static const std::array<std::string, UNIT_MOVEMENT_TYPE_COUNT> kNames = {
        "Land",
        "Water",
        "Air"
    };
    return kNames;
}

const std::unordered_map<std::string, UnitMovementType>& movementTypeMap() {
    static const std::unordered_map<std::string, UnitMovementType> kMap = {
        {"Land", UnitMovementType::Land},
        {"Water", UnitMovementType::Water},
        {"Air", UnitMovementType::Air}
    };
    return kMap;
}

std::mutex& unitTypeHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

UnitType::Hooks& unitTypeHooksSlot() {
    static UnitType::Hooks hooks;
    return hooks;
}

UnitType::Hooks currentUnitTypeHooks() {
    std::lock_guard<std::mutex> lock(unitTypeHooksMutex());
    return unitTypeHooksSlot();
}

} // namespace

// --- UnitMovementTypeUtil ---

const std::array<UnitMovementType, UNIT_MOVEMENT_TYPE_COUNT>& UnitMovementTypeUtil::entries() {
    static const std::array<UnitMovementType, UNIT_MOVEMENT_TYPE_COUNT> kEntries = {
        UnitMovementType::Land,
        UnitMovementType::Water,
        UnitMovementType::Air
    };
    return kEntries;
}

const std::array<UnitMovementType, UNIT_MOVEMENT_TYPE_COUNT>& UnitMovementTypeUtil::values() {
    return entries();
}

const std::string& UnitMovementTypeUtil::name(UnitMovementType type) {
    return movementTypeNamesTable()[movementTypeIndex(type)];
}

int UnitMovementTypeUtil::ordinal(UnitMovementType type) {
    return static_cast<int>(movementTypeIndex(type));
}

UnitMovementType UnitMovementTypeUtil::valueOf(std::string_view typeName) {
    const auto parsed = safeValueOf(typeName);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant unciv::models::ruleset::unit::UnitMovementType." +
            std::string(typeName));
    }
    return *parsed;
}

std::optional<UnitMovementType> UnitMovementTypeUtil::safeValueOf(std::string_view typeName) {
    const auto& map = movementTypeMap();
    const auto it = map.find(std::string(typeName));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool UnitMovementTypeUtil::isValid(std::string_view typeName) {
    return safeValueOf(typeName).has_value();
}

const gdx::OrderedSet<std::string>& UnitMovementTypeUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = {
        "Land",
        "Water",
        "Air"
    };
    return kNames;
}

nlohmann::json UnitMovementTypeUtil::toJson(UnitMovementType type) {
    return nlohmann::json(name(type));
}

UnitMovementType UnitMovementTypeUtil::fromJson(const nlohmann::json& j) {
    if (!j.is_string()) {
        throw std::invalid_argument("Expected JSON string for UnitMovementType");
    }
    return valueOf(j.get<std::string>());
}

const std::string& unitMovementTypeName(UnitMovementType type) {
    return UnitMovementTypeUtil::name(type);
}

UnitMovementType unitMovementTypeValueOf(std::string_view typeName) {
    return UnitMovementTypeUtil::valueOf(typeName);
}

std::optional<UnitMovementType> unitMovementTypeSafeValueOf(std::string_view typeName) {
    return UnitMovementTypeUtil::safeValueOf(typeName);
}

std::ostream& operator<<(std::ostream& os, UnitMovementType type) {
    return os << UnitMovementTypeUtil::name(type);
}

void to_json(nlohmann::json& j, UnitMovementType type) {
    j = UnitMovementTypeUtil::name(type);
}

void from_json(const nlohmann::json& j, UnitMovementType& type) {
    type = UnitMovementTypeUtil::fromJson(j);
}

// --- UnitType ---

const UnitType UnitType::City("City", std::optional<std::string>("Land"));

const UnitType& UnitType::city() {
    static const UnitType kCity("City", std::optional<std::string>("Land"));
    return kCity;
}

UnitType::UnitType(std::string nameValue, std::optional<std::string> domain)
    : stats::INamed(std::move(nameValue)),
      movementType(std::move(domain)) {}

UnitType::UnitType(std::string nameValue, std::nullptr_t)
    : stats::INamed(std::move(nameValue)),
      movementType(std::nullopt) {}

std::string UnitType::makeLink() const {
    return "UnitType/" + name;
}

std::optional<UnitMovementType> UnitType::getMovementType() const {
    if (!hasCachedMovementType_ || cachedMovementTypeRaw_ != movementType) {
        if (!movementType.has_value()) {
            cachedMovementType_ = std::nullopt;
        } else {
            cachedMovementType_ = UnitMovementTypeUtil::valueOf(*movementType);
        }
        cachedMovementTypeRaw_ = movementType;
        hasCachedMovementType_ = true;
    }
    return cachedMovementType_;
}

void UnitType::invalidateMovementTypeCache() const {
    hasCachedMovementType_ = false;
    cachedMovementTypeRaw_.reset();
    cachedMovementType_.reset();
}

bool UnitType::isLandUnit() const {
    return getMovementType() == UnitMovementType::Land;
}

bool UnitType::isWaterUnit() const {
    return getMovementType() == UnitMovementType::Water;
}

bool UnitType::isAirUnit() const {
    return getMovementType() == UnitMovementType::Air;
}

bool UnitType::isDomain() const {
    return gdx::str::startsWith(name, DOMAIN_NAME_PREFIX);
}

bool UnitType::hasTagUnique(std::string_view tag) const {
    for (const std::string& uniqueText : uniques) {
        if (translations::equalsPlaceholderText(uniqueText, tag)) {
            return true;
        }
    }
    return false;
}

bool UnitType::matchesFilter(std::string_view filter) const {
    if (filter == "Land") {
        return isLandUnit();
    }
    if (filter == "Water") {
        return isWaterUnit();
    }
    if (filter == "Air") {
        return isAirUnit();
    }
    return filter == name || hasTagUnique(filter);
}

std::vector<nlohmann::json> UnitType::getCivilopediaTextLines(const Ruleset& ruleset) const {
    const auto hooks = currentUnitTypeHooks();
    if (hooks.getCivilopediaTextLines) {
        return hooks.getCivilopediaTextLines(*this, ruleset);
    }
    return civilopediaText;
}

UnitTypeSubCategory UnitType::getSubCategory() const {
    const std::optional<UnitMovementType> mt = getMovementType();
    if (!mt.has_value()) {
        return UnitTypeSubCategory{2000, "Other"};
    }
    const int sortGroup = UnitMovementTypeUtil::ordinal(*mt) * 2 + (isDomain() ? 0 : 1);
    return UnitTypeSubCategory{sortGroup, UnitMovementTypeUtil::name(*mt)};
}

UnitTypeSubCategory UnitType::getSubCategory(const Ruleset&) const {
    return getSubCategory();
}

int UnitType::getSortGroup() const {
    return getSubCategory().sortGroup;
}

int UnitType::getSortGroup(const Ruleset& ruleset) const {
    return getSubCategory(ruleset).sortGroup;
}

bool UnitType::isUsed(const Ruleset& ruleset) const {
    const auto hooks = currentUnitTypeHooks();
    if (hooks.isUsed) {
        return hooks.isUsed(ruleset, name);
    }
    return false;
}

bool UnitType::isUsedByUnitTypes(const std::vector<std::string>& unitTypeNames) const {
    for (const std::string& usedName : unitTypeNames) {
        if (usedName == name) {
            return true;
        }
    }
    return false;
}

std::vector<UnitType> UnitType::getDomainEntries() {
    std::vector<UnitType> entries;
    entries.reserve(UNIT_MOVEMENT_TYPE_COUNT);
    for (UnitMovementType mt : UnitMovementTypeUtil::entries()) {
        // Create virtual UnitTypes to describe the movement domains - Civilopedia only.
        // It is important that the name includes the [] everywhere (links, image getters, etc.)
        // so translation remains as cheap as possible.
        const std::string& mtName = UnitMovementTypeUtil::name(mt);
        entries.emplace_back("Domain: [" + mtName + "]", mtName);
    }
    return entries;
}

std::vector<UnitType> UnitType::getCivilopediaIterator(const Ruleset& ruleset) {
    std::vector<UnitType> result = getDomainEntries();
    const auto hooks = currentUnitTypeHooks();
    if (hooks.getRulesetUnitTypes) {
        for (const UnitType& ut : hooks.getRulesetUnitTypes(ruleset)) {
            if (ut.isUsed(ruleset)) {
                result.push_back(ut);
            }
        }
    }
    return result;
}

std::vector<UnitType> UnitType::getCivilopediaIterator(
    const std::vector<UnitType>& allUnitTypes,
    const std::function<bool(const UnitType&)>& isUsedPredicate) {
    std::vector<UnitType> result = getDomainEntries();
    for (const UnitType& ut : allUnitTypes) {
        if (!isUsedPredicate || isUsedPredicate(ut)) {
            result.push_back(ut);
        }
    }
    return result;
}

void UnitType::setHooks(Hooks hooks) {
    std::lock_guard<std::mutex> lock(unitTypeHooksMutex());
    unitTypeHooksSlot() = std::move(hooks);
}

void UnitType::clearHooks() {
    std::lock_guard<std::mutex> lock(unitTypeHooksMutex());
    unitTypeHooksSlot() = Hooks{};
}

UnitType UnitType::clone() const {
    UnitType copy;
    copy.name = name;
    copy.originRuleset = originRuleset;
    copy.uniques = uniques;
    copy.civilopediaText = civilopediaText;
    copy.movementType = movementType;
    return copy;
}

bool UnitType::equals(const UnitType& other) const {
    return name == other.name &&
           originRuleset == other.originRuleset &&
           uniques == other.uniques &&
           civilopediaText == other.civilopediaText &&
           movementType == other.movementType;
}

nlohmann::json UnitType::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    writeToJson(j);
    return j;
}

void UnitType::writeToJson(nlohmann::json& j) const {
    if (!j.is_object()) {
        j = nlohmann::json::object();
    }
    if (!name.empty()) {
        j["name"] = name;
    }
    if (movementType.has_value()) {
        j["movementType"] = *movementType;
    }
    if (!uniques.empty()) {
        j["uniques"] = uniques;
    }
    if (!civilopediaText.empty()) {
        j["civilopediaText"] = civilopediaText;
    }
    if (!originRuleset.empty()) {
        j["originRuleset"] = originRuleset;
    }
}

void UnitType::loadFromJson(const nlohmann::json& j) {
    name.clear();
    originRuleset.clear();
    uniques.clear();
    civilopediaText.clear();
    movementType.reset();
    invalidateMovementTypeCache();

    if (!j.is_object()) {
        return;
    }

    if (const auto it = j.find("name"); it != j.end() && it->is_string()) {
        name = it->get<std::string>();
    }
    if (const auto it = j.find("movementType"); it != j.end() && it->is_string()) {
        movementType = it->get<std::string>();
    }
    if (const auto it = j.find("uniques"); it != j.end() && it->is_array()) {
        uniques.reserve(it->size());
        for (const auto& elem : *it) {
            if (elem.is_string()) {
                uniques.push_back(elem.get<std::string>());
            }
        }
    }
    if (const auto it = j.find("civilopediaText"); it != j.end() && it->is_array()) {
        civilopediaText.reserve(it->size());
        for (const auto& elem : *it) {
            civilopediaText.push_back(elem);
        }
    }
    if (const auto it = j.find("originRuleset"); it != j.end() && it->is_string()) {
        originRuleset = it->get<std::string>();
    }
}

UnitType UnitType::fromJson(const nlohmann::json& j) {
    UnitType result;
    result.loadFromJson(j);
    return result;
}

void to_json(nlohmann::json& j, const UnitType& unitType) {
    j = unitType.toJson();
}

void from_json(const nlohmann::json& j, UnitType& unitType) {
    unitType.loadFromJson(j);
}

} // namespace unciv::models::ruleset::unit
