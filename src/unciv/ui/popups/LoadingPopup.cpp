#include "unciv/ui/popups/LoadingPopup.hpp"

#include "unciv/Constants.hpp"

namespace unciv::ui::popups {

LoadingPopup::LoadingPopup(screens::basescreen::BaseScreen& screen)
    : Popup(screen, Scrollability::None) {
    initializeContent();
    open(true);
}

LoadingPopup::LoadingPopup(gdx::Stage& stage)
    : Popup(stage, Scrollability::None) {
    initializeContent();
    open(true);
}

LoadingPopup::LoadingPopup(DeferOpenTag, screens::basescreen::BaseScreen& screen)
    : Popup(screen, Scrollability::None) {
    initializeContent();
}

LoadingPopup::LoadingPopup(DeferOpenTag, gdx::Stage& stage)
    : Popup(stage, Scrollability::None) {
    initializeContent();
}

std::shared_ptr<LoadingPopup> LoadingPopup::create(screens::basescreen::BaseScreen& screen) {
    std::shared_ptr<LoadingPopup> popup(new LoadingPopup(DeferOpenTag{}, screen));
    popup->open(true);
    return popup;
}

std::shared_ptr<LoadingPopup> LoadingPopup::create(gdx::Stage& stage) {
    std::shared_ptr<LoadingPopup> popup(new LoadingPopup(DeferOpenTag{}, stage));
    popup->open(true);
    return popup;
}

void LoadingPopup::initializeContent() {
    setName("LoadingPopup");
    addGoodSizedLabel(Constants::loading);
}

} // namespace unciv::ui::popups
