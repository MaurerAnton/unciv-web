#pragma once

#include "gdx/KotlinCompat.hpp"
#include "gdx/Scene2D.hpp"

#include <array>
#include <cstddef>
#include <iosfwd>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace unciv::ui::popups::options {

class OptionsPopup;
class OptionsPopupTab;

/**
 * Enumerates all tabs displayed inside [OptionsPopup], along with their display labels,
 * icon paths, visibility predicates, and tab factories.
 *
 * Mirrors `com.unciv.ui.popups.options.OptionsPopupPages` 1:1.
 */
enum class OptionsPopupPages {
    About = 0,
    Display = 1,
    Gameplay = 2,
    Automation = 3,
    Language = 4,
    Sound = 5,
    Multiplayer = 6,
    Keys = 7,
    Advanced = 8,
    ModCheck = 9,
    Debug = 10
};

inline constexpr std::size_t OPTIONS_POPUP_PAGES_COUNT = 11;

/**
 * Companion utilities and metadata lookups mirroring `OptionsPopupPages` methods and companion object.
 */
class OptionsPopupPagesUtil {
public:
    OptionsPopupPagesUtil() = delete;

    /** All [OptionsPopupPages] entries in canonical declaration order. */
    static const std::array<OptionsPopupPages, OPTIONS_POPUP_PAGES_COUNT>& entries();

    /** Alias for `entries()` matching Java/Kotlin `values()`. */
    static const std::array<OptionsPopupPages, OPTIONS_POPUP_PAGES_COUNT>& values();

    /** Canonical Kotlin enum constant name (e.g. `"About"`, `"ModCheck"`). */
    static const std::string& name(OptionsPopupPages page);

    /** Untranslated UI tab label (e.g. `"Locate mod errors"` for `ModCheck`). */
    static const std::string& label(OptionsPopupPages page);

    /** Icon asset path or prefix (`iconPath`). */
    static const std::string& iconPath(OptionsPopupPages page);

    /** Zero-based declaration ordinal matching Kotlin `ordinal`. */
    static int ordinal(OptionsPopupPages page) noexcept;

    /** Whether [page] should be visible in [OptionsPopup] given [withDebug]. */
    static bool visible(OptionsPopupPages page, bool withDebug);

    /** Builds the tab header icon actor for [page] and [language]. */
    static std::shared_ptr<gdx::Image> getIcon(OptionsPopupPages page, const std::string& language);

    /** Constructs the [OptionsPopupTab] content widget for [page] bound to [optionsPopup]. */
    static std::shared_ptr<OptionsPopupTab> getContent(OptionsPopupPages page,
                                                       OptionsPopup& optionsPopup);

    /**
     * Looks up a page by its declaration ordinal (mirrors `OptionsPopupPages.get(ordinal)`).
     * Throws `std::out_of_range` if [ordinal] does not match any entry.
     */
    static OptionsPopupPages get(int ordinal);

    /** Alias for `get(ordinal)`. */
    static OptionsPopupPages fromOrdinal(int ordinal) { return get(ordinal); }

    /** Exact lookup by canonical enum constant name; throws `std::invalid_argument` if invalid. */
    static OptionsPopupPages valueOf(std::string_view pageName);

    /** Safe lookup by canonical enum constant name, returning `std::nullopt` if absent. */
    static std::optional<OptionsPopupPages> safeValueOf(std::string_view pageName);

    /** Returns `true` iff [pageName] matches a canonical [OptionsPopupPages] name. */
    static bool isValid(std::string_view pageName);

    /** Ordered set of all canonical enum constant names in declaration order. */
    static const gdx::OrderedSet<std::string>& names();

    static nlohmann::json toJson(OptionsPopupPages page);
    static OptionsPopupPages fromJson(const nlohmann::json& j);
};

// Free helper functions in `unciv::ui::popups::options` for ergonomic ADL access.
const std::string& optionsPopupPageName(OptionsPopupPages page);
const std::string& optionsPopupPageLabel(OptionsPopupPages page);
const std::string& optionsPopupPageIconPath(OptionsPopupPages page);
int optionsPopupPageOrdinal(OptionsPopupPages page) noexcept;

std::ostream& operator<<(std::ostream& os, OptionsPopupPages page);
void to_json(nlohmann::json& j, OptionsPopupPages page);
void from_json(const nlohmann::json& j, OptionsPopupPages& page);

} // namespace unciv::ui::popups::options

namespace std {

template <>
struct hash<unciv::ui::popups::options::OptionsPopupPages> {
    std::size_t operator()(unciv::ui::popups::options::OptionsPopupPages page) const noexcept {
        return std::hash<int>{}(static_cast<int>(page));
    }
};

} // namespace std
