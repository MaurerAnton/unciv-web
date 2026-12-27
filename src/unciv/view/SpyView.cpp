#include "unciv/view/SpyView.hpp"

#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/view/ForeignCityView.hpp"
#include "unciv/view/GameView.hpp"

#include <memory>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::view {

namespace {

void ensureSpyViewHooksRegisteredOnce() {
    static std::once_flag onceFlag;
    std::call_once(onceFlag, []() { SpyView::registerRuntimeHooks(); });
}

struct SpyViewAutoRegistrar {
    SpyViewAutoRegistrar() { SpyView::registerRuntimeHooks(); }
};

[[maybe_unused]] const SpyViewAutoRegistrar kSpyViewAutoRegistrar{};

} // namespace

SpyView::SpyView(models::Spy& spy,
                 logic::civilization::Civilization& viewer,
                 bool isSpectatorMode,
                 GameView& gameViewRef)
    : OwnedView<models::Spy>(spy, viewer, isSpectatorMode, gameViewRef),
      spy_(&spy) {
    ensureSpyViewHooksRegisteredOnce();
}

SpyView::SpyView(models::Spy& spy,
                 logic::civilization::Civilization& viewer,
                 GameView& gameViewRef)
    : SpyView(spy, viewer, false, gameViewRef) {}

SpyView::SpyView(models::Spy& spy,
                 logic::civilization::Civilization* viewer,
                 bool isSpectatorMode,
                 GameView* gameViewPtr)
    : OwnedView<models::Spy>(&spy, viewer, isSpectatorMode, gameViewPtr),
      spy_(&spy) {
    ensureSpyViewHooksRegisteredOnce();
}

models::Spy& SpyView::requireSpy() const {
    if (spy_ == nullptr) {
        throw std::logic_error("SpyView wraps a null Spy");
    }
    return *spy_;
}

logic::civilization::Civilization& SpyView::owner() const {
    return requireSpy().civInfo();
}

std::optional<ForeignCityView> SpyView::getCityViewOrNull() const {
    logic::city::City* city = requireSpy().getCityOrNull();
    if (city == nullptr) {
        return std::nullopt;
    }
    if (gameView != nullptr) {
        if (const auto foreignCity = gameView->getForeignCityView(*city)) {
            return *foreignCity;
        }
    }
    return ForeignCityView(city, viewerPtr(), spectatorMode, gameView);
}

const std::string& SpyView::name() const noexcept {
    static const std::string kEmpty;
    return spy_ != nullptr ? spy_->name() : kEmpty;
}

int SpyView::getEffectiveRank() const {
    return requireSpy().getEffectiveRank();
}

bool SpyView::canMoveTo(const ForeignCityView& foreignCityView) const {
    return requireSpy().canMoveTo(foreignCityView.unwrap());
}

bool SpyView::tryMoveTo(const ForeignCityView* foreignCityView) {
    logic::city::City* targetCity =
        foreignCityView != nullptr
            ? const_cast<logic::city::City*>(foreignCityView->unwrapPtr())
            : nullptr;
    requireSpy().moveTo(targetCity);
    return true;
}

bool SpyView::tryMoveTo(const ForeignCityView& foreignCityView) {
    return tryMoveTo(&foreignCityView);
}

bool SpyView::tryMoveTo(const std::optional<ForeignCityView>& foreignCityView) {
    return tryMoveTo(foreignCityView.has_value() ? &(*foreignCityView) : nullptr);
}

void SpyView::registerRuntimeHooks() {
    auto hooks = GameView::getRuntimeHooks();
    if (!hooks.createSpyView) {
        hooks.createSpyView = [](models::Spy& spy,
                                 logic::civilization::Civilization& viewer,
                                 bool spectatorMode,
                                 GameView& gameView) -> std::shared_ptr<SpyView> {
            return std::make_shared<SpyView>(spy, viewer, spectatorMode, gameView);
        };
        GameView::setRuntimeHooks(std::move(hooks));
    }
}

} // namespace unciv::view
