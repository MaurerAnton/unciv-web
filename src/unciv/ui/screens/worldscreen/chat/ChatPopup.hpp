#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/multiplayer/chat/ChatStore.hpp"
#include "unciv/ui/components/widgets/UncivTextField.hpp"
#include "unciv/ui/popups/Popup.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace unciv::ui::screens::worldscreen::chat {

/**
 * One chat line: no bubble - nation-colored name + white body.
 *
 * Mirrors top-level `createChatMessageLine` in `ChatPopup.kt` 1:1.
 */
std::shared_ptr<gdx::Table> createChatMessageLine(
    const logic::GameInfo& gameInfo,
    const std::string& senderCivName,
    const std::string& message,
    const std::optional<std::string>& suffix = std::nullopt);

/**
 * Modal multiplayer chat popup displaying per-game and one-time global chat messages
 * along with an input box and send button.
 *
 * Implements `ChatPopupBridge` so `ChatStore` can route live incoming messages directly.
 * Mirrors `com.unciv.ui.screens.worldscreen.chat.ChatPopup` 1:1.
 */
class ChatPopup : public popups::Popup,
                  public logic::multiplayer::chat::ChatPopupBridge {
public:
    /**
     * Runtime callbacks decoupling `ChatPopup` from the not-yet-translated `WorldScreen`
     * (`stage`, `gameInfo`).
     */
    struct RuntimeHooks {
        /** Mirrors `worldScreen.stage`. */
        std::function<gdx::Stage*(WorldScreen& worldScreen)> getWorldScreenStage;

        /**
         * Mirrors `worldScreen.gameInfo`. Falls back to `UncivGame::RuntimeHooks::getWorldScreenGameInfo`
         * and `UncivGame::getGameInfoOrNull()`.
         */
        std::function<std::shared_ptr<logic::GameInfo>(const WorldScreen& worldScreen)>
            getWorldScreenGameInfo;
    };

    /** Public upstream constructor property (`val chat: Chat`). */
    logic::multiplayer::chat::Chat& chat;

    ChatPopup(logic::multiplayer::chat::Chat& chatRef, WorldScreen& worldScreenRef);
    ~ChatPopup() override;

    ChatPopup(const ChatPopup&) = delete;
    ChatPopup& operator=(const ChatPopup&) = delete;
    ChatPopup(ChatPopup&&) = delete;
    ChatPopup& operator=(ChatPopup&&) = delete;

    /**
     * Factory creating a shared `ChatPopup` suitable for `open()` (which retains ownership
     * on `stageToShowOn` until closed).
     */
    static std::shared_ptr<ChatPopup> create(
        logic::multiplayer::chat::Chat& chatRef,
        WorldScreen& worldScreenRef);

    // ChatPopupBridge overrides
    logic::multiplayer::chat::Chat& getChat() override { return chat; }
    const logic::multiplayer::chat::Chat& getChat() const override { return chat; }

    /** Trims the input field and requests sending a chat message for the current user's civ. */
    void sendMessage();

    /** Appends a formatted chat message row to `chatTable` and optionally scrolls to the bottom. */
    void addMessage(const std::string& senderCivName,
                    const std::string& message,
                    const std::optional<std::string>& suffix = std::nullopt,
                    bool scroll = true) override;

    /** Closes the popup and clears `ChatStore::chatPopup()` if it still points to this popup. */
    void close() override;

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    class EnterKeyListener;

    static gdx::Stage& resolveWorldScreenStage(WorldScreen& worldScreenRef);
    std::shared_ptr<logic::GameInfo> resolveGameInfo() const;

    void populateChat();
    void scrollToBottom();

    WorldScreen& worldScreen_;
    std::shared_ptr<gdx::Table> chatTable_;
    std::shared_ptr<gdx::ScrollPane> scrollPane_;
    std::shared_ptr<components::widgets::UncivTextField> messageField_;
    std::shared_ptr<bool> aliveFlag_;
};

} // namespace unciv::ui::screens::worldscreen::chat
