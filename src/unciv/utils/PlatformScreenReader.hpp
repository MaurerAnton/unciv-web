#pragma once

#include <memory>
#include <string>

namespace unciv::screenreader {
struct ScreenReaderNode;
} // namespace unciv::screenreader

namespace unciv::utils {

/**
 * How a platform talks to its screen reader. Reached through PlatformSpecific::getScreenReader().
 *
 * There are two kinds of screen reader API, and this serves both:
 * - Ones that take text and speak it, like NVDA's controller client or a plain text to speech voice, only need say().
 * - Ones where the app describes its widgets and the screen reader decides what to say, like AT-SPI (Orca) or TalkBack,
 *   override onFocus() to pass on the role, value and state of the ScreenReaderNode instead of a finished sentence.
 *
 * All methods are called on the GL thread unless noted, and must not block it.
 */
class PlatformScreenReader {
public:
    virtual ~PlatformScreenReader() = default;

    /** Whether a screen reader is running right now - this turns screen reader support on or off.
     *  Called every few seconds, not on the GL thread. */
    virtual bool isScreenReaderRunning() const { return false; }

    /** Speak text, which is already translated.
     *  @param text Already translated text to speak.
     *  @param interrupt Stop whatever is being said, otherwise wait for it to finish. */
    virtual void say(const std::string& text, bool interrupt) {
        (void)text;
        (void)interrupt;
    }

    /** The player moved the focus to node. spokenText is its description as text, possibly with some context. */
    virtual void onFocus(const screenreader::ScreenReaderNode& node, const std::string& spokenText) {
        (void)node;
        say(spokenText, true);
    }

    /** Default no-op screen reader implementation mirroring PlatformScreenReader.None. */
    class NoOpScreenReader;

    /** Singleton no-op screen reader instance mirroring PlatformScreenReader.None. */
    static PlatformScreenReader& none();

    /** Shared pointer to the singleton no-op screen reader instance. */
    static std::shared_ptr<PlatformScreenReader> noneShared();
};

class PlatformScreenReader::NoOpScreenReader final : public PlatformScreenReader {};

} // namespace unciv::utils
