#pragma once

#include <string>
#include <vector>

namespace unciv::ui::audio {

/**
 * Standard mood suffixes used when selecting music tracks.
 *
 * Mirrors `com.unciv.ui.audio.MusicMood` 1:1.
 */
class MusicMood {
public:
    MusicMood() = delete;

    static constexpr const char* Theme = "Theme";
    static constexpr const char* Peace = "Peace";
    static constexpr const char* War = "War";
    static constexpr const char* Defeat = "Defeat";
    static constexpr const char* Menu = "Menu";
    static constexpr const char* Ambient = "Ambient";
    static constexpr const char* Golden = "Golden";
    static constexpr const char* Wonder = "Wonder";
    static constexpr const char* Researched = "Researched";
    static constexpr const char* Victory = "Victory";

    /** Mirrors `val themeOrPeace = listOf(Theme, Peace)`. */
    static const std::vector<std::string> themeOrPeace;

    /** Initialization-order-safe accessor for `themeOrPeace`. */
    static const std::vector<std::string>& themeOrPeaceList();

    /** Mirrors `fun peaceOrWar(isAtWar: Boolean) = if (isAtWar) War else Peace`. */
    static std::string peaceOrWar(bool isAtWar);
};

} // namespace unciv::ui::audio
