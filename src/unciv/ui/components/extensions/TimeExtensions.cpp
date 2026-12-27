#include "unciv/ui/components/extensions/TimeExtensions.hpp"

namespace unciv::ui::components::extensions {

bool isLargerThan(gdx::Duration lhs, gdx::Duration rhs) {
    return lhs > rhs;
}

bool isLargerThan(gdx::Instant lhs, gdx::Instant rhs) {
    return lhs > rhs;
}

} // namespace unciv::ui::components::extensions
