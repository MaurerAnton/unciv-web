#pragma once

#include "gdx/KotlinCompat.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/AlternatingStateManager.hpp"
#include "unciv/logic/event/EventBus.hpp"
#include "unciv/logic/multiplayer/MultiplayerGamePreview.hpp"
#include "unciv/ui/components/widgets/LoadingImage.hpp"

#include <atomic>
#include <memory>
#include <optional>
#include <string>
#include <unordered_set>

namespace unciv::ui::screens::worldscreen::status {

/**
 * Status bar button showing multiplayer sync spinner, flashing turn-ready indicator badge for
 * other multiplayer games, and opening [MultiplayerStatusPopup] on click.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.status.MultiplayerStatusButton : Button(BaseScreen.skin), Disposable` 1:1.
 */
class MultiplayerStatusButton : public gdx::Button {
public:
    MultiplayerStatusButton(
        basescreen::BaseScreen& screen,
        std::shared_ptr<logic::multiplayer::MultiplayerGamePreview> curGame);
    ~MultiplayerStatusButton() override;

    /** Mirrors `Disposable.dispose()`. */
    virtual void dispose();

private:
    class TurnIndicator : public gdx::WidgetGroup {
    public:
        std::shared_ptr<gdx::Label> gameAmount;
        std::shared_ptr<gdx::Image> image;
        logic::AlternatingStateManager flash;

        TurnIndicator();
        ~TurnIndicator() override;

        void update(int gamesWithUpdates);
        void dispose();

        float getPrefWidth() const override;
        float getPrefHeight() const override;
        void layout() override;
    };

    void startLoading();
    void stopLoading();
    std::unordered_set<std::string> getInitialGamesWithCurrentTurn() const;
    std::unordered_set<std::string> findGamesToBeNotifiedAbout(
        const gdx::OrderedSet<std::shared_ptr<logic::multiplayer::MultiplayerGamePreview>>& games)
        const;
    void updateTurnIndicator(bool flash = true);

    std::optional<std::string> curGameName_;
    std::shared_ptr<components::widgets::LoadingImage> loadingImage_;
    std::shared_ptr<TurnIndicator> turnIndicator_;
    gdx::Cell* turnIndicatorCell_ = nullptr;
    std::unordered_set<std::string> gameNamesWithCurrentTurn_;
    logic::event::EventBus::EventReceiver events_;
    std::shared_ptr<std::atomic<bool>> aliveToken_;
};

} // namespace unciv::ui::screens::worldscreen::status
