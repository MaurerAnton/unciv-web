#pragma once

#include "gdx/Graphics.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"

#include <array>
#include <cstddef>
#include <iosfwd>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <variant>

#include <nlohmann/json.hpp>

namespace unciv::ui::components {

/**
 * Base interface for classes the instances of which signify a distinctive type of look
 * and feel with which to draw arrows on the map.
 *
 * Mirrors `com.unciv.ui.components.MapArrowType` 1:1.
 */
class MapArrowType {
public:
    enum class Kind {
        UnitMovementMemory,
        MiscArrow,
        TintedMapArrow
    };

    virtual ~MapArrowType() = default;
    virtual Kind kind() const noexcept = 0;
    virtual std::unique_ptr<MapArrowType> clone() const = 0;
    virtual bool equals(const MapArrowType& other) const noexcept = 0;

    bool operator==(const MapArrowType& other) const noexcept { return equals(other); }
    bool operator!=(const MapArrowType& other) const noexcept { return !equals(other); }
};

/**
 * Enum constants describing how/why a unit changed position.
 * Each is also associated with an arrow type to draw on the map overlay.
 *
 * Aliases `unciv::logic::map::mapunit::UnitMovementMemoryType` so serialization and map logic
 * share a single type with exact upstream enumerator names:
 * `UnitMoved`, `UnitAttacked`, `UnitWithdrew`, `UnitTeleported`.
 */
using UnitMovementMemoryType = unciv::logic::map::mapunit::UnitMovementMemoryType;

inline constexpr std::size_t UNIT_MOVEMENT_MEMORY_TYPE_COUNT = 4;

/** All `UnitMovementMemoryType` enumerators in declaration order. */
const std::array<UnitMovementMemoryType, UNIT_MOVEMENT_MEMORY_TYPE_COUNT>&
unitMovementMemoryTypeEntries();

/** Polymorphic `MapArrowType` wrapper for a `UnitMovementMemoryType` value. */
class UnitMovementMemoryArrow final : public MapArrowType,
                                      public logic::IsPartOfGameInfoSerialization {
public:
    static constexpr bool isPartOfGameInfoSerialization = true;

    UnitMovementMemoryType type = UnitMovementMemoryType::UnitMoved;

    constexpr UnitMovementMemoryArrow() noexcept = default;
    constexpr explicit UnitMovementMemoryArrow(UnitMovementMemoryType arrowType) noexcept
        : type(arrowType) {}

    Kind kind() const noexcept override { return Kind::UnitMovementMemory; }
    std::unique_ptr<MapArrowType> clone() const override;
    bool equals(const MapArrowType& other) const noexcept override;

    nlohmann::json toJson() const;
    static UnitMovementMemoryArrow fromJson(const nlohmann::json& j);
};

/**
 * Enum constants describing assorted commonly used arrow types.
 *
 * Mirrors `com.unciv.ui.components.MiscArrowTypes` 1:1.
 */
enum class MiscArrowTypes {
    UnitMoving,
    UnitHasAttacked // For attacks that didn't result in moving into the target tile.
};

inline constexpr std::size_t MISC_ARROW_TYPES_COUNT = 2;

const std::array<MiscArrowTypes, MISC_ARROW_TYPES_COUNT>& miscArrowTypesEntries();
const std::string& miscArrowTypesName(MiscArrowTypes type);
MiscArrowTypes miscArrowTypesValueOf(std::string_view name);
std::optional<MiscArrowTypes> miscArrowTypesSafeValueOf(std::string_view name);
std::ostream& operator<<(std::ostream& os, MiscArrowTypes type);
void to_json(nlohmann::json& j, MiscArrowTypes type);
void from_json(const nlohmann::json& j, MiscArrowTypes& type);

/** Polymorphic `MapArrowType` wrapper for a `MiscArrowTypes` value. */
class MiscArrowType final : public MapArrowType {
public:
    MiscArrowTypes type = MiscArrowTypes::UnitMoving;

    constexpr MiscArrowType() noexcept = default;
    constexpr explicit MiscArrowType(MiscArrowTypes arrowType) noexcept : type(arrowType) {}

    Kind kind() const noexcept override { return Kind::MiscArrow; }
    std::unique_ptr<MapArrowType> clone() const override;
    bool equals(const MapArrowType& other) const noexcept override;
};

/**
 * Class for arrow types signifying that a generic arrow style should be used and tinted.
 *
 * Mirrors `data class TintedMapArrow(val color: Color) : MapArrowType` 1:1.
 */
class TintedMapArrow final : public MapArrowType {
public:
    gdx::Color color{1.0f, 1.0f, 1.0f, 1.0f};

    constexpr TintedMapArrow() noexcept = default;
    constexpr explicit TintedMapArrow(const gdx::Color& arrowColor) noexcept : color(arrowColor) {}

    Kind kind() const noexcept override { return Kind::TintedMapArrow; }
    std::unique_ptr<MapArrowType> clone() const override;
    bool equals(const MapArrowType& other) const noexcept override;

    bool operator==(const TintedMapArrow& other) const noexcept { return color == other.color; }
    bool operator!=(const TintedMapArrow& other) const noexcept { return !(*this == other); }
};

/** Value-type sum covering all three concrete `MapArrowType` implementations. */
using MapArrowVariant = std::variant<UnitMovementMemoryType, MiscArrowTypes, TintedMapArrow>;

/** Factory helpers producing polymorphic `MapArrowType` instances from enum values or variants. */
std::shared_ptr<MapArrowType> makeMapArrowType(UnitMovementMemoryType type);
std::shared_ptr<MapArrowType> makeMapArrowType(MiscArrowTypes type);
std::shared_ptr<MapArrowType> makeMapArrowType(const TintedMapArrow& arrow);
std::shared_ptr<MapArrowType> makeMapArrowType(const MapArrowVariant& arrow);

} // namespace unciv::ui::components
