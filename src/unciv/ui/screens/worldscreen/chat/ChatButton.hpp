#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/AlternatingStateManager.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/multiplayer/chat/ChatStore.hpp"
#include "unciv/ui/images/IconTextButton.hpp"

#include <functional>
#include <memory>

namespace unciv::ui::screens::worldscreen::chat {

/**
 * WorldScreen toolbar button opening [ChatPopup], showing an unread count badge and
 * flashing orange when new multiplayer chat messages arrive.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.chat.ChatButton` 1:1.
 */
class ChatButton : public images::IconTextButton {
public:
    /**
     * Runtime callbacks decoupling `ChatButton` from the not-yet-translated `WorldScreen`
     * (`gameInfo`, `techPolicyAndDiplomacy`).
     */
    struct RuntimeHooks {
        /**
         * Mirrors `worldScreen.gameInfo`. Falls back to `ChatPopup::RuntimeHooks::getWorldScreenGameInfo`,
         * `UncivGame::RuntimeHooks::getWorldScreenGameInfo`, and `UncivGame::getGameInfoOrNull()`.
         */
        std::function<std::shared_ptr<logic::GameInfo>(const WorldScreen& worldScreen)>
            getWorldScreenGameInfo;

        /** Mirrors `&worldScreen.techPolicyAndDiplomacy` (used for positioning below it). */
        std::function<const gdx::Actor*(const WorldScreen& worldScreen)>
            getTechPolicyAndDiplomacy;
    };

    /** Public upstream constructor property (`val worldScreen: WorldScreen`). */
    WorldScreen& worldScreen;

    explicit ChatButton(WorldScreen& worldScreenRef);
    ~ChatButton() override;

    ChatButton(const ChatButton&) = delete;
    ChatButton& operator=(const ChatButton&) = delete;
    ChatButton(ChatButton&&) = delete;
    ChatButton& operator=(ChatButton&&) = delete;

    /** Updates the unread badge and starts the orange color flash indication. */
    void triggerChatIndication();

    /**
     * Toggles [ChatButton] if needed and also starts or stops [ChatWebSocket] as required.
     */
    void refreshVisibility();

    /** Positions this button immediately below `worldScreen.techPolicyAndDiplomacy`. */
    void updatePosition();

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static std::shared_ptr<logic::GameInfo> resolveGameInfo(const WorldScreen& worldScreenRef);
    static std::shared_ptr<logic::multiplayer::chat::Chat> resolveChat(
        const WorldScreen& worldScreenRef);

    void updateBadge();

    std::shared_ptr<bool> aliveFlag_;
    std::shared_ptr<logic::multiplayer::chat::Chat> chat_;
    std::shared_ptr<gdx::TextButton> badge_;
    logic::AlternatingStateManager flash_;
};

} // namespace unciv::ui::screens::worldscreen::chat
