#include "unciv/view/PopupAlertView.hpp"

#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/view/CivView.hpp"

#include <memory>
#include <mutex>
#include <utility>

namespace unciv::view {

namespace {

void ensurePopupAlertViewHooksRegisteredOnce() {
    static std::once_flag onceFlag;
    std::call_once(onceFlag, []() { PopupAlertView::registerRuntimeHooks(); });
}

struct PopupAlertViewAutoRegistrar {
    PopupAlertViewAutoRegistrar() { PopupAlertView::registerRuntimeHooks(); }
};

[[maybe_unused]] const PopupAlertViewAutoRegistrar kPopupAlertViewAutoRegistrar{};

} // namespace

PopupAlertView::PopupAlertView(const logic::civilization::PopupAlert& alert,
                               logic::civilization::Civilization& civ)
    : type(alert.type),
      name(logic::civilization::AlertTypeUtil::name(alert.type)),
      value(alert.value),
      noActionRequired(logic::civilization::AlertTypeUtil::noActionRequired(alert.type)),
      actionNames(logic::civilization::AlertTypeUtil::getActions(alert.type, alert, civ).keys()) {
    ensurePopupAlertViewHooksRegisteredOnce();
}

void PopupAlertView::registerRuntimeHooks() {
    auto hooks = CivView::getRuntimeHooks();
    if (!hooks.createPopupAlertView) {
        hooks.createPopupAlertView = [](const logic::civilization::PopupAlert& alert,
                                        logic::civilization::Civilization& civ)
            -> std::shared_ptr<PopupAlertView> {
            return std::make_shared<PopupAlertView>(alert, civ);
        };
        CivView::setRuntimeHooks(std::move(hooks));
    }
}

} // namespace unciv::view
