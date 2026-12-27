#include "unciv/ui/screens/newgamescreen/FriendTable.hpp"

#include "gdx/Graphics.hpp"
#include "unciv/Constants.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/widgets/WrappableLabel.hpp"

#include <utility>

namespace unciv::ui::screens::newgamescreen {

FriendTable::FriendTable(logic::multiplayer::FriendList::Friend friendValue,
                         float width,
                         float minHeight)
    : gdx::Table(),
      friendEntry(std::move(friendValue)),
      innerTable(std::make_shared<gdx::Table>()) {
    const gdx::Color innerColor = gdx::Color::WHITE; // because 0xFFFFFFFF doesn't work for some reason
    constexpr float totalPadding = 30.0f;
    const float internalWidth = width - totalPadding;

    auto titleTable = std::make_shared<gdx::Table>();

    const std::string& titleText = friendEntry.name;
    const float friendDisplayNameMaxWidth = internalWidth - 70.0f; // for the friend indicator with padding
    auto friendDisplayLabel = std::make_shared<components::widgets::WrappableLabel>(
        titleText, friendDisplayNameMaxWidth, innerColor, Constants::headingFontSize);
    if (friendDisplayLabel->getPrefWidth() > friendDisplayNameMaxWidth - 2.0f) {
        friendDisplayLabel->setWrap(true);
        titleTable->add(friendDisplayLabel).width(friendDisplayNameMaxWidth);
    } else {
        components::extensions::pad(
            titleTable->add(friendDisplayLabel).align(gdx::Align::center), 10.0f, 0.0f);
    }

    innerTable->add(titleTable).growX().fillY().row();

    add(innerTable).width(width).minHeight(minHeight - totalPadding);

    setTouchable(gdx::Touchable::enabled);
}

} // namespace unciv::ui::screens::newgamescreen
