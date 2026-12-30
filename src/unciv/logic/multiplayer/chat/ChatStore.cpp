#include "unciv/logic/multiplayer/chat/ChatStore.hpp"

#include "gdx/Gdx.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/utils/StringExtensions.hpp"

#include <atomic>
#include <deque>
#include <mutex>
#include <unordered_map>
#include <utility>

namespace unciv::logic::multiplayer::chat {

namespace {

struct ChatStoreState {
    std::mutex mutex;
    std::mutex hooksMutex;

    ChatStore::RuntimeHooks hooks;
    std::shared_ptr<ChatPopupBridge> chatPopup;
    std::atomic<bool> hasGlobalMessage{false};
    std::unordered_map<utils::UUID, std::shared_ptr<Chat>> gameIdToChat;
    std::deque<std::pair<std::string, std::string>> globalMessages;
};

ChatStoreState& storeState() {
    static auto* state = new ChatStoreState();
    return *state;
}

std::optional<std::string> resolveWorldScreenGameId() {
    const ChatStore::RuntimeHooks hooks = ChatStore::getRuntimeHooks();
    if (hooks.getWorldScreenGameId) {
        return hooks.getWorldScreenGameId();
    }
    if (UncivGame::isCurrentInitialized()) {
        auto worldScreen = UncivGame::current().worldScreen();
        if (worldScreen) {
            const auto gameHooks = UncivGame::getRuntimeHooks();
            if (gameHooks.getWorldScreenGameInfo) {
                auto gameInfo = gameHooks.getWorldScreenGameInfo(*worldScreen);
                if (gameInfo) {
                    return gameInfo->gameId;
                }
            }
        }
    }
    return std::nullopt;
}

std::optional<std::string> resolveWorldScreenCurrentPlayer() {
    const ChatStore::RuntimeHooks hooks = ChatStore::getRuntimeHooks();
    if (hooks.getWorldScreenCurrentPlayer) {
        return hooks.getWorldScreenCurrentPlayer();
    }
    if (UncivGame::isCurrentInitialized()) {
        auto worldScreen = UncivGame::current().worldScreen();
        if (worldScreen) {
            const auto gameHooks = UncivGame::getRuntimeHooks();
            if (gameHooks.getWorldScreenGameInfo) {
                auto gameInfo = gameHooks.getWorldScreenGameInfo(*worldScreen);
                if (gameInfo) {
                    return gameInfo->currentPlayer;
                }
            }
        }
    }
    return std::nullopt;
}

void triggerWorldScreenChatIndication() {
    const ChatStore::RuntimeHooks hooks = ChatStore::getRuntimeHooks();
    if (hooks.triggerWorldScreenChatIndication) {
        hooks.triggerWorldScreenChatIndication();
    }
}

} // namespace

// ============================================================================
// Chat
// ============================================================================

const std::pair<std::string, std::string> Chat::INITIAL_MESSAGE{"System", "Welcome to Chat!"};

Chat::Chat(utils::UUID gameIdValue)
    : gameId(gameIdValue), messages_{{"System", "Welcome to Chat!"}} {}

Chat::Chat(const Chat& other) : gameId(other.gameId), unreadCount(other.unreadCount) {
    std::lock_guard<std::mutex> lock(other.messagesMutex_);
    messages_ = other.messages_;
}

Chat& Chat::operator=(const Chat& other) {
    if (this == &other) return *this;
    std::scoped_lock lock(messagesMutex_, other.messagesMutex_);
    gameId = other.gameId;
    unreadCount = other.unreadCount;
    messages_ = other.messages_;
    return *this;
}

Chat::Chat(Chat&& other) noexcept : gameId(other.gameId), unreadCount(other.unreadCount) {
    std::lock_guard<std::mutex> lock(other.messagesMutex_);
    messages_ = std::move(other.messages_);
}

Chat& Chat::operator=(Chat&& other) noexcept {
    if (this == &other) return *this;
    std::scoped_lock lock(messagesMutex_, other.messagesMutex_);
    gameId = other.gameId;
    unreadCount = other.unreadCount;
    messages_ = std::move(other.messages_);
    return *this;
}

int Chat::length() const {
    std::lock_guard<std::mutex> lock(messagesMutex_);
    return static_cast<int>(messages_.size());
}

void Chat::requestMessageSend(const std::string& civName, const std::string& message) const {
    const std::string idStr = gameId.toString();
    gdx::Gdx::app().postRunnable([civName, message, idStr]() {
        ChatWebSocket::requestMessageSend(Message::Chat(civName, message, idStr));
    });
}

void Chat::addMessage(const std::string& civName, const std::string& message) {
    std::lock_guard<std::mutex> lock(messagesMutex_);
    messages_.emplace_back(civName, message);
}

void Chat::forEachMessage(
    const std::function<void(const std::string&, const std::string&)>& action) const {
    if (!action) return;
    std::vector<std::pair<std::string, std::string>> snapshot;
    {
        std::lock_guard<std::mutex> lock(messagesMutex_);
        snapshot = messages_;
    }
    for (const auto& [civName, message] : snapshot) {
        action(civName, message);
    }
}

// ============================================================================
// ChatStore
// ============================================================================

void ChatStore::setRuntimeHooks(RuntimeHooks hooks) {
    auto& state = storeState();
    std::lock_guard<std::mutex> lock(state.hooksMutex);
    state.hooks = std::move(hooks);
}

ChatStore::RuntimeHooks ChatStore::getRuntimeHooks() {
    auto& state = storeState();
    std::lock_guard<std::mutex> lock(state.hooksMutex);
    return state.hooks;
}

void ChatStore::resetRuntimeHooks() {
    auto& state = storeState();
    std::lock_guard<std::mutex> lock(state.hooksMutex);
    state.hooks = RuntimeHooks{};
}

std::shared_ptr<ChatPopupBridge> ChatStore::chatPopup() {
    auto& state = storeState();
    std::lock_guard<std::mutex> lock(state.mutex);
    return state.chatPopup;
}

void ChatStore::setChatPopup(std::shared_ptr<ChatPopupBridge> popup) {
    auto& state = storeState();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.chatPopup = std::move(popup);
}

bool ChatStore::hasGlobalMessage() {
    return storeState().hasGlobalMessage.load();
}

void ChatStore::setHasGlobalMessage(bool value) {
    storeState().hasGlobalMessage.store(value);
}

std::shared_ptr<Chat> ChatStore::getChatPtrByGameId(const utils::UUID& gameId) {
    auto& state = storeState();
    std::lock_guard<std::mutex> lock(state.mutex);
    auto it = state.gameIdToChat.find(gameId);
    if (it == state.gameIdToChat.end()) {
        auto chatPtr = std::make_shared<Chat>(gameId);
        it = state.gameIdToChat.emplace(gameId, std::move(chatPtr)).first;
    }
    return it->second;
}

Chat& ChatStore::getChatByGameId(const utils::UUID& gameId) {
    return *getChatPtrByGameId(gameId);
}

Chat& ChatStore::getChatByGameId(const std::string& gameId) {
    return getChatByGameId(utils::UUID::fromString(gameId));
}

std::vector<std::string> ChatStore::getGameIds() {
    auto& state = storeState();
    std::lock_guard<std::mutex> lock(state.mutex);
    std::vector<std::string> ids;
    ids.reserve(state.gameIdToChat.size());
    for (const auto& [uuid, _] : state.gameIdToChat) {
        ids.push_back(uuid.toString());
    }
    return ids;
}

void ChatStore::clear() {
    auto& state = storeState();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.gameIdToChat.clear();
    state.globalMessages.clear();
}

void ChatStore::relayChatMessage(const Response::Chat& incomingChatMsg) {
    gdx::Gdx::app().postRunnable([incomingChatMsg]() {
        if (!incomingChatMsg.gameId.has_value() || gdx::str::isBlank(*incomingChatMsg.gameId)) {
            relayGlobalMessage(incomingChatMsg.message, incomingChatMsg.civName);
            return;
        }

        const std::optional<utils::UUID> parsedGameId =
            utils::UUID::tryFromString(*incomingChatMsg.gameId);
        if (!parsedGameId.has_value()) {
            // Discard messages with invalid UUID.
            return;
        }
        const utils::UUID gameId = *parsedGameId;

        // The open popup may show the chat of a different game than the one this message is for.
        const std::shared_ptr<ChatPopupBridge> currentPopup = chatPopup();
        const std::shared_ptr<ChatPopupBridge> popupForThisGame =
            (currentPopup && currentPopup->getChat().gameId == gameId) ? currentPopup : nullptr;

        Chat& chat = popupForThisGame ? popupForThisGame->getChat() : getChatByGameId(gameId);
        chat.addMessage(incomingChatMsg.civName, incomingChatMsg.message);
        if (popupForThisGame) {
            popupForThisGame->addMessage(incomingChatMsg.civName, incomingChatMsg.message);
        }

        if (!popupForThisGame && incomingChatMsg.civName != "System") {
            const std::optional<std::string> activeGameIdStr = resolveWorldScreenGameId();
            const std::optional<utils::UUID> activeGameUuid =
                activeGameIdStr.has_value() ? utils::toUUIDOrNull(*activeGameIdStr) : std::nullopt;

            if (!activeGameUuid.has_value() || *activeGameUuid != gameId) {
                // User is out of world screen or another game not currently on screen has a message.
                ++chat.unreadCount;
            } else {
                // Ensures that you are not getting notified for your own messages.
                const std::optional<std::string> currentPlayer = resolveWorldScreenCurrentPlayer();
                if (!currentPlayer.has_value() || *currentPlayer != incomingChatMsg.civName) {
                    ++chat.unreadCount;
                    triggerWorldScreenChatIndication();
                }
            }
        }
    });
}

void ChatStore::pollGlobalMessages(
    std::function<void(const std::string&, const std::string&)> action) {
    gdx::Gdx::app().postRunnable([action = std::move(action)]() {
        while (true) {
            std::pair<std::string, std::string> item;
            {
                auto& state = storeState();
                std::lock_guard<std::mutex> lock(state.mutex);
                if (state.globalMessages.empty()) {
                    break;
                }
                item = std::move(state.globalMessages.front());
                state.globalMessages.pop_front();
            }
            if (action) {
                action(item.first, item.second);
            }
        }
    });
}

void ChatStore::relayGlobalMessage(const std::string& message, const std::string& civName) {
    gdx::Gdx::app().postRunnable([message, civName]() {
        const std::shared_ptr<ChatPopupBridge> currentPopup = chatPopup();
        if (civName != "System") {
            const bool hasGlobal = (currentPopup == nullptr);
            setHasGlobalMessage(hasGlobal);
            if (hasGlobal) {
                triggerWorldScreenChatIndication();
            }
        }

        if (currentPopup) {
            currentPopup->addMessage(civName, message, std::string("one time"));
        } else {
            auto& state = storeState();
            std::lock_guard<std::mutex> lock(state.mutex);
            state.globalMessages.emplace_back(civName, message);
        }
    });
}

} // namespace unciv::logic::multiplayer::chat
