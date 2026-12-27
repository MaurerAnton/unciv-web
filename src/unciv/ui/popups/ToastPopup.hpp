#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/ui/popups/Popup.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>

namespace unciv::ui::popups {

/**
 * Unobtrusive popup which closes itself after a given amount of time.
 * - Shows on top of other Popups, but not on top of other ToastPopups.
 * - Several calls in a short time are shown sequentially, each waiting its turn.
 * - Clicking a Toast pins it visible with a round close button; clicking again closes it.
 * - Supports color markup via `ColorMarkupLabel`, using guillemets (`\xC2\xAB...\xC2\xBB`) instead of `[]`.
 *
 * Mirrors `com.unciv.ui.popups.ToastPopup` 1:1.
 */
class ToastPopup : public Popup {
public:
    /** Duration in milliseconds before automatic dismissal (defaults to 2000 ms). */
    const std::int64_t time;

    ToastPopup(const std::string& message,
               gdx::Stage& stageToShowOn,
               std::int64_t time = 2000);

    ToastPopup(const std::string& message,
               screens::basescreen::BaseScreen& screen,
               std::int64_t time = 2000);

    ~ToastPopup() override;

    /**
     * Preferred shared-ownership factory constructing the toast and opening it after the
     * `std::shared_ptr` control block is established so the stage retains ownership.
     */
    static std::shared_ptr<ToastPopup> create(const std::string& message,
                                              gdx::Stage& stageToShowOn,
                                              std::int64_t time = 2000);

    static std::shared_ptr<ToastPopup> create(const std::string& message,
                                              screens::basescreen::BaseScreen& screen,
                                              std::int64_t time = 2000);

    void close() override;
    void setVisible(bool visible) override;

private:
    struct DeferOpenTag {};
    struct TimerState;

    ToastPopup(DeferOpenTag,
               const std::string& message,
               gdx::Stage& stageToShowOn,
               std::int64_t time);

    void initializeContent(const std::string& message);
    void openAndPosition();
    void startTimer();
    void stopTimer();
    void stayVisible();

    std::mutex timerMutex_;
    utils::Job timerJob_;
    std::shared_ptr<TimerState> timerState_;
    std::shared_ptr<std::atomic<bool>> aliveToken_;
};

} // namespace unciv::ui::popups
