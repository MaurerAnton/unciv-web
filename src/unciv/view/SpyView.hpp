#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/models/Spy.hpp"
#include "unciv/view/OwnedView.hpp"

#include <optional>
#include <string>

namespace unciv::view {

class ForeignCityView;
class GameView;

/**
 * View of a [models::Spy] from the perspective of [viewer].
 *
 * Mirrors `com.unciv.view.SpyView` 1:1.
 */
class SpyView : public OwnedView<models::Spy> {
public:
    SpyView(models::Spy& spy,
            logic::civilization::Civilization& viewer,
            bool spectatorMode,
            GameView& gameView);

    SpyView(models::Spy& spy,
            logic::civilization::Civilization& viewer,
            GameView& gameView);

    SpyView(models::Spy& spy,
            logic::civilization::Civilization* viewer,
            bool spectatorMode,
            GameView* gameView);

    SpyView(const SpyView&) = default;
    SpyView& operator=(const SpyView&) = default;
    SpyView(SpyView&&) noexcept = default;
    SpyView& operator=(SpyView&&) noexcept = default;
    ~SpyView() override = default;

    logic::civilization::Civilization& owner() const override;

    // Navigation
    std::optional<ForeignCityView> getCityViewOrNull() const;

    // Data retrieval
    const std::string& name() const noexcept;
    const std::string& getName() const noexcept { return name(); }
    int getEffectiveRank() const;
    bool canMoveTo(const ForeignCityView& foreignCityView) const;

    // Actions
    bool tryMoveTo(const ForeignCityView* foreignCityView);
    bool tryMoveTo(const ForeignCityView& foreignCityView);
    bool tryMoveTo(const std::optional<ForeignCityView>& foreignCityView);

    /**
     * Registers `SpyView` factory callbacks into `GameView::RuntimeHooks`
     * while preserving any callbacks already installed.
     */
    static void registerRuntimeHooks();

private:
    models::Spy& requireSpy() const;

    models::Spy* spy_ = nullptr;
};

} // namespace unciv::view
