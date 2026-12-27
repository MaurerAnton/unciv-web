#include "unciv/view/SpyView.hpp"

#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/view/ForeignCityView.hpp"
#include "unciv/view/GameView.hpp"

#include <optional>
#include <stdexcept>
#include <string>

namespace unciv::view {

SpyView::SpyView(models::Spy& spy,
                 logic::civilization::Civilization& viewer,
                 bool isSpectatorMode,
                 GameView& gameViewRef)
    : OwnedView<models::Spy>(spy, viewer, isSpectatorMode, gameViewRef),
      spy_(&spy) {}

SpyView::SpyView(models::Spy& spy,
                 logic::civilization::Civilization& viewer,
                 GameView& gameViewRef)
    : SpyView(spy, viewer, false, gameViewRef) {}

SpyView::SpyView(models::Spy& spy,
                 logic::civilization::Civilization* viewer,
                 bool isSpectatorMode,
                 GameView* gameViewPtr)
    : OwnedView<models::Spy>(&spy, viewer, isSpectatorMode, gameViewPtr),
      spy_(&spy) {}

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
    if (GameView* gv = gameViewPtr(); gv != nullptr) {
        return gv->getForeignCityView(*city);
    }
    return ForeignCityView(*city, viewerPtr(), spectatorMode, nullptr);
}

const std::string& SpyView::name() const noexcept {
    static const std::string kEmpty;
    return spy_ != nullptr ? spy_->name() : kEmpty;
}

int SpyView::getEffectiveRank() const {
    return requireSpy().getEffectiveRank();
}

bool SpyView::canMoveTo(const ForeignCityView& foreignCityView) const {
    return requireSpy().canMoveTo(unwrapView(foreignCityView));
}

bool SpyView::tryMoveTo(const ForeignCityView* foreignCityView) {
    logic::city::City* targetCity =
        foreignCityView != nullptr ? unwrapViewPtr(foreignCityView) : nullptr;
    requireSpy().moveTo(targetCity);
    return true;
}

bool SpyView::tryMoveTo(const ForeignCityView& foreignCityView) {
    return tryMoveTo(&foreignCityView);
}

bool SpyView::tryMoveTo(const std::optional<ForeignCityView>& foreignCityView) {
    return tryMoveTo(foreignCityView.has_value() ? &(*foreignCityView) : nullptr);
}

} // namespace unciv::view
