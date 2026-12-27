#pragma once

#include "gdx/KotlinCompat.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/logic/multiplayer/FriendList.hpp"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace unciv::ui::screens::newgamescreen {
class PlayerPickerTable;
} // namespace unciv::ui::screens::newgamescreen

namespace unciv::ui::screens::multiplayerscreens {

/**
 * Vertical list widget presenting available friends from a [PlayerPickerTable]
 * so the user can pick a friend when configuring a multiplayer game.
 *
 * Mirrors `com.unciv.ui.screens.multiplayerscreens.FriendPickerList : VerticalGroup()` 1:1.
 */
class FriendPickerList : public gdx::WidgetGroup {
public:
    /**
     * Runtime hooks decoupling `FriendPickerList` from not-yet-translated
     * `PlayerPickerTable` and `BaseScreen::skin`.
     */
    struct RuntimeHooks {
        /** Mirrors `playerPicker.getAvailableFriends().toMutableList()`. */
        std::function<std::vector<logic::multiplayer::FriendList::Friend>(
            const newgamescreen::PlayerPickerTable& playerPicker)>
            getAvailableFriends;

        /** Mirrors `BaseScreen.skin`. */
        std::function<const gdx::Skin*()> getSkin;
    };

    /**
     * Private display row widget mirroring `private class FriendDisplay : Table()` in
     * `FriendPickerList.kt`.
     */
    class FriendDisplay : public gdx::Table {
    public:
        FriendDisplay(const logic::multiplayer::FriendList::Friend& friendEntry,
                      std::function<void(const std::string&)> onSelected);
        ~FriendDisplay() override = default;

        const std::string& getFriendName() const noexcept { return friendName_; }
        const std::shared_ptr<gdx::TextButton>& getFriendButton() const noexcept {
            return friendButton_;
        }

    private:
        std::string friendName_;
        std::shared_ptr<gdx::TextButton> friendButton_;
        std::function<void(const std::string&)> onSelected_;
    };

    FriendPickerList(const newgamescreen::PlayerPickerTable& playerPicker,
                     std::function<void(const std::string&)> onSelected);

    FriendPickerList(const newgamescreen::PlayerPickerTable* playerPicker,
                     std::function<void(const std::string&)> onSelected);

    /** Direct overload taking an explicit list of available friends. */
    FriendPickerList(std::vector<logic::multiplayer::FriendList::Friend> availableFriends,
                     std::function<void(const std::string&)> onSelected);

    ~FriendPickerList() override = default;

    void padTop(float pad) noexcept {
        padTop_ = pad;
        invalidateHierarchy();
    }
    void padBottom(float pad) noexcept {
        padBottom_ = pad;
        invalidateHierarchy();
    }
    float getPadTop() const noexcept { return padTop_; }
    float getPadBottom() const noexcept { return padBottom_; }

    float getPrefWidth() const override;
    float getPrefHeight() const override;
    void layout() override;

    const gdx::OrderedMap<std::string, std::shared_ptr<FriendDisplay>>& getFriendDisplays()
        const noexcept {
        return friendDisplays_;
    }

    const std::vector<logic::multiplayer::FriendList::Friend>& getFriendList() const noexcept {
        return friendList_;
    }

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    void initialize(std::vector<logic::multiplayer::FriendList::Friend> availableFriends,
                    const std::function<void(const std::string&)>& onSelected);
    void addFriend(const logic::multiplayer::FriendList::Friend& friendEntry,
                   const std::function<void(const std::string&)>& onSelected);

    gdx::OrderedMap<std::string, std::shared_ptr<FriendDisplay>> friendDisplays_;
    std::vector<logic::multiplayer::FriendList::Friend> friendList_;
    float padTop_ = 0.0f;
    float padBottom_ = 0.0f;
};

} // namespace unciv::ui::screens::multiplayerscreens
