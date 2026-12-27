#include "unciv/ui/screens/civilopediascreen/SimpleCivilopediaText.hpp"

#include "unciv/ui/screens/civilopediascreen/ICivilopediaText.hpp"

#include <utility>

namespace unciv::ui::screens::civilopediascreen {

SimpleCivilopediaText::SimpleCivilopediaText(std::vector<FormattedLine> civilopediaTextValue)
    : civilopediaText_(std::move(civilopediaTextValue)) {}

SimpleCivilopediaText::SimpleCivilopediaText(const std::vector<std::string>& strings) {
    civilopediaText_.reserve(strings.size());
    for (const std::string& text : strings) {
        civilopediaText_.emplace_back(text);
    }
}

SimpleCivilopediaText::SimpleCivilopediaText(const std::vector<FormattedLine>& first,
                                             const std::vector<std::string>& strings) {
    civilopediaText_.reserve(first.size() + strings.size());
    civilopediaText_.insert(civilopediaText_.end(), first.begin(), first.end());
    for (const std::string& text : strings) {
        civilopediaText_.emplace_back(text);
    }
}

} // namespace unciv::ui::screens::civilopediascreen
