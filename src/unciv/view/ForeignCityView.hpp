#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/city/CityConstructions.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/models/ImmutableColor.hpp"
#include "unciv/models/Religion.hpp"
#include "unciv/view/OwnedView.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

// Forward declaration for UI Civilopedia FormattedLine (not yet translated).
namespace unciv::ui::screens::civilopediascreen {
class FormattedLine;
} // namespace unciv::ui::screens::civilopediascreen

namespace unciv::view {

class CityCombatantView;
class CityView;
class CivView;
class ForeignCivView;
class GameView;
class TileView;

/**
 * Contains information knowable to the viewer about foreign cities. Superclass of [CityView].
 *
 * Mirrors `com.unciv.view.ForeignCityView` 1:1.
 */
class ForeignCityView : public OwnedView<logic::city::City> {
public:
    /**
     * Hook factory constructing a UI `FormattedLine` from [CityConstructions::ProductionMarkupLine]
     * once `unciv::ui::screens::civilopediascreen::FormattedLine` is linked.
     */
    using FormattedLineFactory =
        std::function<std::shared_ptr<ui::screens::civilopediascreen::FormattedLine>(
            const logic::city::CityConstructions::ProductionMarkupLine&)>;

    static void setFormattedLineFactory(FormattedLineFactory factory);
    static FormattedLineFactory getFormattedLineFactory();

    ForeignCityView(logic::city::City& city,
                    logic::civilization::Civilization& viewer,
                    bool spectatorModeVal,
                    GameView& gameView);

    ForeignCityView(logic::city::City& city,
                    logic::civilization::Civilization& viewer,
                    GameView& gameView);

    ForeignCityView(logic::city::City& city,
                    logic::civilization::Civilization* viewer,
                    bool spectatorModeVal,
                    GameView* gameView);

    ForeignCityView(const ForeignCityView&) = default;
    ForeignCityView& operator=(const ForeignCityView&) = default;
    ForeignCityView(ForeignCityView&&) noexcept = default;
    ForeignCityView& operator=(ForeignCityView&&) noexcept = default;
    ~ForeignCityView() override = default;

    logic::civilization::Civilization& owner() const override;

    /** Mirrors `View.unwrap()` for sibling views and UI adapters. */
    logic::city::City& unwrap() const { return *city_; }
    logic::city::City* unwrapPtr() const noexcept { return city_; }

    const std::string& name() const;
    const std::string& id() const;

    /**
     * The owning civ's [CivView], as visible from [viewer]'s perspective.
     * For the viewing player's full CivView, use [CityView::viewingCiv].
     */
    CivView owningCivView() const;

    // Navigation
    [[deprecated("Scheduled for removal")]]
    logic::civilization::Civilization& getViewingCiv() const {
        return viewer();
    }

    /**
     * The owning civ of this city, as visible from [viewer]'s perspective.
     * For the viewing player's full CivView, use [CityView::viewingCiv].
     */
    virtual ForeignCivView& owningCiv() const;

    /**
     * The civ that originally founded this city, or `nullptr` if it has none
     * (e.g. diplomatic-marriage cities), as visible from [viewer]'s perspective.
     */
    ForeignCivView* getFoundingCiv() const;

    /** Get from a foreign view to an inner view if the viewer has permission to see city data. */
    std::optional<CityView> tryGetCityView() const;

    // Data retrieval
    int getHealth() const;
    int getMaxHealth() const;
    int getDefendingStrength() const;
    int getAttackingStrength() const;
    std::vector<TileView> getBombardableTiles() const;
    TileView getCenterTile() const;
    std::vector<TileView> getTiles() const;
    bool canBombard() const;
    int getBombardRange() const;

    /** Cities (of any civ) within [maxDistance] of this city. */
    std::vector<ForeignCityView> getNeighboringCities(int maxDistance = 12) const;

    int getPopulationCount() const;
    bool isCapital() const;
    bool canBeDestroyed(bool justCaptured = false) const;
    bool isPuppet() const;
    bool isBeingRazed() const;
    bool isInResistance() const;
    bool isWeLoveTheKingDayActive() const;
    bool isBlockaded() const;
    bool isConnectedToCapital() const;

    /**
     * Returns a UI `FormattedLine` via the registered [FormattedLineFactory] hook (or `nullptr`
     * if the UI layer has not registered a factory). Use [getProductionMarkupLine] or
     * [getProductionMarkupJson] for direct headless access to the markup data.
     */
    std::shared_ptr<ui::screens::civilopediascreen::FormattedLine> getProductionMarkup() const;
    logic::city::CityConstructions::ProductionMarkupLine getProductionMarkupLine() const;
    nlohmann::json getProductionMarkupJson() const;

    const std::string& getCityStateTypeName() const;
    bool isAtWarWith(const logic::civilization::Civilization& civ) const;
    bool civKnows(const logic::civilization::Civilization& civ) const;
    bool isKnownTo(const logic::civilization::Civilization& civ) const;
    logic::civilization::diplomacy::DiplomacyManager* getDiplomacyManagerWith(
        const logic::civilization::Civilization& civ) const;
    bool isEspionageEnabled() const;
    bool isReligionEnabled() const;
    bool spyIsSetUpAtCity(const logic::civilization::Civilization& viewerCiv) const;

    // Religion
    const models::Religion* getMajorityReligion() const;
    gdx::OrderedMap<std::string, int> getNumberOfFollowers() const;
    gdx::OrderedMap<std::string, int> getPressuresFromSurroundingCities() const;
    const std::optional<std::string>& getReligionThisIsTheHolyCityOf() const;
    bool isBlockedHolyCity() const;
    bool isHolyCity() const;
    /**
     * `true` if a unit with `UniqueType::PreventSpreadingReligion` of a religion other than
     * [fromReligion] (any, if `std::nullopt`) stands next to this city.
     */
    bool isProtectedByInquisitor(const std::optional<std::string>& fromReligion = std::nullopt) const;
    /** Pressure of the majority religion minus pressure of [otherReligion]. */
    int getPressureDeficit(const std::optional<std::string>& otherReligion) const;
    const models::Religion* getReligion(const std::optional<std::string>& religionName) const;

    /** Wraps [city] as a [CityCombatantView] for battle purposes. */
    std::shared_ptr<CityCombatantView> asCombatant() const;

protected:
    logic::city::City* city_ = nullptr;
};

// Helpers built on top of the view API, mirroring ForeignCityView.kt 1:1.
logic::map::HexCoord location(const ForeignCityView& cityView);
bool isCityState(const ForeignCityView& cityView);
models::ImmutableColor getNationOuterColor(const ForeignCityView& cityView);
models::ImmutableColor getCivInnerColor(const ForeignCityView& cityView);

} // namespace unciv::view
