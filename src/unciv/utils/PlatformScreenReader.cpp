#include "unciv/utils/PlatformScreenReader.hpp"

namespace unciv::utils {

PlatformScreenReader& PlatformScreenReader::none() {
    return *noneShared();
}

std::shared_ptr<PlatformScreenReader> PlatformScreenReader::noneShared() {
    static auto instance = std::make_shared<NoOpScreenReader>();
    return instance;
}

} // namespace unciv::utils
