#pragma once

#include "gdx/Graphics.hpp"
#include "unciv/Constants.hpp"
#include "unciv/ForwardDecls.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>

namespace unciv::ui::components {

/**
 * Maya Long Count calendar glyph constants, date calculation, Great Person cycle ability
 * trigger, and explanatory popup helper.
 *
 * Mirrors `com.unciv.ui.components.MayaCalendar` 1:1.
 */
class MayaCalendar {
public:
    /**
     * Structured description of all content needed to render the Maya Calendar explanation popup.
     */
    struct PopupDescriptor {
        std::string name = "MayaCalendar";
        std::string title = "The Mayan Long Count";
        int titleFontSize = Constants::headingFontSize;
        gdx::Color titleColor = gdx::Color::WHITE;
        gdx::Color separatorColor = gdx::Color::DARK_GRAY;
        std::string description =
            "Your scientists and theologians have devised a systematic approach to measuring "
            "long time spans - the Long Count. During the festivities whenever the current "
            "b'ak'tun ends, a Great Person will join you.";
        std::string yearText;
        std::string comparisonText;
        std::string mayaDateText;
        int mayaDateFontSize = 42;
        std::string breakdownText;
        std::function<void()> openVictoryScreen;
        bool forceOpen = true;
    };

    /**
     * Runtime callbacks decoupling `MayaCalendar` from higher-layer `WorldScreen`/`AutoPlay`,
     * `GameView`, and `Popup`.
     */
    struct RuntimeHooks {
        /** Mirrors `worldScreen.autoPlay.isAutoPlayingAndFullAutoPlayAI()`. */
        std::function<bool(const ui::screens::worldscreen::WorldScreen& worldScreen)>
            isAutoPlayingAndFullAutoPlayAI;

        /** Optional override mirroring `NextTurnAutomation.chooseGreatPerson(GameView(game, civ).civView)`. */
        std::function<void(logic::civilization::Civilization& civInfo)> chooseGreatPersonViaGameView;

        /** Mirrors `Popup(previousScreen).apply { ... }.open(true)`. */
        std::function<void(ui::screens::basescreen::BaseScreen& previousScreen,
                           const PopupDescriptor& descriptor)>
            openPopup;
    };

    MayaCalendar() = delete;

    // Glyphs / icons
    static constexpr const char* notificationIcon = "MayaCalendar/Maya";
    static constexpr const char* tunIcon = "MayaCalendar/Tun";
    static constexpr const char* katunIcon = "MayaCalendar/Katun";
    static constexpr const char* baktunIcon = "MayaCalendar/Baktun";

    // U+0DB8, U+0DB9, U+0DBA: arbitrary Sinhala code points used as Maya unit icons.
    static constexpr char32_t tun = 0x0DB8U;
    static constexpr char32_t katun = 0x0DB9U;
    static constexpr char32_t baktun = 0x0DBAU;

    // UTF-8 hex-escaped equivalents of tun, katun, baktun.
    static constexpr const char* tunUtf8 = "\xE0\xB6\xB8";
    static constexpr const char* katunUtf8 = "\xE0\xB6\xB9";
    static constexpr const char* baktunUtf8 = "\xE0\xB6\xBA";

    // Replacing Mayan numerals (U+1D2E0..U+1D2F3) with small roman numerals U+2170..U+2183.
    static constexpr char32_t zero = 0x2170U;
    static constexpr char32_t nineteen = 0x2183U;
    static constexpr const char* zeroUtf8 = "\xE2\x85\xB0";
    static constexpr const char* nineteenUtf8 = "\xE2\x86\x83";

    /** Encodes a Unicode code point to a UTF-8 std::string. */
    static std::string codePointToUtf8(char32_t codePoint);

    /** Returns the 20 Maya numeral glyph code points (`zero`..`nineteen`). */
    static const std::array<char32_t, 20>& digits();

    /** Returns the icon asset path for a Maya digit code point (`"MayaCalendar/0"`..`"MayaCalendar/19"`). */
    static std::string digitIcon(char32_t ch);

    /** Returns all 23 `(codePoint, iconPath)` pairs: tun, katun, baktun, and digits 0..19. */
    static const std::array<std::pair<char32_t, std::string>, 23>& allSymbols();

    /** Converts a non-negative base-10 integer into base-20 Maya numeral glyphs (UTF-8). */
    static std::string toMayaNumerals(int value);

    /** Converts a calendar year into its Maya Long Count glyph string (`<baktuns><baktun><katuns><katun><tuns><tun>`). */
    static std::string yearToMayaDate(int year);

    /** Checks for a new b'ak'tun cycle on turn start and triggers the Maya Great Person ability. */
    static void startTurnForMaya(logic::civilization::Civilization& civInfo);

    /** Builds the fully populated descriptor for the Maya Calendar popup (also useful for tests). */
    static PopupDescriptor buildPopupDescriptor(
        const logic::civilization::Civilization& civInfo,
        int year,
        std::function<void()> openVictoryScreen = nullptr);

    /**
     * Opens the UI popup explaining the Maya Long Count calendar display.
     * @param openVictoryScreen When non-empty, the popup also offers a "Victory status" button.
     */
    static void openPopup(ui::screens::basescreen::BaseScreen& previousScreen,
                          logic::civilization::Civilization& civInfo,
                          int year,
                          std::function<void()> openVictoryScreen = nullptr);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static constexpr const char* iconFolder = "MayaCalendar/";
    static constexpr int daysOn30000101BCE = 36000 + 5040 + 240 + 11;

    class MayaYear {
    public:
        int baktuns = 0;
        int katuns = 0;
        int tuns = 0;

        explicit MayaYear(int year);
        std::string toString() const;
    };

    static bool isNewCycle(int year, int otherYear);
};

/** Free helper mirroring Kotlin `MayaCalendar.toMayaNumerals()` extension on `Int`. */
std::string toMayaNumerals(int value);

} // namespace unciv::ui::components
