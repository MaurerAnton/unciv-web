#include "unciv/ui/screens/basescreen/SceneDebugMode.hpp"

#include "unciv/models/translations/TranslationExtensions.hpp"

#include <ostream>
#include <stdexcept>

namespace unciv::ui::screens::basescreen {

namespace {

constexpr std::array<SceneDebugMode, SCENE_DEBUG_MODE_COUNT> kEntries = {
    SceneDebugMode::None,
    SceneDebugMode::Tables,
    SceneDebugMode::All,
    SceneDebugMode::VisibleActors
};

const std::array<std::string, SCENE_DEBUG_MODE_COUNT>& namesTable() {
    static const std::array<std::string, SCENE_DEBUG_MODE_COUNT> kNames = {
        "None",
        "Tables",
        "All",
        "VisibleActors"
    };
    return kNames;
}

const std::array<std::string, SCENE_DEBUG_MODE_COUNT>& labelsTable() {
    static const std::array<std::string, SCENE_DEBUG_MODE_COUNT> kLabels = {
        "Off",
        "Tables",
        "All actors",
        "Visible actors"
    };
    return kLabels;
}

std::size_t toIndex(SceneDebugMode mode) noexcept {
    const int ord = static_cast<int>(mode);
    if (ord < 0 || static_cast<std::size_t>(ord) >= SCENE_DEBUG_MODE_COUNT) {
        return 0;
    }
    return static_cast<std::size_t>(ord);
}

} // namespace

const std::array<SceneDebugMode, SCENE_DEBUG_MODE_COUNT>& SceneDebugModeUtil::entries() noexcept {
    return kEntries;
}

const std::array<SceneDebugMode, SCENE_DEBUG_MODE_COUNT>& SceneDebugModeUtil::values() noexcept {
    return kEntries;
}

const std::string& SceneDebugModeUtil::name(SceneDebugMode mode) {
    return namesTable()[toIndex(mode)];
}

const std::string& SceneDebugModeUtil::label(SceneDebugMode mode) {
    return labelsTable()[toIndex(mode)];
}

SceneDebugMode SceneDebugModeUtil::next(SceneDebugMode mode) noexcept {
    const std::size_t nextIndex = (toIndex(mode) + 1U) % SCENE_DEBUG_MODE_COUNT;
    return kEntries[nextIndex];
}

std::string SceneDebugModeUtil::toString(SceneDebugMode mode) {
    return models::translations::tr(label(mode));
}

SceneDebugMode SceneDebugModeUtil::valueOf(std::string_view enumName) {
    if (const auto resolved = safeValueOf(enumName); resolved.has_value()) {
        return *resolved;
    }
    throw std::invalid_argument("No enum constant SceneDebugMode." + std::string(enumName));
}

std::optional<SceneDebugMode> SceneDebugModeUtil::safeValueOf(std::string_view enumName) {
    const auto& names = namesTable();
    for (std::size_t i = 0; i < SCENE_DEBUG_MODE_COUNT; ++i) {
        if (names[i] == enumName) {
            return kEntries[i];
        }
    }
    return std::nullopt;
}

nlohmann::json SceneDebugModeUtil::toJson(SceneDebugMode mode) {
    return nlohmann::json(name(mode));
}

SceneDebugMode SceneDebugModeUtil::fromJson(const nlohmann::json& j) {
    if (j.is_string()) {
        if (const auto resolved = safeValueOf(j.get<std::string>()); resolved.has_value()) {
            return *resolved;
        }
    } else if (j.is_number_integer()) {
        const int ord = j.get<int>();
        if (ord >= 0 && static_cast<std::size_t>(ord) < SCENE_DEBUG_MODE_COUNT) {
            return kEntries[static_cast<std::size_t>(ord)];
        }
    }
    return SceneDebugMode::None;
}

const std::string& sceneDebugModeName(SceneDebugMode mode) {
    return SceneDebugModeUtil::name(mode);
}

const std::string& sceneDebugModeLabel(SceneDebugMode mode) {
    return SceneDebugModeUtil::label(mode);
}

SceneDebugMode next(SceneDebugMode mode) noexcept {
    return SceneDebugModeUtil::next(mode);
}

std::string toString(SceneDebugMode mode) {
    return SceneDebugModeUtil::toString(mode);
}

std::ostream& operator<<(std::ostream& os, SceneDebugMode mode) {
    return os << toString(mode);
}

void to_json(nlohmann::json& j, SceneDebugMode mode) {
    j = SceneDebugModeUtil::toJson(mode);
}

void from_json(const nlohmann::json& j, SceneDebugMode& mode) {
    mode = SceneDebugModeUtil::fromJson(j);
}

} // namespace unciv::ui::screens::basescreen
