#pragma once

/**
 * In-memory multiplayer chat state and message routing store.
 *
 * Mirrors `com.unciv.logic.multiplayer.chat.ChatStore` 1:1.
 */

#include "unciv/logic/multiplayer/chat/ChatWebSocket.hpp"
#include "unciv/utils/Randomness.hpp"

#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace unciv::logic::multiplayer::chat {

class Chat;

/**
 * Minimal UI bridge decoupling [ChatStore] from `ui::screens::worldscreen::chat::ChatPopup`.
 */
class ChatPopupBridge {
public:
    virtual ~ChatPopupBridge() = default;
    virtual Chat& getChat() = 0;
    virtual const Chat& getChat() const = 0;
    virtual void addMessage(const std::string& senderCivName,
                            const std::string& message,
                            const std::optional<std::string>& suffix = std::nullopt,
                            bool scroll = true) = 0;
};

/**
 * Per-game chat log and unread counter.
 *
 * Mirrors `com.unciv.logic.multiplayer.chat.Chat` 1:1.
 */
class Chat {
public:
    static const std::pair<std::string, std::string> INITIAL_MESSAGE;

    utils::UUID gameId;
    int unreadCount = 0;

    explicit Chat(utils::UUID gameIdValue);
    Chat(const Chat& other);
    Chat& operator=(const Chat& other);
    Chat(Chat&& other) noexcept;
    Chat& operator=(Chat&& other) noexcept;

    int length() const;

    /**
     * Only requests a message to be sent. Does not guarantee delivery.
     * The server will relay it back if delivery was acknowledged.
     */
    void requestMessageSend(const std::string& civName, const std::string& message) const;

    /** Appends a `(civName, message)` entry to this chat history. */
    void addMessage(const std::string& civName, const std::string& message);

    /** Invokes [action] for each stored `(civName, message)` pair in arrival order. */
    void forEachMessage(
        const std::function<void(const std::string&, const std::string&)>& action) const;

    /** Equality compares primary constructor property [gameId], matching Kotlin `data class Chat`. */
    bool operator==(const Chat& other) const noexcept { return gameId == other.gameId; }
    bool operator!=(const Chat& other) const noexcept { return !(*this == other); }

private:
    mutable std::mutex messagesMutex_;
    std::vector<std::pair<std::string, std::string>> messages_;
};

/**
 * Global chat storage and relay hub for multiplayer games.
 *
 * Mirrors `com.unciv.logic.multiplayer.chat.ChatStore` 1:1.
 */
class ChatStore {
public:
    /**
     * Runtime hooks decoupling [ChatStore] from `ui::screens::worldscreen::WorldScreen`
     * and `ChatButton`.
     */
    struct RuntimeHooks {
        /** Mirrors `UncivGame.Current.worldScreen?.gameInfo?.gameId`. */
        std::function<std::optional<std::string>()> getWorldScreenGameId;

        /** Mirrors `UncivGame.Current.worldScreen?.gameInfo?.currentPlayer`. */
        std::function<std::optional<std::string>()> getWorldScreenCurrentPlayer;

        /** Mirrors `UncivGame.Current.worldScreen?.chatButton?.triggerChatIndication()`. */
        std::function<void()> triggerWorldScreenChatIndication;
    };

    ChatStore() = delete;

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

    /** Currently open chat popup observing incoming messages, or nullptr. */
    static std::shared_ptr<ChatPopupBridge> chatPopup();
    static void setChatPopup(std::shared_ptr<ChatPopupBridge> popup);

    /** True when a non-System global message arrived while no chat popup was open. */
    static bool hasGlobalMessage();
    static void setHasGlobalMessage(bool value);

    static Chat& getChatByGameId(const utils::UUID& gameId);
    static Chat& getChatByGameId(const std::string& gameId);
    static std::shared_ptr<Chat> getChatPtrByGameId(const utils::UUID& gameId);

    static std::vector<std::string> getGameIds();

    /** Clears all cached game chats and pending global messages. */
    static void clear();

    static void relayChatMessage(const Response::Chat& incomingChatMsg);

    static void pollGlobalMessages(
        std::function<void(const std::string&, const std::string&)> action);

    static void relayGlobalMessage(const std::string& message,
                                   const std::string& civName = "System");
};

} // namespace unciv::logic::multiplayer::chat
