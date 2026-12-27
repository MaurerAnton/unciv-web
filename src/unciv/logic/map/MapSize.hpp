#pragma once

#include "unciv/ForwardDecls.hpp"

#include <array>
#include <cstddef>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::logic::map {

/**
 * Encapsulates the "map size" concept without choosing a shape.
 *
 * Predefined sizes are kept in the Predefined enum; instances derived from these
 * have the same name and copied dimensions.
 * Custom sizes always have custom ("Custom") as name, even if created with the
 * exact same dimensions as a Predefined size.
 * Auto sizes similarly have autoSize ("Auto") as name; their sizes are changed
 * dynamically when the map is generated.
 *
 * Mirrors com.unciv.logic.map.MapSize 1:1.
 */
class MapSize {
public:
    /** Marker corresponding to com.unciv.logic.IsPartOfGameInfoSerialization. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    /** Predefined map sizes; their name appears in JSON only as a copy in MapSize. */
    enum class Predefined {
        Tiny,
        Small,
        Medium,
        Large,
        Huge
    };

    static constexpr std::size_t PREDEFINED_COUNT = 5;

    /** Metadata for each MapSize::Predefined entry. */
    struct PredefinedInfo {
        Predefined value;
        std::string name;
        int radius;
        int width;
        int height;
        float techCostMultiplier;
        float techCostPerCityModifier;
        float policyCostPerCityModifier;
    };

    /**
     * Not a Predefined enum value, but a string used in name to indicate user-defined
     * dimensions. Do not mistake for MapGeneratedMainType::custom.
     */
    static constexpr const char* custom = "Custom";

    /**
     * String used in name to indicate dynamically determined map size.
     * Mirrors Kotlin's `const val auto = "Auto"` (renamed because `auto` is a C++ keyword).
     */
    static constexpr const char* autoSize = "Auto";
    static constexpr const char* AUTO = "Auto";

    std::string name;
    int radius = 0;
    int width = 0;
    int height = 0;

    /** Default constructor mirroring Kotlin's private no-arg Json constructor `("", 0, 0, 0)`. */
    MapSize() = default;

    /** Constructs a MapSize copied from a Predefined entry. */
    explicit MapSize(Predefined size);

    /**
     * Constructs a MapSize by name: returns Auto if sizeName == "Auto", otherwise
     * the Predefined size resolved via predefinedSafeValueOf(sizeName).
     */
    explicit MapSize(std::string_view sizeName);

    /** Constructs a custom MapSize from a hexagonal radius and its equivalent rectangular size. */
    explicit MapSize(int radiusVal);

    /** Constructs a custom MapSize from width and height and their equivalent hexagonal radius. */
    MapSize(int widthVal, int heightVal);

    MapSize(const MapSize& other) = default;
    MapSize& operator=(const MapSize& other) = default;
    MapSize(MapSize&& other) noexcept = default;
    MapSize& operator=(MapSize&& other) noexcept = default;
    ~MapSize() = default;

    // --- Predefined enum helpers ---

    static const std::array<Predefined, PREDEFINED_COUNT>& predefinedEntries();
    static const PredefinedInfo& predefinedInfo(Predefined size);
    static const std::string& predefinedName(Predefined size);

    /** Looks up a Predefined size by name, falling back to Predefined::Tiny. */
    static Predefined predefinedSafeValueOf(std::string_view sizeName);

    // --- Companion factory properties & methods ---

    static MapSize Auto();
    static MapSize Tiny();
    static MapSize Small();
    static MapSize Medium();
    static MapSize Large();
    static MapSize Huge();

    /** Returns all predefined size names followed by "Auto". */
    static std::vector<std::string> names();

    // --- Instance methods ---

    MapSize clone() const;

    /**
     * Returns the matching Predefined size, or for custom/auto sizes the largest
     * Predefined size whose radius is <= this->radius (falling back to Tiny).
     */
    Predefined getPredefinedOrNextSmaller() const;

    /**
     * Validates custom dimensions and fixes them if too extreme.
     * @param worldWrap whether world wrap is enabled
     * @return std::nullopt if size was acceptable, otherwise untranslated reason message
     */
    std::optional<std::string> fixUndesiredSizes(bool worldWrap);

    /** For debugging and MapGenerator console output: "${width}x${height}" for Custom, else name. */
    std::string toString() const;

    bool operator==(const MapSize& other) const = default;
    bool operator!=(const MapSize& other) const = default;

    nlohmann::json toJson() const;
    static MapSize fromJson(const nlohmann::json& j);

private:
    MapSize(std::string nameVal, int radiusVal, int widthVal, int heightVal);

    void setNewRadius(int newRadius);
};

// Free helper functions for MapSize::Predefined and MapSize.
const MapSize::PredefinedInfo& predefinedInfo(MapSize::Predefined size);
const std::string& predefinedName(MapSize::Predefined size);
std::ostream& operator<<(std::ostream& os, MapSize::Predefined size);
std::ostream& operator<<(std::ostream& os, const MapSize& mapSize);

void to_json(nlohmann::json& j, MapSize::Predefined size);
void from_json(const nlohmann::json& j, MapSize::Predefined& size);
void to_json(nlohmann::json& j, const MapSize& mapSize);
void from_json(const nlohmann::json& j, MapSize& mapSize);

} // namespace unciv::logic::map
