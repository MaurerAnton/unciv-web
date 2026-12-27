#include "unciv/logic/files/FileHandleExtensions.hpp"

#include "unciv/utils/PlatformSpecific.hpp"

#include <filesystem>
#include <system_error>

namespace unciv::logic::files {

namespace {

void moveWithFallback(const gdx::FileHandle& src, const gdx::FileHandle& dest) {
    namespace fs = std::filesystem;

    gdx::FileHandle target = dest;
    if (dest.exists() && dest.isDirectory()) {
        target = dest.child(src.name());
    }

    std::error_code ec;
    const fs::path srcPath = src.resolvedPath();
    const fs::path targetPath = target.resolvedPath();
    if (targetPath.has_parent_path()) {
        fs::create_directories(targetPath.parent_path(), ec);
        ec.clear();
    }

    fs::rename(srcPath, targetPath, ec);
    if (!ec) {
        return;
    }

    // Cross-device or platform-specific rename fallback: copy then delete source.
    src.copyTo(target);
    if (src.isDirectory()) {
        src.deleteDirectory();
    } else {
        src.deleteFile();
    }
}

} // namespace

void renameOrMove(const gdx::FileHandle& src, const gdx::FileHandle& dest) {
    namespace fs = std::filesystem;

    // Gdx tries a native rename for Absolute and External, but not for Local - rectify that.
    if (src.type() != gdx::FileType::Local ||
        !utils::PlatformSpecific::current().hasJavaFileAccess()) {
        moveWithFallback(src, dest);
        return;
    }

    std::error_code ec;
    // Mirror #5346 guard: renaming a source folder directly onto an existing empty destination
    // folder can unpack it and lose the source directory name; target dest.child(name) instead.
    if (src.isDirectory()) {
        if (dest.exists() && dest.isDirectory()) {
            const fs::path childTarget = dest.child(src.name()).resolvedPath();
            fs::rename(src.resolvedPath(), childTarget, ec);
            if (!ec) {
                return;
            }
        }
    } else if (!dest.isDirectory()) {
        const fs::path targetPath = dest.resolvedPath();
        if (targetPath.has_parent_path()) {
            fs::create_directories(targetPath.parent_path(), ec);
            ec.clear();
        }
        fs::rename(src.resolvedPath(), targetPath, ec);
        if (!ec) {
            return;
        }
    }

    moveWithFallback(src, dest);
}

} // namespace unciv::logic::files
