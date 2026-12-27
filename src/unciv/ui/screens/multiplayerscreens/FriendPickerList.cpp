#include "unciv/ui/screens/multiplayerscreens/FriendPickerList.hpp"

#include "unciv/UncivGame.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"

#include <algorithm>
#include <mutex>
#include <utility>

namespace unciv::ui::screens::multiplayerscreens {

namespace {

std::mutex& friendPickerHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

FriendPickerList::RuntimeHooks& friendPickerHooksSlot() {
    static FriendPickerList::RuntimeHooks hooks;
    return hooks;
}

std::vector<logic::multiplayer::FriendList::Friend> resolveAvailableFriends(
    const newgamescreen::PlayerPickerTable* playerPicker) {
    const FriendPickerList::RuntimeHooks hooks = FriendPickerList::getRuntimeHooks();
    if (playerPicker != nullptr && hooks.getAvailableFriends) {
        return hooks.getAvailableFriends(*playerPicker);
    }
    if (UncivGame::isCurrentInitialized()) {
        logic::multiplayer::FriendList friendList;
        return friendList.getFriendsList();
    }
    return {};
}

std::shared_ptr<gdx::TextButton> createFriendButton(const std::string& friendName) {
    gdx::TextButton::TextButtonStyle style;
    const auto extHooks = components::extensions::getScene2dExtensionsHooks();
    if (extHooks.getDefaultTextButtonStyle) {
        style = extHooks.getDefaultTextButtonStyle();
    } else {
        const FriendPickerList::RuntimeHooks hooks = FriendPickerList::getRuntimeHooks();
        if (hooks.getSkin) {
            if (const gdx::Skin* skin = hooks.getSkin()) {
                if (skin->defaultFont) {
                    style.font = skin->defaultFont;
                }
            }
        }
    }
    return std::make_shared<gdx::TextButton>(friendName, std::move(style));
}

} // namespace

// ============================================================================
// FriendPickerList::FriendDisplay
// ============================================================================

FriendPickerList::FriendDisplay::FriendDisplay(
    const logic::multiplayer::FriendList::Friend& friendEntry,
    std::function<void(const std::string&)> onSelected)
    : friendName_(friendEntry.name),
      friendButton_(createFriendButton(friendName_)),
      onSelected_(std::move(onSelected)) {
    pad(0.0f, 0.0f, 5.0f, 0.0f);
    add(friendButton_);
    components::input::onClick(*this, [this]() {
        if (onSelected_) {
            onSelected_(friendName_);
        }
    });
    components::input::onClick(*friendButton_, [this]() {
        if (onSelected_) {
            onSelected_(friendName_);
        }
    });
}

// ============================================================================
// FriendPickerList
// ============================================================================

FriendPickerList::FriendPickerList(const newgamescreen::PlayerPickerTable& playerPicker,
                                   std::function<void(const std::string&)> onSelected) {
    initialize(resolveAvailableFriends(&playerPicker), onSelected);
}

FriendPickerList::FriendPickerList(const newgamescreen::PlayerPickerTable* playerPicker,
                                   std::function<void(const std::string&)> onSelected) {
    initialize(resolveAvailableFriends(playerPicker), onSelected);
}

FriendPickerList::FriendPickerList(
    std::vector<logic::multiplayer::FriendList::Friend> availableFriends,
    std::function<void(const std::string&)> onSelected) {
    initialize(std::move(availableFriends), onSelected);
}

void FriendPickerList::initialize(
    std::vector<logic::multiplayer::FriendList::Friend> availableFriends,
    const std::function<void(const std::string&)>& onSelected) {
    padTop(10.0f);
    padBottom(10.0f);

    friendList_ = std::move(availableFriends);
    for (const auto& friendEntry : friendList_) {
        addFriend(friendEntry, onSelected);
    }
}

void FriendPickerList::addFriend(const logic::multiplayer::FriendList::Friend& friendEntry,
                                 const std::function<void(const std::string&)>& onSelected) {
    auto friendDisplay = std::make_shared<FriendDisplay>(friendEntry, onSelected);
    friendDisplays_.insertOrAssign(friendEntry.name, friendDisplay);
    addActor(std::move(friendDisplay));
}

float FriendPickerList::getPrefWidth() const {
    float maxWidth = 0.0f;
    for (const auto& child : children_) {
        if (!child) continue;
        maxWidth = std::max(maxWidth, child->getPrefWidth());
    }
    return maxWidth;
}

float FriendPickerList::getPrefHeight() const {
    float totalHeight = padTop_ + padBottom_;
    for (const auto& child : children_) {
        if (!child) continue;
        totalHeight += child->getPrefHeight();
    }
    return totalHeight;
}

void FriendPickerList::layout() {
    const float prefW = std::max(getWidth(), getPrefWidth());
    float currentY = std::max(getHeight(), getPrefHeight()) - padTop_;
    for (const auto& child : children_) {
        if (!child) continue;
        const float cw = child->getPrefWidth();
        const float ch = child->getPrefHeight();
        currentY -= ch;
        const float cx = (prefW - cw) * 0.5f;
        child->setBounds(cx, currentY, cw, ch);
        child->validate();
    }
}

void FriendPickerList::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(friendPickerHooksMutex());
    friendPickerHooksSlot() = std::move(hooks);
}

FriendPickerList::RuntimeHooks FriendPickerList::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(friendPickerHooksMutex());
    return friendPickerHooksSlot();
}

void FriendPickerList::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(friendPickerHooksMutex());
    friendPickerHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::screens::multiplayerscreens
