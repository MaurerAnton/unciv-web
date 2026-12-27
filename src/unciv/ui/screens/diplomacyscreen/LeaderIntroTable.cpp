#include "unciv/ui/screens/diplomacyscreen/LeaderIntroTable.hpp"

#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/images/Portrait.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"

#include <memory>

namespace unciv::ui::screens::diplomacyscreen {

LeaderIntroTable::LeaderIntroTable(logic::civilization::Civilization& civInfo,
                                   const std::string& hello) {
    defaults().align(gdx::Align::center);
    const auto& nation = civInfo.nation();
    const std::string leaderPortraitFile = "LeaderIcons/" + nation.leaderName;
    auto leaderLabel = components::extensions::toLabel(
        civInfo.getLeaderDisplayName(),
        gdx::Color::WHITE,
        Constants::headingFontSize,
        gdx::Align::left,
        /*hideIcons=*/true);
    auto nationIndicator = images::ImageGetter::getNationPortrait(nation, 24.0f);
    if (!nation.leaderName.empty() && images::ImageGetter::imageExists(leaderPortraitFile)) {
        auto nameTable = std::make_shared<gdx::Table>();
        nameTable->add(leaderLabel);
        nameTable->add(nationIndicator).pad(0.0f, 10.0f, 5.0f, 0.0f).row();
        if (!hello.empty()) {
            nameTable->add(components::extensions::toLabel(hello)).colspan(2);
        }
        add(images::ImageGetter::getImage(leaderPortraitFile)).size(100.0f).padRight(10.0f);
        add(nameTable);
    } else {
        add(nationIndicator).pad(0.0f, 0.0f, 5.0f, 10.0f);
        add(leaderLabel).row();
        if (!hello.empty()) {
            add(components::extensions::toLabel(hello)).colspan(2);
        }
    }

    logic::civilization::Civilization* civPtr = &civInfo;
    components::input::onClick(*this, [civPtr]() {
        if (auto* game = UncivGame::currentOrNull(); game != nullptr) {
            auto screen = game->getScreen();
            if (screen != nullptr) {
                screen->openCivilopedia(civPtr->nation().makeLink());
            }
        }
    });
}

} // namespace unciv::ui::screens::diplomacyscreen
