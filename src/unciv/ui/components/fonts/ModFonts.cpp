#include "unciv/ui/components/fonts/ModFonts.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/utils/PlatformSpecific.hpp"

#include <system_error>

namespace unciv::ui::components::fonts {

bool ModFonts::isSupportedExtension(const std::string& ext) {
    // What both java.awt.Font.createFont and android.graphics.Typeface.createFromFile support:
    const std::string lower = gdx::str::toLower(ext);
    return lower == "ttf" || lower == "otf";
}

bool ModFonts::isFileSystemType(gdx::FileType type) noexcept {
    // Internal and Classpath handles may live inside a jar or apk and cannot be listed via filesystem IO.
    return type == gdx::FileType::Local ||
           type == gdx::FileType::Absolute ||
           type == gdx::FileType::External;
}

void ModFonts::scan(const gdx::FileHandle& modsDir, const Emitter& emit) {
    if (!emit) {
        return;
    }
    if (!isFileSystemType(modsDir.type())) {
        return;
    }
    if (!utils::PlatformSpecific::current().hasJavaFileAccess()) {
        return; // Web platforms cannot enumerate native filesystem directories directly.
    }

    const std::filesystem::path modsPath = modsDir.resolvedPath();
    std::error_code ec;
    if (!std::filesystem::is_directory(modsPath, ec) || ec) {
        return;
    }

    const std::string modsDirName = modsDir.name();
    std::filesystem::directory_iterator it(modsPath, ec);
    if (ec) {
        return;
    }

    for (const std::filesystem::directory_entry& entry : it) {
        scanMod(modsDirName, entry.path(), emit);
    }
}

std::vector<FontFamilyData> ModFonts::scan(const gdx::FileHandle& modsDir) {
    std::vector<FontFamilyData> result;
    scan(modsDir, [&result](const FontFamilyData& font) {
        result.push_back(font);
    });
    return result;
}

void ModFonts::scanMod(const std::string& modsDirName,
                       const std::filesystem::path& modPath,
                       const Emitter& emit) {
    std::error_code ec;
    if (!std::filesystem::is_directory(modPath, ec) || ec) {
        return;
    }

    const std::filesystem::path fontsPath = modPath / "fonts";
    if (!std::filesystem::exists(fontsPath, ec) || ec ||
        !std::filesystem::is_directory(fontsPath, ec) || ec) {
        return;
    }

    const std::string modName = modPath.filename().string();
    std::filesystem::directory_iterator it(fontsPath, ec);
    if (ec) {
        return;
    }

    for (const std::filesystem::directory_entry& entry : it) {
        const std::filesystem::path filePath = entry.path();
        std::string ext = filePath.extension().string();
        if (!ext.empty() && ext[0] == '.') {
            ext.erase(0, 1);
        }
        if (!isSupportedExtension(ext)) {
            continue;
        }

        const std::string stem = filePath.stem().string();
        const std::string fileName = filePath.filename().string();

        // Relative to the data folder, as the font loaders resolve it with UncivFiles::getLocalFile.
        const std::string relativePath = modsDirName + "/" + modName + "/fonts/" + fileName;
        emit(FontFamilyData(
            stem + " (" + modName + ")",
            stem,
            relativePath
        ));
    }
}

} // namespace unciv::ui::components::fonts
