#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/ui/screens/devconsole/CliInput.hpp"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace unciv::ui::screens::devconsole {

class DevConsolePopup;

/**
 * Encapsulates knowledge about developer console command parameter types for autocomplete.
 * Supports multi-type parameters via `ConsoleParameterTypeUtil::multiOptions`.
 *
 * Mirrors `com.unciv.ui.screens.devconsole.ConsoleParameterType` 1:1.
 */
enum class ConsoleParameterType {
    none,
    civName,
    unitName,
    promotionName,
    improvementName,
    featureName,
    terrainName,
    resourceName,
    stat,
    religionName,
    buildingName,
    direction,
    policyName,
    techName,
    cityName,
    triggeredCivUniqueTemplate,
    triggeredUnitUniqueTemplate,
    difficulty,
    boolean,
    diplomacyFlag,
    diplomaticModifier,
    newCivName,
    tileFilter,
    gpName,
    quest,
    cityState,
    unitAction
};

inline constexpr std::size_t CONSOLE_PARAMETER_TYPE_COUNT = 27;

/** Companion utilities and option generators mirroring `ConsoleParameterType` methods & companion. */
class ConsoleParameterTypeUtil {
public:
    static const std::array<ConsoleParameterType, CONSOLE_PARAMETER_TYPE_COUNT>& entries();
    static const std::array<ConsoleParameterType, CONSOLE_PARAMETER_TYPE_COUNT>& values();

    static const std::string& name(ConsoleParameterType type);
    static bool preferquoted(ConsoleParameterType type) noexcept;

    /** Safe lookup by exact constant name, defaulting to `ConsoleParameterType::none`. */
    static ConsoleParameterType safeValueOf(std::string_view nameValue);

    /** Returns raw autocomplete option strings for [type] against [gameInfo]. */
    static std::vector<std::string> getOptions(ConsoleParameterType type,
                                               const logic::GameInfo& gameInfo);

    /** Returns `CliInput` autocomplete options for a single parameter type name. */
    static std::vector<CliInput> getOptions(std::string_view nameValue, DevConsolePopup& console);

    /** Splits a pipe-delimited parameter spec (`a|b`) and concatenates options for each type. */
    static std::vector<CliInput> multiOptions(std::string_view nameValue, DevConsolePopup& console);

private:
    static std::vector<std::string> getTriggeredUniques(
        models::ruleset::unique::UniqueTarget target);
};

} // namespace unciv::ui::screens::devconsole
