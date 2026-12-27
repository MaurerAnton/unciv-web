#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ui/popups/AnimatedMenuPopup.hpp"

#include <memory>

namespace unciv::ui::popups {

/**
 * Adds (partial) scrollability to `AnimatedMenuPopup`.
 *
 * Provide content by implementing [createScrollableContent] and [createFixedContent].
 * If you need to modify outer wrapper styling, override [createWrapperTable].
 *
 * Mirrors `com.unciv.ui.popups.ScrollableAnimatedMenuPopup` 1:1.
 */
class ScrollableAnimatedMenuPopup : public AnimatedMenuPopup {
public:
    ScrollableAnimatedMenuPopup(gdx::Stage& stage,
                                const gdx::Actor& actor,
                                int align = gdx::Align::topRight);

    ~ScrollableAnimatedMenuPopup() override = default;

    /**
     * Final override splitting content into [createScrollableContent], [createFixedContent],
     * and [createWrapperTable].
     */
    std::shared_ptr<gdx::Table> createContentTable() final override;

    /**
     * Provides an empty wrapper Table.
     * Override only to change styling. By default, a rounded-edge dark gray background and
     * 5f vertical / 15f horizontal padding for the two halves is used.
     */
    virtual std::shared_ptr<gdx::Table> createWrapperTable();

    /**
     * Provides the scrollable top part.
     * @return `nullptr` to abort opening the entire Popup.
     */
    virtual std::shared_ptr<gdx::Table> createScrollableContent() = 0;

    /**
     * Provides the fixed bottom part.
     * @return `nullptr` to make the entire Popup scrollable (so the fixed part takes no vertical space).
     */
    virtual std::shared_ptr<gdx::Table> createFixedContent() = 0;

    /**
     * Determines maximum usable width using `stageToShowOn` (not `getStage()`, which may be unset).
     */
    virtual float maxPopupWidth();

    /**
     * Determines maximum usable height using `stageToShowOn` (not `getStage()`, which may be unset).
     */
    virtual float maxPopupHeight();

protected:
    ScrollableAnimatedMenuPopup(DeferShowTag tag,
                                gdx::Stage& stage,
                                const gdx::Actor& actor,
                                int align = gdx::Align::topRight);
};

} // namespace unciv::ui::popups
