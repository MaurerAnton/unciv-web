#include "unciv/ui/components/fonts/FontMetricsCommon.hpp"

#include <sstream>

namespace unciv::ui::components::fonts {

bool FontMetricsCommon::operator==(const FontMetricsCommon& other) const noexcept {
    return ascent == other.ascent &&
           descent == other.descent &&
           height == other.height &&
           leading == other.leading;
}

bool FontMetricsCommon::operator!=(const FontMetricsCommon& other) const noexcept {
    return !(*this == other);
}

std::string FontMetricsCommon::toString() const {
    std::ostringstream oss;
    oss << "FontMetricsCommon(ascent=" << ascent
        << ", descent=" << descent
        << ", height=" << height
        << ", leading=" << leading << ")";
    return oss.str();
}

} // namespace unciv::ui::components::fonts
