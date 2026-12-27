#pragma once

#include "gdx/KotlinCompat.hpp"

namespace unciv::ui::components::extensions {

/** Mirrors `fun Duration.isLargerThan(other: Duration): Boolean = compareTo(other) > 0`. */
bool isLargerThan(gdx::Duration lhs, gdx::Duration rhs);

/** Mirrors `fun Instant.isLargerThan(other: Instant): Boolean = compareTo(other) > 0`. */
bool isLargerThan(gdx::Instant lhs, gdx::Instant rhs);

} // namespace unciv::ui::components::extensions
