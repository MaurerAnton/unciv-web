#pragma once

#include <string>

namespace unciv::ui::components {

/**
 * Utility formatting game years into localized calendar strings.
 *
 * Mirrors `com.unciv.ui.components.YearTextUtil` 1:1.
 */
class YearTextUtil {
public:
    YearTextUtil() = delete;

    /**
     * Converts a year to a human-readable year (e.g. "1800 AD" or "3000 BC")
     * while respecting the Maya calendar when [usesMayaCalendar] is true.
     */
    static std::string toYearText(int year, bool usesMayaCalendar);
};

} // namespace unciv::ui::components
