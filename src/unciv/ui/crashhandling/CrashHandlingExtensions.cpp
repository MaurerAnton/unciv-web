#include "unciv/ui/crashhandling/CrashHandlingExtensions.hpp"

#include <utility>

namespace unciv::ui::crashhandling {

std::function<void()> wrapCrashHandlingUnitFunction(std::function<void()> fn) {
    return wrapCrashHandlingUnit(std::move(fn));
}

} // namespace unciv::ui::crashhandling
