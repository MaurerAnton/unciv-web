#include "unciv/ui/screens/worldscreen/chat/ChatButton.hpp"

#include "gdx/Graphics.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/multiplayer/Multiplayer.hpp"
#include "unciv/logic/multiplayer/chat/ChatWebSocket.hpp"
#include "unciv/ui/components/SmallButtonStyle.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/screens/worldscreen/chat/ChatPopup.hpp"
#include "unciv/utils/Randomness.hpp"
#include "unciv/utils/StringExtensions.hpp"

#include <algorithm>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace unciv::ui::screens::worldscreen::chat {

namespace {

std::mutex& chatButtonHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

ChatButton::RuntimeHooks& chatButtonHooksSlot() {
    static ChatButton::RuntimeHooks hooks;
    return hooks;
}

const components::SmallButtonStyle& smallButtonStyle() {
    static const components::SmallButtonStyle style;
    return style;
}

std::shared_ptr<gdx::TextButton> createBadgeButton() {
    auto button = components::extensions::toTextButton(
        "", static_cast<gdx::TextButton::TextButtonStyle>(smallButtonStyle()));
    components::extensions::disable(*button);
    if (auto lbl = button->getLabel()) {
        lbl->setColor(gdx::Color::WHITE);
        lbl->setAlignment(gdx::Align::center);
        lbl->setFontScale(0.2f);
    }
    return button;
}

} // namespace

void ChatButton::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(chatButtonHooksMutex());
    chatButtonHooksSlot() = std::move(hooks);
}

ChatButton::RuntimeHooks ChatButton::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(chatButtonHooksMutex());
    return chatButtonHooksSlot();
}

void ChatButton::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(chatButtonHooksMutex());
    chatButtonHooksSlot() = RuntimeHooks{};
}

std::shared_ptr<logic::GameInfo> ChatButton::resolveGameInfo(const WorldScreen& worldScreenRef) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getWorldScreenGameInfo) {
        if (auto info = hooks.getWorldScreenGameInfo(worldScreenRef)) {
            return info;
        }
    }
    const auto popupHooks = ChatPopup::getRuntimeHooks();
    if (popupHooks.getWorldScreenGameInfo) {
        if (auto info = popupHooks.getWorldScreenGameInfo(worldScreenRef)) {
            return info;
        }
    }
    const auto gameHooks = UncivGame::getRuntimeHooks();
    if (gameHooks.getWorldScreenGameInfo) {
        if (auto info = gameHooks.getWorldScreenGameInfo(worldScreenRef)) {
            return info;
        }
    }
    return UncivGame::getGameInfoOrNull();
}

std::shared_ptr<logic::multiplayer::chat::Chat> ChatButton::resolveChat(
    const WorldScreen& worldScreenRef) {
    if (const auto gameInfo = resolveGameInfo(worldScreenRef)) {
        if (const auto uuid = utils::toUUIDOrNull(gameInfo->gameId)) {
            return logic::multiplayer::chat::ChatStore::getChatPtrByGameId(*uuid);
        }
        return logic::multiplayer::chat::ChatStore::getChatPtrByGameId(
            utils::UUID::fromString(gameInfo->gameId));
    }
    return logic::multiplayer::chat::ChatStore::getChatPtrByGameId(utils::UUID::randomUUID());
}

ChatButton::ChatButton(WorldScreen& worldScreenRef)
    : images::IconTextButton("Chat", images::ImageGetter::getImage("OtherIcons/Chat"), 23),
      worldScreen(worldScreenRef),
      aliveFlag_(std::make_shared<bool>(true)),
      chat_(resolveChat(worldScreenRef)),
      badge_(createBadgeButton()),
      flash_(
          "ChatButton color flash",
          [this, alive = aliveFlag_]() {
              if (!alive || !*alive) {
                  return;
              }
              if (icon) {
                  icon->setColor(fontColor);
              }
              if (label) {
                  label->setColor(fontColor);
              }
          },
          [this, alive = aliveFlag_]() {
              if (!alive || !*alive) {
                  return;
              }
              if (icon) {
                  icon->setColor(gdx::Color::ORANGE);
              }
              if (label) {
                  label->setColor(gdx::Color::ORANGE);
              }
          }) {
    setWidth(95.0f);
    if (iconCell != nullptr) {
        iconCell->pad(3.0f).center();
    }
    addActor(badge_);
    updateBadge();

    components::input::onClick(*this, [this]() {
        if (chat_) {
            chat_->unreadCount = 0;
        }
        logic::multiplayer::chat::ChatStore::setHasGlobalMessage(false);
        updateBadge();

        if (chat_) {
            auto popup = ChatPopup::create(*chat_, worldScreen);
            popup->open();
        }
    });

    refreshVisibility();
}

ChatButton::~ChatButton() {
    if (aliveFlag_) {
        *aliveFlag_ = false;
    }
}

void ChatButton::updateBadge() {
    badge_->setHeight(getHeight() / 3.0f);
    badge_->setPosition(
        getWidth() - badge_->getWidth() / 1.5f,
        getHeight() - badge_->getHeight() / 1.5f);

    const int unreadCount = chat_ ? chat_->unreadCount : 0;
    const bool hasGlobal = logic::multiplayer::chat::ChatStore::hasGlobalMessage();
    const bool badgeVisible = unreadCount > 0 || hasGlobal;
    badge_->setVisible(badgeVisible);

    if (badgeVisible) {
        std::string text = std::to_string(unreadCount);
        if (hasGlobal) {
            text += '+';
        }
        badge_->setText(text);
    } else {
        flash_.stop();
    }
}

void ChatButton::triggerChatIndication() {
    updateBadge();
    flash_.start();
}

void ChatButton::refreshVisibility() {
    const auto gameInfo = resolveGameInfo(worldScreen);
    const bool supportsOnline =
        UncivGame::isCurrentInitialized() &&
        UncivGame::current().supportsOnlineMultiplayer();
    const bool isOnlineGame =
        gameInfo != nullptr && gameInfo->gameParameters.isOnlineMultiplayer;
    const bool serverSupportsChat =
        UncivGame::isCurrentInitialized() &&
        UncivGame::current().onlineMultiplayer != nullptr &&
        UncivGame::current().onlineMultiplayer->multiplayerServer.getFeatureSet().chatVersion > 0;

    if (supportsOnline && isOnlineGame && serverSupportsChat) {
        logic::multiplayer::chat::ChatWebSocket::requestMessageSend(
            logic::multiplayer::chat::Message::Join(std::vector<std::string>{gameInfo->gameId}));
        updatePosition();
        updateBadge();
        setVisible(true);
    } else {
        logic::multiplayer::chat::ChatWebSocket::stop();
        setVisible(false);
    }
}

void ChatButton::updatePosition() {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getTechPolicyAndDiplomacy) {
        if (const gdx::Actor* buttons = hooks.getTechPolicyAndDiplomacy(worldScreen)) {
            setPosition(
                std::max(buttons->getX(), 1.0f),
                buttons->getY() - getHeight() - 1.0f);
        }
    }
}

} // namespace unciv::ui::screens::worldscreen::chat
