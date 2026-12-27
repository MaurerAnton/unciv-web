#include "unciv/ui/audio/MusicMood.hpp"

namespace unciv::ui::audio {

const std::vector<std::string> MusicMood::themeOrPeace = {
    MusicMood::Theme,
    MusicMood::Peace
};

const std::vector<std::string>& MusicMood::themeOrPeaceList() {
    static const std::vector<std::string> kThemeOrPeace = {
        MusicMood::Theme,
        MusicMood::Peace
    };
    return kThemeOrPeace;
}

std::string MusicMood::peaceOrWar(bool isAtWar) {
    return isAtWar ? std::string(War) : std::string(Peace);
}

} // namespace unciv::ui::audio
