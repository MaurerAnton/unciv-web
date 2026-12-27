#pragma once

#include <array>
#include <cstddef>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace unciv::ui::screens::basescreen {

/**
 * Controls what the "Scene2D debug mode" actually does.
 *
 * Can be used directly in a SelectBox.
 *
 * Note: regrettably, there is no way to have mouseover debug lines for the next ascendant Table
 * if there is one, falling back to the parent or hit actor if it is floating alone.
 *
 * Mirrors `com.unciv.ui.screens.basescreen.SceneDebugMode` 1:1.
 */
enum class SceneDebugMode {
    None,
    Tables,
    All,
    VisibleActors
};

inline constexpr std::size_t SCENE_DEBUG_MODE_COUNT = 4;

/**
 * Companion utilities, labels, cycling, localization, and JSON serialization
 * for [SceneDebugMode].
 */
class SceneDebugModeUtil {
public:
    SceneDebugModeUtil() = delete;

    static const std::array<SceneDebugMode, SCENE_DEBUG_MODE_COUNT>& entries() noexcept;
    static const std::array<SceneDebugMode, SCENE_DEBUG_MODE_COUNT>& values() noexcept;

    /** Canonical Kotlin enum constant name (e.g. `"None"`, `"VisibleActors"`). */
    static const std::string& name(SceneDebugMode mode);

    /** Untranslated UI label (`"Off"`, `"Tables"`, `"All actors"`, `"Visible actors"`). */
    static const std::string& label(SceneDebugMode mode);

    static constexpr int ordinal(SceneDebugMode mode) noexcept {
        return static_cast<int>(mode);
    }

    /** True for any mode except [SceneDebugMode::None]. Mirrors `val active`. */
    static constexpr bool isActive(SceneDebugMode mode) noexcept {
        return mode != SceneDebugMode::None;
    }

    /** Cycles to the next [SceneDebugMode] entry, wrapping around. Mirrors `fun next()`. */
    static SceneDebugMode next(SceneDebugMode mode) noexcept;

    /** Returns the translated label (`label.tr()`). Mirrors `override fun toString()`. */
    static std::string toString(SceneDebugMode mode);

    /** Lookup by canonical enum name; throws `std::invalid_argument` if unrecognized. */
    static SceneDebugMode valueOf(std::string_view enumName);

    /** Safe lookup by canonical enum name, returning `std::nullopt` if unrecognized. */
    static std::optional<SceneDebugMode> safeValueOf(std::string_view enumName);

    static nlohmann::json toJson(SceneDebugMode mode);
    static SceneDebugMode fromJson(const nlohmann::json& j);
};

// Free helper functions in `unciv::ui::screens::basescreen` for ergonomic ADL access.
const std::string& sceneDebugModeName(SceneDebugMode mode);
const std::string& sceneDebugModeLabel(SceneDebugMode mode);

constexpr bool isActive(SceneDebugMode mode) noexcept {
    return SceneDebugModeUtil::isActive(mode);
}

SceneDebugMode next(SceneDebugMode mode) noexcept;
std::string toString(SceneDebugMode mode);

std::ostream& operator<<(std::ostream& os, SceneDebugMode mode);
void to_json(nlohmann::json& j, SceneDebugMode mode);
void from_json(const nlohmann::json& j, SceneDebugMode& mode);

} // namespace unciv::ui::screens::basescreen
