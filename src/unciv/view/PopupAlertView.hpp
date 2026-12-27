#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"

#include <string>
#include <vector>

namespace unciv::view {

/**
 * Snapshot of a [logic::civilization::PopupAlert] exposed via the [CivView] API.
 *
 * Mirrors `com.unciv.view.PopupAlertView` 1:1.
 */
class PopupAlertView {
public:
    /** The [logic::civilization::AlertType] of this alert. */
    logic::civilization::AlertType type;

    /** Name of the alert type, used to identify the alert in `CivView::getPopupAlert` and `CivView::activateAlertAction`. */
    std::string name;

    /** Payload string of the underlying alert (civ name, city id, etc.). */
    std::string value;

    /** `true` when all actions are pure dismissals, so clicking outside the popup can close it. */
    bool noActionRequired = false;

    /** Names of the actions the player can take in response to this alert. */
    std::vector<std::string> actionNames;

    PopupAlertView(const logic::civilization::PopupAlert& alert,
                   logic::civilization::Civilization& civ);

    PopupAlertView(const PopupAlertView&) = default;
    PopupAlertView& operator=(const PopupAlertView&) = default;
    PopupAlertView(PopupAlertView&&) noexcept = default;
    PopupAlertView& operator=(PopupAlertView&&) noexcept = default;
    ~PopupAlertView() = default;

    bool operator==(const PopupAlertView& other) const = default;
    bool operator!=(const PopupAlertView& other) const = default;

    /**
     * Registers `PopupAlertView` factory callbacks into `CivView::RuntimeHooks`
     * while preserving any callbacks already installed.
     */
    static void registerRuntimeHooks();
};

} // namespace unciv::view
