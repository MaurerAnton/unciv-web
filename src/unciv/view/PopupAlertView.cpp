#include "unciv/view/PopupAlertView.hpp"

#include "unciv/logic/civilization/Civilization.hpp"

namespace unciv::view {

PopupAlertView::PopupAlertView(const logic::civilization::PopupAlert& alert,
                               logic::civilization::Civilization& civ)
    : type(alert.type),
      name(logic::civilization::AlertTypeUtil::name(alert.type)),
      value(alert.value),
      noActionRequired(logic::civilization::AlertTypeUtil::noActionRequired(alert.type)),
      actionNames(logic::civilization::AlertTypeUtil::getActions(alert.type, alert, civ).keys()) {}

} // namespace unciv::view
