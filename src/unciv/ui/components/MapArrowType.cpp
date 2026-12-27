#include "unciv/ui/components/MapArrowType.hpp"

#include "unciv/json/UncivJson.hpp"

#include <ostream>
#include <stdexcept>

namespace unciv::ui::components {

const std::array<UnitMovementMemoryType, UNIT_MOVEMENT_MEMORY_TYPE_COUNT>&
unitMovementMemoryTypeEntries() {
    static const std::array<UnitMovementMemoryType, UNIT_MOVEMENT_MEMORY_TYPE_COUNT> kEntries = {
        UnitMovementMemoryType::UnitMoved,
        UnitMovementMemoryType::UnitAttacked,
        UnitMovementMemoryType::UnitWithdrew,
        UnitMovementMemoryType::UnitTeleported,
    };
    return kEntries;
}

std::unique_ptr<MapArrowType> UnitMovementMemoryArrow::clone() const {
    return std::make_unique<UnitMovementMemoryArrow>(type);
}

bool UnitMovementMemoryArrow::equals(const MapArrowType& other) const noexcept {
    if (other.kind() != Kind::UnitMovementMemory) {
        return false;
    }
    const auto& rhs = static_cast<const UnitMovementMemoryArrow&>(other);
    return type == rhs.type;
}

nlohmann::json UnitMovementMemoryArrow::toJson() const {
    nlohmann::json j;
    unciv::logic::map::mapunit::to_json(j, type);
    return j;
}

UnitMovementMemoryArrow UnitMovementMemoryArrow::fromJson(const nlohmann::json& j) {
    UnitMovementMemoryType parsed = UnitMovementMemoryType::UnitMoved;
    unciv::logic::map::mapunit::from_json(j, parsed);
    return UnitMovementMemoryArrow(parsed);
}

const std::array<MiscArrowTypes, MISC_ARROW_TYPES_COUNT>& miscArrowTypesEntries() {
    static const std::array<MiscArrowTypes, MISC_ARROW_TYPES_COUNT> kEntries = {
        MiscArrowTypes::UnitMoving,
        MiscArrowTypes::UnitHasAttacked,
    };
    return kEntries;
}

const std::string& miscArrowTypesName(MiscArrowTypes type) {
    static const std::string kMoving = "UnitMoving";
    static const std::string kHasAttacked = "UnitHasAttacked";
    switch (type) {
        case MiscArrowTypes::UnitMoving:
            return kMoving;
        case MiscArrowTypes::UnitHasAttacked:
            return kHasAttacked;
    }
    return kMoving;
}

MiscArrowTypes miscArrowTypesValueOf(std::string_view name) {
    if (const auto parsed = miscArrowTypesSafeValueOf(name)) {
        return *parsed;
    }
    throw std::invalid_argument("Invalid MiscArrowTypes: " + std::string(name));
}

std::optional<MiscArrowTypes> miscArrowTypesSafeValueOf(std::string_view name) {
    if (name == "UnitMoving") return MiscArrowTypes::UnitMoving;
    if (name == "UnitHasAttacked") return MiscArrowTypes::UnitHasAttacked;
    return std::nullopt;
}

std::ostream& operator<<(std::ostream& os, MiscArrowTypes type) {
    return os << miscArrowTypesName(type);
}

void to_json(nlohmann::json& j, MiscArrowTypes type) {
    j = miscArrowTypesName(type);
}

void from_json(const nlohmann::json& j, MiscArrowTypes& type) {
    const nlohmann::json& val = unciv::json::detail::unwrapGdxValue(j);
    if (val.is_string()) {
        if (const auto parsed = miscArrowTypesSafeValueOf(val.get_ref<const std::string&>())) {
            type = *parsed;
            return;
        }
    }
    throw std::invalid_argument("Invalid MiscArrowTypes JSON value");
}

std::unique_ptr<MapArrowType> MiscArrowType::clone() const {
    return std::make_unique<MiscArrowType>(type);
}

bool MiscArrowType::equals(const MapArrowType& other) const noexcept {
    if (other.kind() != Kind::MiscArrow) {
        return false;
    }
    const auto& rhs = static_cast<const MiscArrowType&>(other);
    return type == rhs.type;
}

std::unique_ptr<MapArrowType> TintedMapArrow::clone() const {
    return std::make_unique<TintedMapArrow>(color);
}

bool TintedMapArrow::equals(const MapArrowType& other) const noexcept {
    if (other.kind() != Kind::TintedMapArrow) {
        return false;
    }
    const auto& rhs = static_cast<const TintedMapArrow&>(other);
    return color == rhs.color;
}

std::shared_ptr<MapArrowType> makeMapArrowType(UnitMovementMemoryType type) {
    return std::make_shared<UnitMovementMemoryArrow>(type);
}

std::shared_ptr<MapArrowType> makeMapArrowType(MiscArrowTypes type) {
    return std::make_shared<MiscArrowType>(type);
}

std::shared_ptr<MapArrowType> makeMapArrowType(const TintedMapArrow& arrow) {
    return std::make_shared<TintedMapArrow>(arrow);
}

std::shared_ptr<MapArrowType> makeMapArrowType(const MapArrowVariant& arrow) {
    if (const auto* mem = std::get_if<UnitMovementMemoryType>(&arrow)) {
        return makeMapArrowType(*mem);
    }
    if (const auto* misc = std::get_if<MiscArrowTypes>(&arrow)) {
        return makeMapArrowType(*misc);
    }
    return makeMapArrowType(std::get<TintedMapArrow>(arrow));
}

} // namespace unciv::ui::components
