#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <nlohmann/json.hpp>

namespace unciv::utils {

enum class ScreenOrientation {
    Landscape,
    Portrait,
    Auto
};

/** Returns all ScreenOrientation enum entries in declaration order. */
constexpr std::array<ScreenOrientation, 3> screenOrientationEntries() noexcept {
    return {ScreenOrientation::Landscape, ScreenOrientation::Portrait, ScreenOrientation::Auto};
}

/** Returns the untranslated description string of a ScreenOrientation. */
const std::string& screenOrientationDescription(ScreenOrientation orientation);

/** Returns the canonical enum identifier name ("Landscape", "Portrait", "Auto"). */
std::string_view screenOrientationName(ScreenOrientation orientation) noexcept;

/** Parses a canonical ScreenOrientation name, or returns std::nullopt if unrecognized. */
std::optional<ScreenOrientation> screenOrientationFromName(std::string_view name) noexcept;

/** Returns the translated display string of a ScreenOrientation (mirrors ScreenOrientation.toString()). */
std::string toString(ScreenOrientation orientation);

void to_json(nlohmann::json& j, ScreenOrientation orientation);
void from_json(const nlohmann::json& j, ScreenOrientation& orientation);

class ScreenMode {
public:
    virtual ~ScreenMode() = default;

    virtual int getId() const = 0;
    virtual bool hasUserSelectableSize() const { return false; }
    virtual std::string toString() const { return std::to_string(getId()); }
};

class PlatformDisplay {
public:
    virtual ~PlatformDisplay() = default;

    virtual void setScreenMode(int id, models::metadata::GameSettings& settings) {
        (void)id;
        (void)settings;
    }

    virtual gdx::OrderedMap<int, std::shared_ptr<ScreenMode>> getScreenModes() const {
        return {};
    }

    virtual bool hasCutout() const { return false; }
    virtual void setCutout(bool enabled) { (void)enabled; }

    virtual bool hasOrientation() const { return false; }
    virtual void setOrientation(ScreenOrientation orientation) { (void)orientation; }

    virtual bool hasUserSelectableSize(int id) const {
        (void)id;
        return false;
    }

    virtual bool hasSystemUiVisibility() const { return false; }
    virtual void setSystemUiVisibility(bool hide) { (void)hide; }
};

class Display {
public:
    using TranslatorFn = std::function<std::string(const std::string&)>;

    static std::shared_ptr<PlatformDisplay> platform;

    static PlatformDisplay& getPlatform();
    static void setPlatform(std::shared_ptr<PlatformDisplay> display);

    /** Registers an optional translation callback used by toString(ScreenOrientation). */
    static void setTranslator(TranslatorFn translator);
    static std::string translateText(const std::string& text);

    static bool hasOrientation();
    static void setOrientation(ScreenOrientation orientation);

    static bool hasCutout();
    static void setCutout(bool enabled);

    static gdx::OrderedMap<int, std::shared_ptr<ScreenMode>> getScreenModes();
    static void setScreenMode(int id, models::metadata::GameSettings& settings);

    static bool hasUserSelectableSize(int id);

    static bool hasSystemUiVisibility();
    static void setSystemUiVisibility(bool hide);
};

} // namespace unciv::utils
