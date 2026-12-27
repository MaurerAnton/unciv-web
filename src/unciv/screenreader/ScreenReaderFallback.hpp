#pragma once

#include "gdx/Gdx.hpp"
#include "gdx/Scene2D.hpp"

#include <functional>
#include <optional>
#include <string>

namespace unciv::screenreader {

/// Last resort for controls that neither show text nor have a label set with semantics:
/// guesses from what is around.
class ScreenReaderFallback {
public:
    using RegionNameProvider = std::function<std::optional<std::string>(const gdx::Image&)>;

    static std::optional<std::string> label(const gdx::Actor* actor);

    /// The first picture's file or atlas region name: for anything from a ruleset
    /// (resources, nations, ...) that is its actual name.
    static std::optional<std::string> pictureName(const gdx::Actor* actor);

    /// Reads the Label immediately preceding this actor among its parent's children.
    static std::optional<std::string> captionBefore(const gdx::Actor* actor);

    /// "SaveGameScreen" becomes "Save game", capitalized like the game's own texts
    /// so that its translation is found.
    static std::string screenTitle(const std::string& screenClassName);
    static std::string screenTitle(const gdx::Screen& screen);
    static std::string screenTitle(const gdx::Stage& stage);

    /// Extracts an unqualified C++ class name from compiler RTTI (Itanium ABI or MSVC).
    static std::string extractSimpleClassName(const std::string& rttiName);

    /// Registers an optional provider for extracting AtlasRegion names from gdx::Image drawables.
    static void setRegionNameProvider(RegionNameProvider provider);
    static void clearRegionNameProvider();

private:
    static bool isBackgroundImageName(const std::string& name);
    static std::string splitWords(const std::string& name);
};

} // namespace unciv::screenreader
