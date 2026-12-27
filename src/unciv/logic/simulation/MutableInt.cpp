#include "unciv/logic/simulation/MutableInt.hpp"

#include "unciv/models/translations/TranslationExtensions.hpp"

#include <ostream>

namespace unciv::logic::simulation {

std::string MutableInt::toString() const {
    return models::translations::tr(value);
}

std::ostream& operator<<(std::ostream& os, const MutableInt& v) {
    return os << v.toString();
}

} // namespace unciv::logic::simulation
