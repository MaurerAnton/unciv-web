#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/map/MapParameters.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace unciv::ui::screens::mapeditorscreen {

/**
 * Individual generation steps supported by the Map Editor's Partial Generator tab,
 * together with parameter-copying callbacks that transfer step-relevant settings
 * from new parameters onto the active map's parameters.
 *
 * Mirrors `com.unciv.ui.screens.mapeditorscreen.MapGeneratorSteps` 1:1.
 */
enum class MapGeneratorSteps {
    None,
    All,
    Landmass,
    HumidityAndTemperature,
    Elevation,
    LakesAndCoast,
    Vegetation,
    RareFeatures,
    Ice,
    Continents,
    NaturalWonders,
    Rivers,
    Resources,
    AncientRuins
};

inline constexpr std::size_t MAP_GENERATOR_STEPS_COUNT = 14;

/** Function signature mirroring `copyParameters: ((MapParameters, MapParameters) -> Unit)?`. */
using MapGeneratorStepCopyParametersFn =
    std::function<void(const logic::map::MapParameters& newParameters,
                       logic::map::MapParameters& actualParameters)>;

/** Static metadata describing a [MapGeneratorSteps] enumerator. */
struct MapGeneratorStepInfo {
    MapGeneratorSteps step;
    std::string name;
    std::string label;
    bool hasCopyParameters = false;
};

/**
 * Companion utilities, metadata accessors, and parameter-copying helpers for [MapGeneratorSteps].
 */
class MapGeneratorStepsUtil {
public:
    MapGeneratorStepsUtil() = delete;

    static const std::array<MapGeneratorSteps, MAP_GENERATOR_STEPS_COUNT>& entries();
    static const std::array<MapGeneratorSteps, MAP_GENERATOR_STEPS_COUNT>& values();
    static const MapGeneratorStepInfo& info(MapGeneratorSteps step);

    static const std::string& name(MapGeneratorSteps step);
    static const std::string& label(MapGeneratorSteps step);
    static int ordinal(MapGeneratorSteps step) noexcept;

    /** Exact lookup by canonical enum name; throws `std::invalid_argument` if invalid. */
    static MapGeneratorSteps valueOf(std::string_view enumName);

    /** Safe lookup by canonical enum name, returning `std::nullopt` if absent. */
    static std::optional<MapGeneratorSteps> safeValueOf(std::string_view enumName);

    static bool isValid(std::string_view enumName);
    static const gdx::OrderedSet<std::string>& names();

    /** Returns `true` if [step] has a non-null `copyParameters` handler. */
    static bool hasCopyParameters(MapGeneratorSteps step) noexcept;

    /** Returns the `copyParameters` callback for [step], or empty `std::function` if none. */
    static MapGeneratorStepCopyParametersFn copyParametersFn(MapGeneratorSteps step);

    /**
     * Copies step-specific parameters from [newParameters] into [actualParameters] if
     * [step] defines a `copyParameters` handler (no-op otherwise).
     */
    static void copyParameters(MapGeneratorSteps step,
                               const logic::map::MapParameters& newParameters,
                               logic::map::MapParameters& actualParameters);

    static nlohmann::json toJson(MapGeneratorSteps step);
    static MapGeneratorSteps fromJson(const nlohmann::json& j);
};

// Free helper functions for ergonomic ADL access
const std::string& mapGeneratorStepName(MapGeneratorSteps step);
const std::string& mapGeneratorStepLabel(MapGeneratorSteps step);
bool mapGeneratorStepHasCopyParameters(MapGeneratorSteps step) noexcept;
void copyMapGeneratorStepParameters(MapGeneratorSteps step,
                                    const logic::map::MapParameters& newParameters,
                                    logic::map::MapParameters& actualParameters);

std::ostream& operator<<(std::ostream& os, MapGeneratorSteps step);
void to_json(nlohmann::json& j, MapGeneratorSteps step);
void from_json(const nlohmann::json& j, MapGeneratorSteps& step);

} // namespace unciv::ui::screens::mapeditorscreen
