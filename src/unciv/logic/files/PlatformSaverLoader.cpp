#include "unciv/logic/files/PlatformSaverLoader.hpp"

#include <sstream>
#include <stdexcept>
#include <utility>

namespace unciv::logic::files {

void PlatformSaverLoader::saveGame(const std::string& data,
                                   bool isZipped,
                                   const std::string& suggestedLocation,
                                   SavedCallback onSaved,
                                   ErrorCallback onError) {
    requestSaveLocation(
        suggestedLocation,
        isZipped ? ZIP_SAVE_MIME_TYPE : PLAIN_SAVE_MIME_TYPE,
        [data, onSaved = std::move(onSaved), onError](std::ostream& stream,
                                                      const std::string& location) {
            try {
                stream.write(data.data(), static_cast<std::streamsize>(data.size()));
                stream.flush();
                if (!stream) {
                    throw std::runtime_error("Failed to write save data to stream: " + location);
                }
                if (onSaved) {
                    onSaved(location);
                }
            } catch (...) {
                if (onError) {
                    onError(std::current_exception());
                }
            }
        },
        onError);
}

void PlatformSaverLoader::loadGame(LoadedCallback onLoaded, ErrorCallback onError) {
    requestLoadLocation(
        [onLoaded = std::move(onLoaded), onError](std::istream& stream,
                                                  const std::string& location) {
            try {
                std::ostringstream oss;
                oss << stream.rdbuf();
                if (stream.bad()) {
                    throw std::runtime_error("Failed to read save data from stream: " + location);
                }
                if (onLoaded) {
                    onLoaded(oss.str(), location);
                }
            } catch (...) {
                if (onError) {
                    onError(std::current_exception());
                }
            }
        },
        onError);
}

std::shared_ptr<PlatformSaverLoader> PlatformSaverLoader::None() {
    static const std::shared_ptr<PlatformSaverLoader> kNone =
        std::make_shared<PlatformSaverLoader::NoneImpl>();
    return kNone;
}

} // namespace unciv::logic::files
