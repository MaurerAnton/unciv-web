#pragma once

#include "gdx/KotlinCompat.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/event/EventBus.hpp"

#include <cstddef>
#include <exception>
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace unciv::ui::screens::multiplayerscreens {

/**
 * Vertically stacked, sorted list of tracked online multiplayer games with live
 * status indicators (user's turn, refresh in progress, and refresh error) updated
 * via `EventBus`.
 *
 * Mirrors `com.unciv.ui.screens.multiplayerscreens.GameList : VerticalGroup()` 1:1.
 */
class GameList : public gdx::WidgetGroup {
public:
    /**
     * Lightweight horizontal indicator container mirroring LibGDX `HorizontalGroup`
     * for status icons next to each game button.
     */
    class StatusIndicatorsGroup : public gdx::WidgetGroup {
    public:
        StatusIndicatorsGroup() = default;
        ~StatusIndicatorsGroup() override = default;

        float getPrefWidth() const override;
        float getPrefHeight() const override;
        void layout() override;
    };

    /**
     * Single game row displaying status indicators and the game name button.
     * Mirrors `private class GameDisplay : Table(), Comparable<GameDisplay>` 1:1.
     */
    class GameDisplay : public gdx::Table {
    public:
        GameDisplay(std::string multiplayerGameName,
                    std::optional<logic::GameInfoPreview> initialPreview,
                    std::exception_ptr error,
                    std::function<void(const std::string&)> onSelected);
        ~GameDisplay() override = default;

        const std::string& getGameName() const noexcept { return gameName_; }

        std::optional<logic::GameInfoPreview> preview;
        std::shared_ptr<gdx::TextButton> gameButton;
        std::shared_ptr<gdx::Actor> turnIndicator;
        std::shared_ptr<gdx::Actor> errorIndicator;
        std::shared_ptr<gdx::Actor> refreshIndicator;
        std::shared_ptr<StatusIndicatorsGroup> statusIndicators;
        logic::event::EventBus::EventReceiver events;

        bool isPlayersTurn() const;

        int compareTo(const GameDisplay& other) const;
        bool operator<(const GameDisplay& other) const { return compareTo(other) < 0; }
        bool operator==(const GameDisplay& other) const noexcept {
            return gameName_ == other.gameName_;
        }
        bool operator!=(const GameDisplay& other) const noexcept { return !(*this == other); }
        std::size_t hashCode() const noexcept { return std::hash<std::string>{}(gameName_); }

    private:
        void updateTurnIndicator();
        void updateErrorIndicator(bool hasError);
        static std::shared_ptr<gdx::Actor> createIndicator(const std::string& imagePath);

        std::string gameName_;
        std::function<void(const std::string&)> onSelected_;
    };

    std::function<void(const std::string&)> onSelected;

    explicit GameList(std::function<void(const std::string&)> onSelectedCallback);
    ~GameList() override = default;

    void update();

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

    const gdx::OrderedMap<std::string, std::shared_ptr<GameDisplay>>& getGameDisplays()
        const noexcept {
        return gameDisplays_;
    }

private:
    gdx::OrderedMap<std::string, std::shared_ptr<GameDisplay>> gameDisplays_;
    logic::event::EventBus::EventReceiver events_;
    float padTop_ = 0.0f;
    float padBottom_ = 0.0f;
};

} // namespace unciv::ui::screens::multiplayerscreens
