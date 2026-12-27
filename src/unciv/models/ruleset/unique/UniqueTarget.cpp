#include "unciv/models/ruleset/unique/UniqueTarget.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"

#include <ostream>
#include <stdexcept>
#include <unordered_map>

namespace unciv::models::ruleset::unique {

namespace {

std::size_t targetIndex(UniqueTarget target) {
    const int raw = static_cast<int>(target);
    if (raw < 0 || raw >= static_cast<int>(UNIQUE_TARGET_COUNT)) {
        throw std::invalid_argument("Invalid UniqueTarget enum value");
    }
    return static_cast<std::size_t>(raw);
}

std::size_t modifierTypeIndex(ModifierType type) {
    const int raw = static_cast<int>(type);
    if (raw < 0 || raw >= static_cast<int>(MODIFIER_TYPE_COUNT)) {
        throw std::invalid_argument("Invalid ModifierType enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<std::string, MODIFIER_TYPE_COUNT>& modifierTypeNameTable() {
    static const std::array<std::string, MODIFIER_TYPE_COUNT> kNames = {
        "None",
        "Conditional",
        "Other"
    };
    return kNames;
}

const std::array<UniqueTargetMetadata, UNIQUE_TARGET_COUNT>& metadataTable() {
    static const std::array<UniqueTargetMetadata, UNIQUE_TARGET_COUNT> kTable = {{
        {
            UniqueTarget::Triggerable,
            "Triggerable",
            "Uniques that have immediate, one-time effects. "
            "These can be added to techs to trigger when researched, to policies to trigger when adopted, "
            "to eras to trigger when reached, to buildings to trigger when built. "
            "Alternatively, you can add a TriggerCondition to them to make them into Global uniques that activate upon a specific event."
            "They can also be added to units to grant them the ability to trigger this effect as an action, "
            "which can be modified with UnitActionModifier and UnitTriggerCondition conditionals.",
            std::nullopt,
            ModifierType::None
        },
        {
            UniqueTarget::UnitTriggerable,
            "UnitTriggerable",
            "Uniques that have immediate, one-time effects on a unit."
            "They can be added to units (on unit, unit type, or promotion) to grant them the ability to trigger this effect as an action, "
            "which can be modified with UnitActionModifier and UnitTriggerCondition conditionals.",
            UniqueTarget::Triggerable,
            ModifierType::None
        },
        {
            UniqueTarget::Global,
            "Global",
            "Uniques that apply globally. "
            "Civs gain the abilities of these uniques from nation uniques, reached eras, researched techs, adopted policies, "
            "built buildings, religion 'founder' uniques, owned resources, and ruleset-wide global uniques.",
            UniqueTarget::Triggerable,
            ModifierType::None
        },
        // Civilization-specific
        {
            UniqueTarget::Nation,
            "Nation",
            "",
            UniqueTarget::Global,
            ModifierType::None
        },
        {
            UniqueTarget::Personality,
            "Personality",
            "",
            std::nullopt,
            ModifierType::None
        },
        {
            UniqueTarget::Era,
            "Era",
            "",
            UniqueTarget::Global,
            ModifierType::None
        },
        {
            UniqueTarget::Tech,
            "Tech",
            "",
            UniqueTarget::Global,
            ModifierType::None
        },
        {
            UniqueTarget::Policy,
            "Policy",
            "",
            UniqueTarget::Global,
            ModifierType::None
        },
        {
            UniqueTarget::FounderBelief,
            "FounderBelief",
            "Uniques for Founder and Enhancer type Beliefs, that will apply to the founder of this religion",
            UniqueTarget::Global,
            ModifierType::None
        },
        {
            UniqueTarget::FollowerBelief,
            "FollowerBelief",
            "Uniques for Pantheon and Follower type beliefs, that will apply to each city where the religion is the majority religion",
            UniqueTarget::Triggerable,
            ModifierType::None
        },
        // City-specific
        {
            UniqueTarget::Building,
            "Building",
            "",
            UniqueTarget::Global,
            ModifierType::None
        },
        {
            UniqueTarget::Wonder,
            "Wonder",
            "",
            UniqueTarget::Building,
            ModifierType::None
        },
        {
            UniqueTarget::InternationalProject,
            "InternationalProject",
            "",
            UniqueTarget::Building,
            ModifierType::None
        },
        // Unit-specific
        {
            UniqueTarget::UnitAction,
            "UnitAction",
            "Uniques that affect a unit's actions, and can be modified by UnitActionModifiers",
            UniqueTarget::UnitTriggerable,
            ModifierType::None
        },
        {
            UniqueTarget::Unit,
            "Unit",
            "Uniques that can be added to units, unit types, or promotions",
            UniqueTarget::UnitAction,
            ModifierType::None
        },
        {
            UniqueTarget::UnitType,
            "UnitType",
            "",
            UniqueTarget::Unit,
            ModifierType::None
        },
        {
            UniqueTarget::Promotion,
            "Promotion",
            "",
            UniqueTarget::Unit,
            ModifierType::None
        },
        // Tile-specific
        {
            UniqueTarget::Terrain,
            "Terrain",
            "",
            std::nullopt,
            ModifierType::None
        },
        {
            UniqueTarget::Improvement,
            "Improvement",
            "",
            UniqueTarget::Triggerable,
            ModifierType::None
        },
        {
            UniqueTarget::Resource,
            "Resource",
            "",
            UniqueTarget::Global,
            ModifierType::None
        },
        {
            UniqueTarget::Ruins,
            "Ruins",
            "",
            UniqueTarget::UnitTriggerable,
            ModifierType::None
        },
        // Other
        {
            UniqueTarget::GlobalUniques,
            "GlobalUniques",
            "",
            UniqueTarget::Global,
            ModifierType::None
        },
        {
            UniqueTarget::Speed,
            "Speed",
            "Speed uniques will be treated as part of GlobalUniques for the Speed selected in a game",
            UniqueTarget::GlobalUniques,
            ModifierType::None
        },
        {
            UniqueTarget::Difficulty,
            "Difficulty",
            "Difficulty uniques will be treated as part of GlobalUniques for the Difficulty selected in a game",
            UniqueTarget::GlobalUniques,
            ModifierType::None
        },
        {
            UniqueTarget::Tutorial,
            "Tutorial",
            "",
            std::nullopt,
            ModifierType::None
        },
        {
            UniqueTarget::CityState,
            "CityState",
            "",
            UniqueTarget::Global,
            ModifierType::None
        },
        {
            UniqueTarget::ModOptions,
            "ModOptions",
            "",
            std::nullopt,
            ModifierType::None
        },
        {
            UniqueTarget::Event,
            "Event",
            "",
            std::nullopt,
            ModifierType::None
        },
        {
            UniqueTarget::EventChoice,
            "EventChoice",
            "",
            UniqueTarget::UnitTriggerable,
            ModifierType::None
        },
        {
            UniqueTarget::Victory,
            "Victory",
            "Uniques that determine whether a victory can be achieved, and by whom",
            std::nullopt,
            ModifierType::None
        },
        // Modifiers
        {
            UniqueTarget::Conditional,
            "Conditional",
            "Modifiers that can be added to other uniques to limit when they will be active",
            std::nullopt,
            ModifierType::Conditional
        },
        {
            UniqueTarget::TriggerCondition,
            "TriggerCondition",
            "Special conditionals that can be added to Triggerable uniques, to make them activate upon specific actions.",
            std::nullopt,
            ModifierType::Other
        },
        {
            UniqueTarget::UnitTriggerCondition,
            "UnitTriggerCondition",
            "Special conditionals that can be added to UnitTriggerable uniques, to make them activate upon specific actions.",
            std::nullopt,
            ModifierType::Other
        },
        {
            UniqueTarget::UnitActionModifier,
            "UnitActionModifier",
            "Modifiers that can be added to UnitAction uniques as conditionals",
            std::nullopt,
            ModifierType::Other
        },
        {
            UniqueTarget::MetaModifier,
            "MetaModifier",
            "Modifiers that can be added to other uniques changing user experience, not their behavior",
            std::nullopt,
            ModifierType::Other
        }
    }};
    return kTable;
}

const std::unordered_map<std::string, UniqueTarget>& valuesAsMap() {
    static const std::unordered_map<std::string, UniqueTarget> kMap = [] {
        std::unordered_map<std::string, UniqueTarget> map;
        map.reserve(UNIQUE_TARGET_COUNT);
        for (const auto& meta : metadataTable()) {
            map.emplace(meta.name, meta.target);
        }
        return map;
    }();
    return kMap;
}

} // namespace

gdx::OrderedSet<UniqueTarget> UniqueTargetSet::toOrderedSet() const {
    gdx::OrderedSet<UniqueTarget> out;
    for (UniqueTarget target : *this) {
        out.insert(target);
    }
    return out;
}

std::unordered_set<UniqueTarget> UniqueTargetSet::toUnorderedSet() const {
    std::unordered_set<UniqueTarget> out;
    out.reserve(size());
    for (UniqueTarget target : *this) {
        out.insert(target);
    }
    return out;
}

std::vector<UniqueTarget> UniqueTargetSet::toVector() const {
    std::vector<UniqueTarget> out;
    out.reserve(size());
    for (UniqueTarget target : *this) {
        out.push_back(target);
    }
    return out;
}

const std::array<UniqueTarget, UNIQUE_TARGET_COUNT>& UniqueTargetUtil::entries() {
    return UniqueTargetSet::kAllTargets;
}

const std::array<UniqueTarget, UNIQUE_TARGET_COUNT>& UniqueTargetUtil::values() {
    return entries();
}

const UniqueTargetMetadata& UniqueTargetUtil::metadata(UniqueTarget target) {
    return metadataTable()[targetIndex(target)];
}

const std::string& UniqueTargetUtil::name(UniqueTarget target) {
    return metadata(target).name;
}

const std::string& UniqueTargetUtil::documentationString(UniqueTarget target) {
    return metadata(target).documentationString;
}

std::optional<UniqueTarget> UniqueTargetUtil::inheritsFrom(UniqueTarget target) {
    return metadata(target).inheritsFrom;
}

ModifierType UniqueTargetUtil::modifierType(UniqueTarget target) {
    return metadata(target).modifierType;
}

bool UniqueTargetUtil::canAcceptUniqueTarget(UniqueTarget self, UniqueTarget uniqueTarget) {
    if (self == uniqueTarget) {
        return true;
    }
    const auto parent = inheritsFrom(self);
    if (parent.has_value()) {
        return canAcceptUniqueTarget(*parent, uniqueTarget);
    }
    return false;
}

bool UniqueTargetUtil::isAcceptableModifierFor(
    UniqueTarget modifierTarget,
    bool uniqueIsTriggerable,
    std::optional<UniqueTarget> uniqueSourceObjectType,
    std::optional<UniqueType> uniqueType) {
    const UniqueTargetSet* targetSetPtr =
        uniqueType.has_value() ? &UniqueTypeUtil::targetTypes(*uniqueType) : nullptr;
    return isAcceptableModifierFor(
        modifierTarget, uniqueIsTriggerable, uniqueSourceObjectType, targetSetPtr);
}

bool UniqueTargetUtil::isAcceptableModifierFor(
    UniqueTarget modifierTarget,
    bool uniqueIsTriggerable,
    std::optional<UniqueTarget> uniqueSourceObjectType,
    const UniqueTargetSet* uniqueTargetTypes) {
    switch (modifierTarget) {
        case UniqueTarget::TriggerCondition:
            return uniqueIsTriggerable;

        case UniqueTarget::UnitTriggerCondition: {
            if (uniqueTargetTypes == nullptr) {
                return false;
            }
            // This is a triggerable of any kind that's on a unit - this can be also a timed triggerable
            if (uniqueIsTriggerable && uniqueSourceObjectType.has_value() &&
                canAcceptUniqueTarget(*uniqueSourceObjectType, UniqueTarget::Unit)) {
                return true;
            }
            // Also needs to accept triggerables
            for (UniqueTarget target : *uniqueTargetTypes) {
                if (canAcceptUniqueTarget(UniqueTarget::UnitTriggerable, target)) {
                    return true;
                }
            }
            return false;
        }

        case UniqueTarget::UnitActionModifier: {
            if (uniqueTargetTypes == nullptr) {
                return false;
            }
            // Also needs to accept triggerables
            for (UniqueTarget target : *uniqueTargetTypes) {
                if (canAcceptUniqueTarget(UniqueTarget::UnitAction, target)) {
                    return true;
                }
            }
            return false;
        }

        default:
            return true;
    }
}

const std::array<UniqueTarget, UniqueTargetUtil::DISPLAYABLE_COUNT>&
UniqueTargetUtil::displayable() {
    static const std::array<UniqueTarget, DISPLAYABLE_COUNT> kDisplayable = {
        UniqueTarget::Building,
        UniqueTarget::Unit,
        UniqueTarget::UnitType,
        UniqueTarget::Improvement,
        UniqueTarget::Tech,
        UniqueTarget::FollowerBelief,
        UniqueTarget::FounderBelief,
        UniqueTarget::Terrain,
        UniqueTarget::Resource,
        UniqueTarget::Policy,
        UniqueTarget::Promotion,
        UniqueTarget::Nation,
        UniqueTarget::Ruins,
        UniqueTarget::Speed,
        UniqueTarget::EventChoice,
        UniqueTarget::Difficulty
    };
    return kDisplayable;
}

const std::array<UniqueTarget, UniqueTargetUtil::CAN_INCLUDE_SUPPRESSION_COUNT>&
UniqueTargetUtil::canIncludeSuppression() {
    static const std::array<UniqueTarget, CAN_INCLUDE_SUPPRESSION_COUNT> kCanIncludeSuppression = {
        UniqueTarget::Triggerable,    // Includes Global and covers most IHasUnique's
        UniqueTarget::Terrain,        // IHasUnique targets without inheritsFrom
        UniqueTarget::Speed,
        UniqueTarget::ModOptions,     // For suppressions that target something that doesn't have Uniques
        UniqueTarget::MetaModifier    // Allows use as Conditional-like syntax
    };
    return kCanIncludeSuppression;
}

UniqueTarget UniqueTargetUtil::valueOf(std::string_view targetName) {
    const auto parsed = safeValueOf(targetName);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant unciv::models::ruleset::unique::UniqueTarget." +
            std::string(targetName));
    }
    return *parsed;
}

std::optional<UniqueTarget> UniqueTargetUtil::safeValueOf(std::string_view targetName) {
    const auto& map = valuesAsMap();
    const auto it = map.find(std::string(targetName));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool UniqueTargetUtil::isValid(std::string_view targetName) {
    return safeValueOf(targetName).has_value();
}

const gdx::OrderedSet<std::string>& UniqueTargetUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = [] {
        gdx::OrderedSet<std::string> out;
        for (const auto& meta : metadataTable()) {
            out.insert(meta.name);
        }
        return out;
    }();
    return kNames;
}

const std::string& UniqueTargetUtil::modifierTypeName(ModifierType type) {
    return modifierTypeNameTable()[modifierTypeIndex(type)];
}

ModifierType UniqueTargetUtil::modifierTypeValueOf(std::string_view name) {
    const auto parsed = modifierTypeSafeValueOf(name);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant unciv::models::ruleset::unique::ModifierType." +
            std::string(name));
    }
    return *parsed;
}

std::optional<ModifierType> UniqueTargetUtil::modifierTypeSafeValueOf(std::string_view name) {
    if (name == "None") {
        return ModifierType::None;
    }
    if (name == "Conditional") {
        return ModifierType::Conditional;
    }
    if (name == "Other") {
        return ModifierType::Other;
    }
    return std::nullopt;
}

nlohmann::json UniqueTargetUtil::toJson(UniqueTarget target) {
    return nlohmann::json(name(target));
}

UniqueTarget UniqueTargetUtil::fromJson(const nlohmann::json& j) {
    if (!j.is_string()) {
        throw std::invalid_argument("Expected JSON string for UniqueTarget");
    }
    return valueOf(j.get<std::string>());
}

nlohmann::json UniqueTargetUtil::toJson(const UniqueTargetSet& targets) {
    nlohmann::json arr = nlohmann::json::array();
    for (UniqueTarget target : targets) {
        arr.push_back(name(target));
    }
    return arr;
}

UniqueTargetSet UniqueTargetUtil::targetSetFromJson(const nlohmann::json& j) {
    if (!j.is_array()) {
        throw std::invalid_argument("Expected JSON array for UniqueTargetSet");
    }
    UniqueTargetSet result;
    for (const auto& item : j) {
        result.insert(fromJson(item));
    }
    return result;
}

nlohmann::json UniqueTargetUtil::toJson(ModifierType type) {
    return nlohmann::json(modifierTypeName(type));
}

ModifierType UniqueTargetUtil::modifierTypeFromJson(const nlohmann::json& j) {
    if (!j.is_string()) {
        throw std::invalid_argument("Expected JSON string for ModifierType");
    }
    return modifierTypeValueOf(j.get<std::string>());
}

const UniqueTargetMetadata& uniqueTargetMetadata(UniqueTarget target) {
    return UniqueTargetUtil::metadata(target);
}

const std::string& uniqueTargetName(UniqueTarget target) {
    return UniqueTargetUtil::name(target);
}

const std::string& uniqueTargetDocumentationString(UniqueTarget target) {
    return UniqueTargetUtil::documentationString(target);
}

std::optional<UniqueTarget> uniqueTargetInheritsFrom(UniqueTarget target) {
    return UniqueTargetUtil::inheritsFrom(target);
}

ModifierType uniqueTargetModifierType(UniqueTarget target) {
    return UniqueTargetUtil::modifierType(target);
}

bool canAcceptUniqueTarget(UniqueTarget self, UniqueTarget uniqueTarget) {
    return UniqueTargetUtil::canAcceptUniqueTarget(self, uniqueTarget);
}

bool isAcceptableModifierFor(
    UniqueTarget modifierTarget,
    bool uniqueIsTriggerable,
    std::optional<UniqueTarget> uniqueSourceObjectType,
    std::optional<UniqueType> uniqueType) {
    return UniqueTargetUtil::isAcceptableModifierFor(
        modifierTarget, uniqueIsTriggerable, uniqueSourceObjectType, uniqueType);
}

UniqueTarget uniqueTargetValueOf(std::string_view targetName) {
    return UniqueTargetUtil::valueOf(targetName);
}

std::optional<UniqueTarget> uniqueTargetSafeValueOf(std::string_view targetName) {
    return UniqueTargetUtil::safeValueOf(targetName);
}

std::string toString(UniqueTarget target) {
    return UniqueTargetUtil::name(target);
}

const std::string& modifierTypeName(ModifierType type) {
    return UniqueTargetUtil::modifierTypeName(type);
}

std::string toString(ModifierType type) {
    return UniqueTargetUtil::modifierTypeName(type);
}

ModifierType modifierTypeValueOf(std::string_view name) {
    return UniqueTargetUtil::modifierTypeValueOf(name);
}

std::optional<ModifierType> modifierTypeSafeValueOf(std::string_view name) {
    return UniqueTargetUtil::modifierTypeSafeValueOf(name);
}

std::ostream& operator<<(std::ostream& os, UniqueTarget target) {
    return os << UniqueTargetUtil::name(target);
}

std::ostream& operator<<(std::ostream& os, ModifierType type) {
    return os << UniqueTargetUtil::modifierTypeName(type);
}

void to_json(nlohmann::json& j, UniqueTarget target) {
    j = UniqueTargetUtil::name(target);
}

void from_json(const nlohmann::json& j, UniqueTarget& target) {
    target = UniqueTargetUtil::fromJson(j);
}

void to_json(nlohmann::json& j, const UniqueTargetSet& targets) {
    j = UniqueTargetUtil::toJson(targets);
}

void from_json(const nlohmann::json& j, UniqueTargetSet& targets) {
    targets = UniqueTargetUtil::targetSetFromJson(j);
}

void to_json(nlohmann::json& j, ModifierType type) {
    j = UniqueTargetUtil::modifierTypeName(type);
}

void from_json(const nlohmann::json& j, ModifierType& type) {
    type = UniqueTargetUtil::modifierTypeFromJson(j);
}

} // namespace unciv::models::ruleset::unique
