#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ui/components/widgets/ZoomableScrollPane.hpp"

#include <functional>
#include <string>

namespace unciv::ui::screens::worldscreen {

/**
 * Pair of "+" and en-dash zoom buttons controlling a [components::widgets::ZoomableScrollPane].
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.ZoomButtonPair : Table(BaseScreen.skin)` 1:1.
 */
class ZoomButtonPair : public gdx::Table {
public:
    explicit ZoomButtonPair(components::widgets::ZoomableScrollPane& mapHolder);
    ~ZoomButtonPair() override = default;

private:
    gdx::Cell& addButton(const std::string& text, std::function<void()> action);

    components::widgets::ZoomableScrollPane& mapHolder_;
};

} // namespace unciv::ui::screens::worldscreen
