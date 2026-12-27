#include "unciv/utils/Display.hpp"

#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::utils {

namespace {

PlatformDisplay& defaultPlatformDisplay() {
    static PlatformDisplay fallback;
    return fallback;
}

std::mutex& translatorMutex() {
    static std::mutex mtx;
    return mtx;
}

Display::TranslatorFn& registeredTranslator() {
    static Display::TranslatorFn fn;
    return fn;
}

} // namespace

const std::string& screenOrientationDescription(ScreenOrientation orientation) {
    static const std::string kLandscape = "Landscape (fixed)";
    static const std::string kPortrait = "Portrait (fixed)";
    static const std::string kAuto = "Auto (sensor adjusted)";
    switch (orientation) {
        case ScreenOrientation::Landscape: return kLandscape;
        case ScreenOrientation::Portrait: return kPortrait;
        case ScreenOrientation::Auto: return kAuto;
    }
    return kLandscape;
}

std::string_view screenOrientationName(ScreenOrientation orientation) noexcept {
    switch (orientation) {
        case ScreenOrientation::Landscape: return "Landscape";
        case ScreenOrientation::Portrait: return "Portrait";
        case ScreenOrientation::Auto: return "Auto";
    }
    return "Landscape";
}

std::optional<ScreenOrientation> screenOrientationFromName(std::string_view name) noexcept {
    if (name == "Landscape") return ScreenOrientation::Landscape;
    if (name == "Portrait") return ScreenOrientation::Portrait;
    if (name == "Auto") return ScreenOrientation::Auto;
    return std::nullopt;
}

std::string toString(ScreenOrientation orientation) {
    return Display::translateText(screenOrientationDescription(orientation));
}

void to_json(nlohmann::json& j, ScreenOrientation orientation) {
    j = std::string(screenOrientationName(orientation));
}

void from_json(const nlohmann::json& j, ScreenOrientation& orientation) {
    if (j.is_string()) {
        auto parsed = screenOrientationFromName(j.get<std::string>());
        if (parsed.has_value()) {
            orientation = *parsed;
            return;
        }
    }
    throw std::invalid_argument("Invalid ScreenOrientation JSON value");
}

std::shared_ptr<PlatformDisplay> Display::platform = nullptr;

PlatformDisplay& Display::getPlatform() {
    if (platform != nullptr) {
        return *platform;
    }
    return defaultPlatformDisplay();
}

void Display::setPlatform(std::shared_ptr<PlatformDisplay> display) {
    platform = std::move(display);
}

void Display::setTranslator(TranslatorFn translator) {
    std::lock_guard<std::mutex> lock(translatorMutex());
    registeredTranslator() = std::move(translator);
}

std::string Display::translateText(const std::string& text) {
    TranslatorFn fn;
    {
        std::lock_guard<std::mutex> lock(translatorMutex());
        fn = registeredTranslator();
    }
    if (fn) {
        return fn(text);
    }
    return text;
}

bool Display::hasOrientation() {
    return getPlatform().hasOrientation();
}

void Display::setOrientation(ScreenOrientation orientation) {
    getPlatform().setOrientation(orientation);
}

bool Display::hasCutout() {
    return getPlatform().hasCutout();
}

void Display::setCutout(bool enabled) {
    getPlatform().setCutout(enabled);
}

gdx::OrderedMap<int, std::shared_ptr<ScreenMode>> Display::getScreenModes() {
    return getPlatform().getScreenModes();
}

void Display::setScreenMode(int id, models::metadata::GameSettings& settings) {
    getPlatform().setScreenMode(id, settings);
}

bool Display::hasUserSelectableSize(int id) {
    return getPlatform().hasUserSelectableSize(id);
}

bool Display::hasSystemUiVisibility() {
    return getPlatform().hasSystemUiVisibility();
}

void Display::setSystemUiVisibility(bool hide) {
    getPlatform().setSystemUiVisibility(hide);
}

} // namespace unciv::utils
