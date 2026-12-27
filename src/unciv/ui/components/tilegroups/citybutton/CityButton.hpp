#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/models/Religion.hpp"
#include "unciv/models/TutorialTrigger.hpp"
#include "unciv/models/ruleset/IConstruction.hpp"
#include "unciv/models/skins/SkinStrings.hpp"
#include "unciv/models/stats/Stats.hpp"
#include "unciv/view/CivView.hpp"
#include "unciv/view/DiplomacyManagerView.hpp"
#include "unciv/view/ForeignCivView.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

// Forward declarations for untranslated view and UI screen/popup types in their upstream namespaces.
namespace unciv::view {
class CityConstructionsView;
class CityView;
class ForeignCityView;
class ForeignMapUnitView;
class GameView;
class TileView;
} // namespace unciv::view

namespace unciv::ui {
namespace popups {
class Popup;
} // namespace popups

namespace screens {
namespace basescreen {
class BaseScreen;
} // namespace basescreen

namespace cityscreen {
class CityReligionInfoTable;
class CityScreen;
} // namespace cityscreen

namespace diplomacyscreen {
class DiplomacyScreen;
} // namespace diplomacyscreen

namespace worldscreen {
class WorldScreen;
namespace unit {
class UnitTable;
} // namespace unit
} // namespace worldscreen
} // namespace screens

namespace components::tilegroups {
class TileGroup;
} // namespace components::tilegroups
} // namespace unciv::ui

namespace unciv::ui::components::tilegroups::citybutton {

class CityTable;

/**
 * The city "button" with decorations on the WorldScreen map.
 * - Manages moving down when selected ([moveButtonDown], [moveButtonUp]).
 * - Does not include the garrison / air unit list when the city is selected.
 *
 * Top to bottom:
 * - [AirUnitTable] (if there are any)
 * - [DefenceTable]
 * - [CityTable]
 * - [InfluenceTable] (city-states only)
 * - [StatusTable]
 * Floating:
 * - Health bar (if damaged and viewable), positioned just inside the upper border of [CityTable]
 * - Hidden unit markers (as little triangles just below [CityTable])
 *
 * Mirrors `com.unciv.ui.components.tilegroups.citybutton.CityButton` 1:1.
 */
class CityButton : public gdx::Table {
public:
    /**
     * Runtime callbacks bridging `citybutton` widgets to untranslated view wrappers
     * (`ForeignCityView`, `CityView`, `CityConstructionsView`, `TileView`, `ForeignMapUnitView`)
     * and higher-layer screen/popup classes (`WorldScreen`, `UnitTable`, `CityScreen`,
     * `DiplomacyScreen`, `Popup`, `CityReligionInfoTable`, `BaseScreen`).
     */
    struct RuntimeHooks {
        // --- ForeignCityView ---
        std::function<logic::civilization::Civilization*(const view::ForeignCityView&)>
            getCityViewingCiv;
        std::function<bool(const view::ForeignCityView&)> isCityOwnedByViewer;
        std::function<std::string(const view::ForeignCityView&)> getCityName;
        std::function<view::ForeignCivView*(const view::ForeignCityView&)> getCityOwningCiv;
        std::function<int(const view::ForeignCityView&)> getCityPopulationCount;
        std::function<bool(const view::ForeignCityView&)> isCityCapital;
        std::function<bool(const view::ForeignCityView&)> isCityState;
        std::function<std::string(const view::ForeignCityView&)> getCityStateTypeName;
        std::function<int(const view::ForeignCityView&)> getCityHealth;
        std::function<int(const view::ForeignCityView&)> getCityMaxHealth;
        std::function<int(const view::ForeignCityView&)> getCityDefendingStrength;
        std::function<bool(const view::ForeignCityView&, const logic::civilization::Civilization&)>
            isCityAtWarWith;
        std::function<const models::Religion*(const view::ForeignCityView&)>
            getCityMajorityReligion;
        std::function<bool(const view::ForeignCityView&)> isCityBlockaded;
        std::function<bool(const view::ForeignCityView&)> isCityConnectedToCapital;
        std::function<bool(const view::ForeignCityView&)> isCityInResistance;
        std::function<bool(const view::ForeignCityView&)> isCityPuppet;
        std::function<bool(const view::ForeignCityView&)> isCityBeingRazed;
        std::function<bool(const view::ForeignCityView&)> isCityWeLoveTheKingDayActive;
        std::function<bool(const view::ForeignCityView&, const logic::civilization::Civilization&)>
            cityCivKnows;
        std::function<std::shared_ptr<view::DiplomacyManagerView>(
            const view::ForeignCityView&, const logic::civilization::Civilization&)>
            getCityDiplomacyManagerWith;
        std::function<view::CityView*(const view::ForeignCityView&)> tryGetCityView;
        std::function<view::TileView*(const view::ForeignCityView&)> getCityCenterTile;
        std::function<bool(const view::ForeignCityView&, const logic::civilization::Civilization&)>
            isCityKnownTo;
        std::function<bool(const view::ForeignCityView&)> isCityEspionageEnabled;
        std::function<bool(const view::ForeignCityView&, const logic::civilization::Civilization&)>
            spyIsSetUpAtCity;
        std::function<bool(const view::ForeignCityView&)> isCityReligionEnabled;
        std::function<view::CivView*(const view::ForeignCityView&)> getCityGameViewCivView;
        std::function<gdx::Color(const view::ForeignCityView&)> getCityCivInnerColor;
        std::function<gdx::Color(const view::ForeignCityView&)> getCityNationOuterColor;
        std::function<bool(const view::ForeignCityView&, const view::ForeignCityView&)>
            foreignCitiesEqual;

        // --- CityView & CityConstructionsView ---
        std::function<gdx::Color(const view::CityView&)> getCityViewCivInnerColor;
        std::function<int(const view::CityView&)> getCityViewFoodStored;
        std::function<int(const view::CityView&)> getCityViewFoodToNextPopulation;
        std::function<int(const view::CityView&)> getCityViewFoodForNextTurn;
        std::function<bool(const view::CityView&)> isCityViewGrowing;
        std::function<bool(const view::CityView&)> isCityViewStarving;
        std::function<std::optional<int>(const view::CityView&)> getCityViewNumTurnsToNewPopulation;
        std::function<std::optional<int>(const view::CityView&)> getCityViewNumTurnsToStarvation;
        std::function<models::stats::Stats(const view::CityView&)> getCityViewCurrentCityStats;
        std::function<int(const view::CityView&, const models::ruleset::INonPerpetualConstruction&)>
            getCityViewConstructionProductionCost;
        std::function<view::CityConstructionsView*(const view::CityView&)> getCityViewConstructions;
        std::function<std::string(const view::CityConstructionsView&)> getConstructionsCurrentName;
        std::function<const models::ruleset::IConstruction*(
            const view::CityConstructionsView&, const std::string&)>
            getConstructionsConstruction;
        std::function<int(const view::CityConstructionsView&, const std::string&)>
            getConstructionsWorkDone;
        std::function<int(const view::CityConstructionsView&, const std::string&)>
            getConstructionsTurnsToConstruction;

        // --- TileView & ForeignMapUnitView (fall back to TileLayer::RuntimeHooks when unset) ---
        std::function<std::vector<view::ForeignMapUnitView*>(const view::TileView&)>
            getTileVisibleUnits;
        std::function<view::ForeignMapUnitView*(const view::TileView&)> getTileCivilianUnit;
        std::function<view::ForeignMapUnitView*(const view::TileView&)> getTileMilitaryUnit;
        std::function<logic::map::HexCoord(const view::TileView&)> getTilePosition;
        std::function<bool(const view::TileView&, const view::TileView&)> tileViewsEqual;
        std::function<bool(const view::ForeignMapUnitView&)> isUnitAirUnit;
        std::function<bool(const view::ForeignMapUnitView&)> unitHasMovement;
        std::function<view::TileView*(const view::ForeignMapUnitView&)> getUnitTile;

        // --- UnitTable, WorldScreen, Screens & Popups ---
        std::function<view::ForeignMapUnitView*(
            const ui::screens::worldscreen::unit::UnitTable&)>
            getUnitTableSelectedUnit;
        std::function<view::ForeignCityView*(const ui::screens::worldscreen::unit::UnitTable&)>
            getUnitTableSelectedCity;
        std::function<bool(const ui::screens::worldscreen::unit::UnitTable&)>
            hasUnitTableSelectedSpy;
        std::function<void(ui::screens::worldscreen::unit::UnitTable&, view::ForeignCityView&)>
            unitTableCitySelected;
        std::function<void(ui::screens::worldscreen::WorldScreen&, models::TutorialTrigger)>
            displayWorldScreenTutorial;
        std::function<void(ui::screens::worldscreen::WorldScreen&)>
            updateWorldScreenNextTurnButton;
        std::function<std::shared_ptr<ui::screens::basescreen::BaseScreen>(view::CityView&)>
            createCityScreen;
        std::function<std::shared_ptr<ui::screens::basescreen::BaseScreen>(
            view::CivView*, view::ForeignCivView&)>
            createDiplomacyScreen;
        std::function<void(ui::screens::worldscreen::WorldScreen& worldScreen,
                           view::ForeignCityView& city,
                           std::shared_ptr<gdx::Actor> cityTableForPopup,
                           bool isReligionEnabled,
                           view::CityView* espionageCityView,
                           std::function<void()> openDiplomacyAction,
                           std::function<void()> openCityViewAction,
                           std::function<void()> onCloseAction)>
            openForeignCityInfoPopup;
        std::function<const models::skins::SkinStrings*()> getBaseScreenSkinStrings;
        std::function<void(gdx::Actor&, std::function<void()>)> attachOnClick;
        std::function<void(gdx::Actor&, std::function<void()>)> attachOnRightClick;
    };

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

    /** Companion color constants mirroring `CityButton.ColorConstruction` and `CityButton.ColorGrowth`. */
    static const gdx::Color ColorConstruction;
    static const gdx::Color ColorGrowth;

    /** SIOF-safe accessors for the companion colors. */
    static const gdx::Color& colorConstruction();
    static const gdx::Color& colorGrowth();

    /** Mirrors `val foreignCityView: ForeignCityView`. */
    view::ForeignCityView& foreignCityView;

    /** Mirrors `val viewingPlayer = foreignCityView.getViewingCiv()`. */
    logic::civilization::Civilization* viewingPlayer = nullptr;

    CityButton(view::ForeignCityView& foreignCityViewRef, TileGroup& tileGroupRef);
    ~CityButton() override = default;

    void update(bool isCityViewable);

    void moveButtonDown();
    void moveButtonUp();

    bool isButtonMoved() const noexcept { return isButtonMoved_; }
    std::shared_ptr<CityTable> getCityTable() const noexcept { return cityTable_; }

    // For debugging purposes
    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;

    void act(float delta) override;

private:
    enum class HiddenUnitMarkerPosition {
        Left = 0,
        Center = 1,
        Right = 2
    };

    bool belongsToViewingCiv() const;
    std::int64_t getUpdateKey(bool isCityViewable) const;
    void rebuild(bool isCityViewable);
    void updateHiddenUnitMarkers(bool isCityViewable);
    void insertHiddenUnitMarker(HiddenUnitMarkerPosition pos);
    void setButtonActions();
    void moveButtonUpIfDeselected();
    void foreignCityInfoPopup();

    TileGroup& tileGroup_;
    std::shared_ptr<CityTable> cityTable_;
    std::vector<std::shared_ptr<gdx::Actor>> listOfHiddenUnitMarkers_;
    bool isButtonMoved_ = false;
    bool isViewable_ = true;

    /** Hash of everything the button's tables are built from. If unchanged, the (expensive) rebuild is skipped. */
    std::optional<std::int64_t> lastUpdateKey_ = std::nullopt;
};

// Shared internal helpers used across the citybutton translation units.
namespace detail {

gdx::Color resolveCityCivInnerColor(const CityButton::RuntimeHooks& hooks,
                                    const view::ForeignCityView& city);
gdx::Color resolveCityNationOuterColor(const CityButton::RuntimeHooks& hooks,
                                       const view::ForeignCityView& city);
gdx::Color resolveCityViewCivInnerColor(const CityButton::RuntimeHooks& hooks,
                                        const view::CityView& city);
const models::skins::SkinStrings& resolveSkinStrings(const CityButton::RuntimeHooks& hooks);
const logic::civilization::Civilization* resolveSelectedPlayerOrNull(
    const logic::civilization::Civilization* fallback = nullptr);

} // namespace detail

} // namespace unciv::ui::components::tilegroups::citybutton
