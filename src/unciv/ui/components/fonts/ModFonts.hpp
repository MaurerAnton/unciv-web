#pragma once

#include "gdx/FilesAndNet.hpp"
#include "unciv/ui/components/fonts/FontFamilyData.hpp"

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace unciv::ui::components::fonts {

/**
 * Finds font files shipped by mods, in `<mod>/fonts/`.
 *
 * Mirrors com.unciv.ui.components.fonts.ModFonts 1:1.
 */
class ModFonts {
public:
    using Emitter = std::function<void(const FontFamilyData&)>;

    /**
     * Lists the fonts of all mods in modsDir (expected to be UncivFiles::getModsFolder()).
     * Performs blocking filesystem enumeration, emitting each discovered FontFamilyData
     * to the provided collector callback.
     */
    static void scan(const gdx::FileHandle& modsDir, const Emitter& emit);

    /**
     * Convenience overload collecting all discovered mod fonts into a vector.
     */
    static std::vector<FontFamilyData> scan(const gdx::FileHandle& modsDir);

private:
    static bool isSupportedExtension(const std::string& ext);
    static bool isFileSystemType(gdx::FileType type) noexcept;
    static void scanMod(const std::string& modsDirName,
                        const std::filesystem::path& modPath,
                        const Emitter& emit);
};

} // namespace unciv::ui::components::fonts
