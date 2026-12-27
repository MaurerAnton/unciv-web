#pragma once

#include "gdx/Graphics.hpp"

#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::app::desktop {

/**
 * Configuration settings mirroring `com.badlogic.gdx.tools.texturepacker.TexturePacker.Settings`.
 * Defined at namespace scope so methods on `ImagePacker` can accept it cleanly across all C++20 compilers.
 */
struct TexturePackerSettings {
    bool pot = true;
    bool multipleOfFour = false;
    int paddingX = 2;
    int paddingY = 2;
    bool edgePadding = true;
    bool duplicatePadding = false;
    bool rotation = false;
    int minWidth = 16;
    int minHeight = 16;
    int maxWidth = 1024;
    int maxHeight = 1024;
    bool square = false;
    bool stripWhitespaceX = false;
    bool stripWhitespaceY = false;
    int alphaThreshold = 0;
    gdx::Texture::TextureFilter filterMin = gdx::Texture::TextureFilter::Nearest;
    gdx::Texture::TextureFilter filterMag = gdx::Texture::TextureFilter::Nearest;
    std::string filterMinName = "Nearest";
    std::string filterMagName = "Nearest";
    std::string wrapX = "ClampToEdge";
    std::string wrapY = "ClampToEdge";
    std::string format = "RGBA8888";
    bool alias = true;
    std::string outputFormat = "png";
    float jpegQuality = 0.9f;
    bool ignoreBlankImages = true;
    bool fast = false;
    bool debug = false;
    bool combineSubdirectories = false;
    bool flattenPaths = false;
    bool premultiplyAlpha = false;
    bool useIndexes = true;
    bool bleed = true;
    int bleedIterations = 2;
    bool limitMemory = true;
    bool grid = false;
    float scale = 1.0f;
    std::string atlasExtension = ".atlas";
    bool prettyPrint = true;
    bool legacyOutput = true;

    nlohmann::json toJson() const;
    static TexturePackerSettings fromJson(const nlohmann::json& j);
    static gdx::Texture::TextureFilter parseTextureFilter(std::string_view name,
                                                          gdx::Texture::TextureFilter fallback);
    static std::string textureFilterName(gdx::Texture::TextureFilter filter);
};

/**
 * Native C++20 texture atlas packer mirroring `com.badlogic.gdx.tools.texturepacker.TexturePacker`.
 *
 * Scans source image folders, validates image headers, packs regions into power-of-two pages
 * according to [TexturePackerSettings], and writes LibGDX `.atlas` metadata plus `.png` pages.
 */
class TexturePacker {
public:
    using Settings = TexturePackerSettings;
    using ProcessFunction = std::function<void(const TexturePackerSettings& settings,
                                               const std::string& input,
                                               const std::string& output,
                                               const std::string& packFileName)>;

    /** Packs all images in [input] into `<output>/<packFileName>.atlas` and PNG page files. */
    static void process(const TexturePackerSettings& settings,
                        const std::string& input,
                        const std::string& output,
                        const std::string& packFileName);

    /** Optional hook allowing callers or tests to override `TexturePacker::process`. */
    static void setProcessFunction(ProcessFunction fn);
    static void resetProcessFunction();
};

/**
 * Entry point: `ImagePacker::packImages(...)`
 *
 * Re-packs texture assets into `.atlas` + `.png` file pairs loaded by the game.
 * With the exception of the ExtraImages folder and the Font system these are the only graphics used
 * (the source Image folders are unused at run time except here, and in RulesetValidator when it detects
 * this failed).
 *
 * RulesetValidator relies on packer failures to remove the atlas files, while writing the atlas name
 * into Atlases.json nevertheless: it detects that case and only then does a scan for corrupt images.
 *
 * Mirrors `com.unciv.app.desktop.ImagePacker` 1:1.
 */
class ImagePacker {
public:
    using Settings = TexturePackerSettings;

    struct ImageFolderResult {
        std::string folder;
        std::string atlasName;
    };

    static TexturePackerSettings getDefaultSettings();

    static void packImages(bool isRunFromJAR, const std::string& dataDirectory);

    // Scan multiple image folders and generate an atlas for each - if outdated.
    static void packImagesPerMod(const std::string& input, const std::string& output);
    static void packImagesPerMod(const std::string& input,
                                 const std::string& output,
                                 TexturePackerSettings defaultSettings);

    /** Registers `ImagePacker` callbacks into `DesktopLauncher::RuntimeHooks`. */
    static void registerDesktopLauncherHooks();

private:
    static constexpr const char* builtinImageSourcePath = "..";
    static constexpr const char* builtinAtlasDestinationPath = ".";
    static constexpr const char* modsBasePath = "mods";
    static constexpr const char* imagesPathBase = "Images";
    static constexpr const char* existCheck2 = "Images.Icons";
    static constexpr const char* settingsFileName = "TexturePacker.settings";
    static constexpr const char* suffixUsingLinear = "Icons";
    static constexpr const char* atlasListFileName = "Atlases.json";

    static const std::vector<std::string>& imageExtensions();

    // Process one Image folder, checking for atlas older than contained images first.
    static void packImagesIfOutdated(const TexturePackerSettings& defaultSettings,
                                     const std::string& input,
                                     const std::string& output,
                                     const std::string& packFileName);

    // Collects all Image folders under [parent] along with their destination atlas names.
    static std::vector<ImageFolderResult> imageFolders(const std::string& parentPath);
};

} // namespace unciv::app::desktop
