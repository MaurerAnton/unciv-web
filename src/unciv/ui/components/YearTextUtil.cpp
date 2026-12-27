#include "unciv/ui/components/YearTextUtil.hpp"

#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/MayaCalendar.hpp"

#include <cstdlib>

namespace unciv::ui::components {

std::string YearTextUtil::toYearText(int year, bool usesMayaCalendar) {
    std::string yearText;
    if (usesMayaCalendar) {
        yearText = MayaCalendar::yearToMayaDate(year);
    } else {
        const long long absYear = std::llabs(static_cast<long long>(year));
        yearText = "[" + std::to_string(absYear) + "] " + (year < 0 ? "BC" : "AD");
    }
    return models::translations::tr(yearText);
}

} // namespace unciv::ui::components
