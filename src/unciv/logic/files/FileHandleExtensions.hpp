#pragma once

#include "gdx/FilesAndNet.hpp"

namespace unciv::logic::files {

/**
 * Renames or moves [src] to [dest], using native filesystem rename for Local handles
 * when direct filesystem access is available before falling back to move/copy-delete.
 *
 * Mirrors `com.unciv.logic.files.FileHandleExtensions.kt` (`FileHandle.renameOrMove`).
 */
void renameOrMove(const gdx::FileHandle& src, const gdx::FileHandle& dest);

} // namespace unciv::logic::files
