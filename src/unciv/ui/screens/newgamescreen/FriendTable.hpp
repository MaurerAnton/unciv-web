#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/logic/multiplayer/FriendList.hpp"

#include <memory>

namespace unciv::ui::screens::newgamescreen {

/**
 * Selectable table entry displaying a multiplayer friend's name.
 *
 * Mirrors `com.unciv.ui.screens.newgamescreen.FriendTable` 1:1.
 */
class FriendTable : public gdx::Table {
public:
    logic::multiplayer::FriendList::Friend friendEntry;
    std::shared_ptr<gdx::Table> innerTable;

    FriendTable(logic::multiplayer::FriendList::Friend friendValue,
                float width,
                float minHeight);
    ~FriendTable() override = default;

    const logic::multiplayer::FriendList::Friend& getFriend() const noexcept {
        return friendEntry;
    }
};

} // namespace unciv::ui::screens::newgamescreen
