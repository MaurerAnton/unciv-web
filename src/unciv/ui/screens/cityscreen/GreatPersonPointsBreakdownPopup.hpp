#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/city/GreatPersonPointsBreakdown.hpp"
#include "unciv/ui/popups/Popup.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace unciv::view {
class CityView;
} // namespace unciv::view

namespace unciv::ui::screens::cityscreen {

/**
 * Popup displaying the detailed base-point and percentage-bonus breakdown of Great Person Points
 * for a city (either across all Great People or filtered to a single Great Person).
 *
 * Mirrors `com.unciv.ui.screens.cityscreen.GreatPersonPointsBreakdownPopup` 1:1.
 *
 * Note: In C++, callers should construct instances via `std::make_shared` and invoke `open(true)`
 * (matching `Popup::open` ownership semantics), or call the `createAndOpen(...)` convenience factory
 * which mirrors the upstream constructor's trailing `open(true)`.
 */
class GreatPersonPointsBreakdownPopup : public popups::Popup {
public:
    /** Lightweight formatted line descriptor passed to the optional markup renderer hook. */
    struct MarkupLine {
        std::string text;
        std::string link;
        int header = 0;
        bool centered = false;
        bool separator = false;
    };

    /**
     * Optional runtime callbacks decoupling `GreatPersonPointsBreakdownPopup` from the
     * not-yet-translated `CityScreen` and `MarkupRenderer`. Built-in fallbacks allow full
     * standalone operation.
     */
    struct RuntimeHooks {
        /** Mirrors `cityScreen.stage`. */
        std::function<gdx::Stage*(CityScreen& cityScreen)> getStage;

        /** Mirrors `&cityScreen.cityView`. */
        std::function<const view::CityView*(const CityScreen& cityScreen)> getCityView;

        /** Mirrors `cityScreen.openCivilopedia(link)`. */
        std::function<void(CityScreen& cityScreen, const std::string& link)> openCivilopedia;

        /** Optional override mirroring `MarkupRenderer.render(lines) { linkAction(it) }`. */
        std::function<std::shared_ptr<gdx::Table>(
            const std::vector<MarkupLine>& lines,
            std::function<void(const std::string&)> linkAction)>
            renderMarkupLines;
    };

    /**
     * Builds the breakdown popup for [gppBreakdown].
     *
     * @param cityScreen   Owning city screen.
     * @param gppBreakdown Precomputed city GPP breakdown.
     * @param greatPerson  Optional specific Great Person unit name to filter by, or `std::nullopt`
     *                     to display all Great People.
     * @param autoOpen     When `true`, calls `open(true)` at the end of construction (mirroring
     *                     upstream `init { ... open(true) }`). Pass `false` when constructing via
     *                     `createAndOpen` so `open(true)` runs with a valid `shared_ptr`.
     */
    GreatPersonPointsBreakdownPopup(
        CityScreen& cityScreen,
        const logic::city::GreatPersonPointsBreakdown& gppBreakdown,
        const std::optional<std::string>& greatPerson = std::nullopt,
        bool autoOpen = true);

    ~GreatPersonPointsBreakdownPopup() override = default;

    /** Shared-ownership factory constructing the popup and immediately opening it with `force = true`. */
    static std::shared_ptr<GreatPersonPointsBreakdownPopup> createAndOpen(
        CityScreen& cityScreen,
        const logic::city::GreatPersonPointsBreakdown& gppBreakdown,
        const std::optional<std::string>& greatPerson = std::nullopt);

    /** Formats an entry across all Great Persons (`Entry.toString(isPercentage)`). */
    static std::string formatEntry(const logic::city::GreatPersonPointsBreakdown::Entry& entry,
                                   bool isPercentage);

    /** Formats an entry for a single Great Person amount (`Entry.toString(isPercentage, amount)`). */
    static std::string formatEntry(const logic::city::GreatPersonPointsBreakdown::Entry& entry,
                                   bool isPercentage,
                                   int amount);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static gdx::Stage& resolveStage(CityScreen& cityScreen);
    static std::shared_ptr<gdx::Table> renderLinesFallback(
        const std::vector<MarkupLine>& lines,
        const std::function<void(const std::string&)>& linkAction);
};

} // namespace unciv::ui::screens::cityscreen
