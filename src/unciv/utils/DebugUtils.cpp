#include "unciv/utils/DebugUtils.hpp"

namespace unciv::utils {

bool DebugUtils::VISIBLE_MAP = false;
bool DebugUtils::SHOW_TILE_COORDS = false;
bool DebugUtils::SHOW_TILE_IMAGE_LOCATIONS = false;
bool DebugUtils::SHOW_SETTLER_SCORES = false;
std::unordered_map<HexCoordKey, float> DebugUtils::SETTLER_SCORES{};
bool DebugUtils::SUPERCHARGED = false;
bool DebugUtils::SHOW_FPS = false;
int DebugUtils::SIMULATE_UNTIL_TURN = 0;
std::unordered_set<std::string> DebugUtils::CIV_IDS_IN_EXPERIMENT_GROUP{};

void DebugUtils::reset() {
    VISIBLE_MAP = false;
    SHOW_TILE_COORDS = false;
    SHOW_TILE_IMAGE_LOCATIONS = false;
    SHOW_SETTLER_SCORES = false;
    SETTLER_SCORES.clear();
    SUPERCHARGED = false;
    SHOW_FPS = false;
    SIMULATE_UNTIL_TURN = 0;
    CIV_IDS_IN_EXPERIMENT_GROUP.clear();
}

} // namespace unciv::utils
