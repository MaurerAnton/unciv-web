#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"

#include <atomic>
#include <cstdint>
#include <memory>

namespace unciv::ui::screens::worldscreen::status {

class NextTurnButton;

/**
 * Animated slim progress bar overlaid along the bottom edge of [NextTurnButton] while
 * background turn processing runs.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.status.NextTurnProgress : Table()` 1:1.
 */
class NextTurnProgress : public gdx::Table {
public:
    explicit NextTurnProgress(NextTurnButton* nextTurnButton);
    ~NextTurnProgress() override;

    /**
     * Preferred factory ensuring a `std::shared_ptr` control block exists so [NextTurnProgress]
     * can safely attach itself to [NextTurnButton] and schedule GL-thread updates.
     */
    static std::shared_ptr<NextTurnProgress> create(NextTurnButton* nextTurnButton);

    /** Wires `TurnManager::RuntimeHooks::incrementProgressBar` to [increment] (idempotent). */
    static void registerRuntimeHooks();

    void start(WorldScreen& worldScreen);
    void increment();

    int getProgress() const noexcept { return progress_.load(); }
    int getProgressMax() const noexcept { return progressMax_; }

private:
    /** Background tint will be color of the right (shrinking) part of the bar - UI mods can override this. */
    static gdx::Color defaultRightColor();
    /** Minimum height of the bar if the moddable background has no minHeight. */
    static constexpr float defaultBarHeight = 4.0f;
    /** Distance from bottom of NextTurnButton. */
    static constexpr float barYPos = 1.0f;
    /** Bar width is NextTurnButton.width minus background ninepatch's declared outer widths minus this. */
    static constexpr float removeHorizontalPad = 25.0f;
    /** Speed of fading the bar in when it starts being rendered. */
    static constexpr float fadeInDuration = 1.0f;

    void startUpdateProgress();
    void updateProgress();

    // Nullable so we can free the reference once the ProgressBar is shown.
    NextTurnButton* nextTurnButton_ = nullptr;
    std::atomic<int> progress_{-1};
    int progressMax_ = 0;
    std::atomic<bool> isDirty_{false};
    float barWidth_ = 0.0f;
    std::uintptr_t worldScreenHash_ = 0;
    std::shared_ptr<std::atomic<bool>> aliveToken_;
};

} // namespace unciv::ui::screens::worldscreen::status
