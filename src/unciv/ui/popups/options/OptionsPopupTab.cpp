#include "unciv/ui/popups/options/OptionsPopupTab.hpp"

#include <stdexcept>

namespace unciv::ui::popups::options {

namespace {

UncivGame& requireGame(OptionsPopup& popup) {
    if (popup.game != nullptr) {
        return *popup.game;
    }
    return UncivGame::current();
}

models::metadata::GameSettings& requireSettings(OptionsPopup& popup) {
    if (popup.settings != nullptr) {
        return *popup.settings;
    }
    return requireGame(popup).settings;
}

} // namespace

OptionsPopupTab::OptionsPopupTab(OptionsPopup& popup)
    : optionsPopup(popup),
      settings(requireSettings(popup)),
      game(requireGame(popup)) {
    pad(10.0f);
    defaults().pad(5.0f);
}

float OptionsPopupTab::getRightWidgetMinWidth() const {
    return optionsPopup.rightWidgetMinWidth;
}

OptionsPopupPages OptionsPopupTab::getActivePage() const {
    return optionsPopup.getActivePage();
}

bool OptionsPopupTab::selectPage(const std::string& name) {
    if (optionsPopup.tabs == nullptr) {
        return false;
    }
    return optionsPopup.tabs->selectPage(name);
}

void OptionsPopupTab::replacePage(
    const std::function<std::shared_ptr<OptionsPopupTab>(OptionsPopup&)>& factory) {
    if (optionsPopup.tabs == nullptr || !factory) {
        return;
    }
    optionsPopup.tabs->replacePage(OptionsPopupPagesUtil::ordinal(getActivePage()),
                                   factory(optionsPopup));
}

void OptionsPopupTab::lateInitialize() {
    isInitialized_ = true;
}

void OptionsPopupTab::activated(int index,
                                const std::string& caption,
                                components::widgets::TabbedPager& pager) {
    (void)index;
    (void)caption;
    (void)pager;
    if (!isInitialized_) {
        lateInitialize();
    }
}

void OptionsPopupTab::subSelect(const std::optional<std::string>& select) {
    (void)select;
}

} // namespace unciv::ui::popups::options
