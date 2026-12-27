#include "unciv/ui/components/tilegroups/citybutton/CityButton.hpp"

#include "gdx/Input.hpp"
#include "gdx/Math.hpp"
#include "unciv/GUI.hpp"
#include "unciv/models/ruleset/PerpetualConstruction.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/tilegroups/TileGroup.hpp"
#include "unciv/ui/components/tilegroups/UpdateKey.hpp"
#include "unciv/ui/components/tilegroups/citybutton/AirUnitTable.hpp"
#include "unciv/ui/components/tilegroups/citybutton/CityTable.hpp"
#include "unciv/ui/components/tilegroups/citybutton/DefenceTable.hpp"
#include "unciv/ui/components/tilegroups/citybutton/InfluenceTable.hpp"
#include "unciv/ui/components/tilegroups/citybutton/StatusTable.hpp"
#include "unciv/ui/components/tilegroups/layers/TileLayer.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/utils/DebugUtils.hpp"

#include <mutex>
#include <utility>

namespace unciv::ui::components::tilegroups::citybutton {

namespace {

std::mutex& cityButtonHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

CityButton::RuntimeHooks& cityButtonHooksSlot() {
    static CityButton::RuntimeHooks hooks;
    return hooks;
}

/**
 * Mirrors LibGDX `Interpolation.SwingOut(1.5f)` (`Interpolation.swingOut`):
 * `a--; return a * a * ((scale + 1) * a + scale) + 1;`.
 */
gdx::Interpolation swingOutInterpolation() {
    return gdx::Interpolation{[](float a) -> float {
        constexpr float scale = 1.5f;
        const float t = a - 1.0f;
        return t * t * ((scale + 1.0f) * t + scale) + 1.0f;
    }};
}

/**
 * `gdx::Action` mirroring LibGDX `Actions.moveTo(x, y, duration, interpolation)`.
 */
class InterpolatedMoveToAction final : public gdx::Action {
public:
    InterpolatedMoveToAction(float endX, float endY, float duration, gdx::Interpolation interpolation)
        : endX_(endX),
          endY_(endY),
          duration_(duration),
          interpolation_(std::move(interpolation)) {}

    bool act(float delta) override {
        if (actor_ == nullptr) {
            return true;
        }
        if (!began_) {
            startX_ = actor_->getX();
            startY_ = actor_->getY();
            began_ = true;
        }
        elapsed_ += delta;
        const bool complete = (duration_ <= 0.0f || elapsed_ >= duration_);
        const float percent = complete ? 1.0f : interpolation_.apply(elapsed_ / duration_);
        actor_->setPosition(startX_ + (endX_ - startX_) * percent,
                            startY_ + (endY_ - startY_) * percent);
        return complete;
    }

private:
    float startX_ = 0.0f;
    float startY_ = 0.0f;
    float endX_ = 0.0f;
    float endY_ = 0.0f;
    float duration_ = 0.0f;
    float elapsed_ = 0.0f;
    bool began_ = false;
    gdx::Interpolation interpolation_;
};

/**
 * Button-filtered click listener used as standalone fallback when `attachOnClick` /
 * `attachOnRightClick` hooks are unset.
 */
class ButtonFilteredClickListener final : public gdx::InputListener {
public:
    ButtonFilteredClickListener(int targetButton, std::function<void()> callback)
        : targetButton_(targetButton), callback_(std::move(callback)) {}

    bool touchDown(gdx::InputEvent& ev, float x, float y, int pointer, int button) override {
        (void)ev;
        (void)x;
        (void)y;
        (void)pointer;
        if (button != targetButton_) {
            return false;
        }
        pressed_ = true;
        return true;
    }

    void touchUp(gdx::InputEvent& ev, float x, float y, int pointer, int button) override {
        (void)ev;
        (void)x;
        (void)y;
        (void)pointer;
        if (pressed_ && button == targetButton_) {
            pressed_ = false;
            if (callback_) {
                callback_();
            }
        }
    }

private:
    int targetButton_ = gdx::Input::Buttons::LEFT;
    bool pressed_ = false;
    std::function<void()> callback_;
};

std::vector<view::ForeignMapUnitView*> resolveTileVisibleUnits(
    const CityButton::RuntimeHooks& hooks,
    const view::TileView& tileView) {
    if (hooks.getTileVisibleUnits) {
        return hooks.getTileVisibleUnits(tileView);
    }
    const auto layerHooks = layers::TileLayer::getRuntimeHooks();
    if (layerHooks.getTileViewVisibleUnits) {
        return layerHooks.getTileViewVisibleUnits(tileView);
    }
    return {};
}

view::ForeignMapUnitView* resolveTileCivilianUnit(const CityButton::RuntimeHooks& hooks,
                                                  const view::TileView& tileView) {
    if (hooks.getTileCivilianUnit) {
        return hooks.getTileCivilianUnit(tileView);
    }
    const auto layerHooks = layers::TileLayer::getRuntimeHooks();
    if (layerHooks.getTileViewCivilianUnit) {
        return layerHooks.getTileViewCivilianUnit(tileView);
    }
    return nullptr;
}

view::ForeignMapUnitView* resolveTileMilitaryUnit(const CityButton::RuntimeHooks& hooks,
                                                  const view::TileView& tileView) {
    if (hooks.getTileMilitaryUnit) {
        return hooks.getTileMilitaryUnit(tileView);
    }
    const auto layerHooks = layers::TileLayer::getRuntimeHooks();
    if (layerHooks.getTileViewMilitaryUnit) {
        return layerHooks.getTileViewMilitaryUnit(tileView);
    }
    return nullptr;
}

logic::map::HexCoord resolveTilePosition(const CityButton::RuntimeHooks& hooks,
                                         const view::TileView& tileView) {
    if (hooks.getTilePosition) {
        return hooks.getTilePosition(tileView);
    }
    const auto layerHooks = layers::TileLayer::getRuntimeHooks();
    if (layerHooks.getTileViewPosition) {
        return layerHooks.getTileViewPosition(tileView);
    }
    return logic::map::HexCoord::Zero;
}

bool resolveTileViewsEqual(const CityButton::RuntimeHooks& hooks,
                           const view::TileView* lhs,
                           const view::TileView* rhs) {
    if (lhs == rhs) {
        return true;
    }
    if (lhs == nullptr || rhs == nullptr) {
        return false;
    }
    if (hooks.tileViewsEqual) {
        return hooks.tileViewsEqual(*lhs, *rhs);
    }
    const auto layerHooks = layers::TileLayer::getRuntimeHooks();
    if (layerHooks.tileViewsEqual) {
        return layerHooks.tileViewsEqual(*lhs, *rhs);
    }
    if (hooks.getTilePosition || layerHooks.getTileViewPosition) {
        return resolveTilePosition(hooks, *lhs) == resolveTilePosition(hooks, *rhs);
    }
    return false;
}

bool resolveIsUnitAirUnit(const CityButton::RuntimeHooks& hooks,
                          const view::ForeignMapUnitView& unit) {
    if (hooks.isUnitAirUnit) {
        return hooks.isUnitAirUnit(unit);
    }
    const auto layerHooks = layers::TileLayer::getRuntimeHooks();
    if (layerHooks.isUnitAirUnit) {
        return layerHooks.isUnitAirUnit(unit);
    }
    return false;
}

bool resolveUnitHasMovement(const CityButton::RuntimeHooks& hooks,
                            const view::ForeignMapUnitView& unit) {
    if (hooks.unitHasMovement) {
        return hooks.unitHasMovement(unit);
    }
    const auto layerHooks = layers::TileLayer::getRuntimeHooks();
    if (layerHooks.unitHasMovement) {
        return layerHooks.unitHasMovement(unit);
    }
    return true;
}

view::TileView* resolveUnitTile(const CityButton::RuntimeHooks& hooks,
                                const view::ForeignMapUnitView& unit) {
    if (hooks.getUnitTile) {
        return hooks.getUnitTile(unit);
    }
    const auto layerHooks = layers::TileLayer::getRuntimeHooks();
    if (layerHooks.getUnitTile) {
        return layerHooks.getUnitTile(unit);
    }
    return nullptr;
}

bool resolveForeignCitiesEqual(const CityButton::RuntimeHooks& hooks,
                               const view::ForeignCityView* lhs,
                               const view::ForeignCityView* rhs) {
    if (lhs == rhs) {
        return true;
    }
    if (lhs == nullptr || rhs == nullptr) {
        return false;
    }
    if (hooks.foreignCitiesEqual) {
        return hooks.foreignCitiesEqual(*lhs, *rhs);
    }
    return false;
}

} // namespace

// ============================================================================
// Shared internal helpers (detail namespace)
// ============================================================================

namespace detail {

gdx::Color resolveCityCivInnerColor(const CityButton::RuntimeHooks& hooks,
                                    const view::ForeignCityView& city) {
    if (hooks.getCityCivInnerColor) {
        return hooks.getCityCivInnerColor(city);
    }
    if (hooks.getCityOwningCiv) {
        if (const view::ForeignCivView* owningCiv = hooks.getCityOwningCiv(city)) {
            return owningCiv->getInnerColor().cpy();
        }
    }
    return gdx::Color::WHITE.cpy();
}

gdx::Color resolveCityNationOuterColor(const CityButton::RuntimeHooks& hooks,
                                       const view::ForeignCityView& city) {
    if (hooks.getCityNationOuterColor) {
        return hooks.getCityNationOuterColor(city);
    }
    if (hooks.getCityOwningCiv) {
        if (const view::ForeignCivView* owningCiv = hooks.getCityOwningCiv(city)) {
            return owningCiv->getOuterColor().cpy();
        }
    }
    return images::ImageGetter::charcoal().cpy();
}

gdx::Color resolveCityViewCivInnerColor(const CityButton::RuntimeHooks& hooks,
                                        const view::CityView& city) {
    if (hooks.getCityViewCivInnerColor) {
        return hooks.getCityViewCivInnerColor(city);
    }
    return gdx::Color::WHITE.cpy();
}

const models::skins::SkinStrings& resolveSkinStrings(const CityButton::RuntimeHooks& hooks) {
    if (hooks.getBaseScreenSkinStrings) {
        if (const auto* skinStrings = hooks.getBaseScreenSkinStrings()) {
            return *skinStrings;
        }
    }
    static const models::skins::SkinStrings fallbackSkinStrings;
    return fallbackSkinStrings;
}

const logic::civilization::Civilization* resolveSelectedPlayerOrNull(
    const logic::civilization::Civilization* fallback) {
    if (GUI::isWorldLoaded()) {
        try {
            return &GUI::getSelectedPlayer();
        } catch (...) {
            // Fall through to fallback when world screen hooks are not wired yet.
        }
    }
    return fallback;
}

} // namespace detail

// ============================================================================
// CityButton static colors & RuntimeHooks
// ============================================================================

const gdx::Color CityButton::ColorConstruction = gdx::Color::valueOf("#C48C3E");
const gdx::Color CityButton::ColorGrowth = gdx::Color::valueOf("#82E14E");

const gdx::Color& CityButton::colorConstruction() {
    static const gdx::Color kColor = gdx::Color::valueOf("#C48C3E");
    return kColor;
}

const gdx::Color& CityButton::colorGrowth() {
    static const gdx::Color kColor = gdx::Color::valueOf("#82E14E");
    return kColor;
}

void CityButton::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(cityButtonHooksMutex());
    cityButtonHooksSlot() = std::move(hooks);
}

CityButton::RuntimeHooks CityButton::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(cityButtonHooksMutex());
    return cityButtonHooksSlot();
}

void CityButton::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(cityButtonHooksMutex());
    cityButtonHooksSlot() = RuntimeHooks{};
}

// ============================================================================
// CityButton
// ============================================================================

CityButton::CityButton(view::ForeignCityView& foreignCityViewRef, TileGroup& tileGroupRef)
    : foreignCityView(foreignCityViewRef), tileGroup_(tileGroupRef) {
    setTouchable(gdx::Touchable::disabled); // setButtonActions will override this
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getCityViewingCiv) {
        viewingPlayer = hooks.getCityViewingCiv(foreignCityView);
    }
}

bool CityButton::belongsToViewingCiv() const {
    const RuntimeHooks hooks = getRuntimeHooks();
    return hooks.isCityOwnedByViewer ? hooks.isCityOwnedByViewer(foreignCityView) : false;
}

std::int64_t CityButton::getUpdateKey(bool isCityViewable) const {
    const RuntimeHooks hooks = getRuntimeHooks();
    const logic::civilization::Civilization* selectedCiv =
        detail::resolveSelectedPlayerOrNull(viewingPlayer);

    const std::string selectedCivName = selectedCiv != nullptr ? selectedCiv->civName : std::string{};
    const std::string viewingPlayerName =
        viewingPlayer != nullptr ? viewingPlayer->civName : std::string{};

    const std::string cityName = hooks.getCityName ? hooks.getCityName(foreignCityView) : std::string{};
    const view::ForeignCivView* owningCiv =
        hooks.getCityOwningCiv ? hooks.getCityOwningCiv(foreignCityView) : nullptr;
    const std::string owningCivName = owningCiv != nullptr ? owningCiv->civName() : std::string{};
    const int popCount =
        hooks.getCityPopulationCount ? hooks.getCityPopulationCount(foreignCityView) : 0;
    const bool isCap = hooks.isCityCapital ? hooks.isCityCapital(foreignCityView) : false;
    const int health = hooks.getCityHealth ? hooks.getCityHealth(foreignCityView) : 0;
    const int maxHealth = hooks.getCityMaxHealth ? hooks.getCityMaxHealth(foreignCityView) : 0;
    const int defStrength =
        hooks.getCityDefendingStrength ? hooks.getCityDefendingStrength(foreignCityView) : 0;
    const bool atWar = (selectedCiv != nullptr && hooks.isCityAtWarWith)
                           ? hooks.isCityAtWarWith(foreignCityView, *selectedCiv)
                           : false;
    const models::Religion* majorityReligion =
        hooks.getCityMajorityReligion ? hooks.getCityMajorityReligion(foreignCityView) : nullptr;
    const std::optional<std::string> religionIconName =
        majorityReligion != nullptr ? std::optional<std::string>(majorityReligion->getIconName())
                                    : std::nullopt;

    // StatusTable inputs
    const bool blockaded = hooks.isCityBlockaded ? hooks.isCityBlockaded(foreignCityView) : false;
    const bool connected =
        hooks.isCityConnectedToCapital ? hooks.isCityConnectedToCapital(foreignCityView) : false;
    const bool inResistance =
        hooks.isCityInResistance ? hooks.isCityInResistance(foreignCityView) : false;
    const bool puppet = hooks.isCityPuppet ? hooks.isCityPuppet(foreignCityView) : false;
    const bool beingRazed =
        hooks.isCityBeingRazed ? hooks.isCityBeingRazed(foreignCityView) : false;
    const bool wltkd = hooks.isCityWeLoveTheKingDayActive
                           ? hooks.isCityWeLoveTheKingDayActive(foreignCityView)
                           : false;

    std::int64_t key = 1LL;
    key = mix(key, isCityViewable);
    key = mix(key, selectedCivName);
    key = mix(key, viewingPlayerName);
    // Common to all tables
    key = mix(key, cityName);
    key = mix(key, owningCivName);
    key = mix(key, popCount);
    key = mix(key, isCap);
    key = mix(key, health);
    key = mix(key, maxHealth);
    key = mix(key, defStrength);
    key = mix(key, atWar);
    key = mix(key, religionIconName);
    // StatusTable
    key = mix(key, blockaded);
    key = mix(key, connected);
    key = mix(key, inResistance);
    key = mix(key, puppet);
    key = mix(key, beingRazed);
    key = mix(key, wltkd);

    if (isCityViewable) {
        int airUnitCount = 0;
        if (const view::TileView* tileView = tileGroup_.tileView()) {
            const auto visibleUnits = resolveTileVisibleUnits(hooks, *tileView);
            for (const view::ForeignMapUnitView* unit : visibleUnits) {
                if (unit != nullptr && resolveIsUnitAirUnit(hooks, *unit)) {
                    ++airUnitCount;
                }
            }
        }
        key = mix(key, airUnitCount);
    }

    // InfluenceTable
    const bool isCS = hooks.isCityState ? hooks.isCityState(foreignCityView) : false;
    if (isCS && selectedCiv != nullptr && hooks.cityCivKnows &&
        hooks.cityCivKnows(foreignCityView, *selectedCiv) && hooks.getCityDiplomacyManagerWith) {
        if (auto diplomacyManager = hooks.getCityDiplomacyManagerWith(foreignCityView, *selectedCiv)) {
            key = mix(key, diplomacyManager->getInfluence());
            key = mix(key, diplomacyManager->relationshipLevel());
        }
    }

    // Growth and construction bars - only for cities we're allowed to see inside
    const view::CityView* detailedCityView =
        hooks.tryGetCityView ? hooks.tryGetCityView(foreignCityView) : nullptr;
    key = mix(key, detailedCityView != nullptr);
    if (detailedCityView != nullptr) {
        const int foodStored =
            hooks.getCityViewFoodStored ? hooks.getCityViewFoodStored(*detailedCityView) : 0;
        const int foodToNextPop = hooks.getCityViewFoodToNextPopulation
                                      ? hooks.getCityViewFoodToNextPopulation(*detailedCityView)
                                      : 0;
        const int foodForNextTurn = hooks.getCityViewFoodForNextTurn
                                        ? hooks.getCityViewFoodForNextTurn(*detailedCityView)
                                        : 0;
        key = mix(key, foodStored);
        key = mix(key, foodToNextPop);
        key = mix(key, foodForNextTurn);

        const view::CityConstructionsView* constructions =
            hooks.getCityViewConstructions ? hooks.getCityViewConstructions(*detailedCityView)
                                           : nullptr;
        const std::string currentName =
            (constructions != nullptr && hooks.getConstructionsCurrentName)
                ? hooks.getConstructionsCurrentName(*constructions) // Once: queue can change between reads
                : std::string{};
        key = mix(key, currentName);

        const models::ruleset::IConstruction* construction =
            (constructions != nullptr && hooks.getConstructionsConstruction)
                ? hooks.getConstructionsConstruction(*constructions, currentName)
                : nullptr;
        if (const auto* nonPerpetual =
                dynamic_cast<const models::ruleset::INonPerpetualConstruction*>(construction)) {
            const int workDone =
                (constructions != nullptr && hooks.getConstructionsWorkDone)
                    ? hooks.getConstructionsWorkDone(*constructions, nonPerpetual->name)
                    : 0;
            const int productionCost =
                hooks.getCityViewConstructionProductionCost
                    ? hooks.getCityViewConstructionProductionCost(*detailedCityView, *nonPerpetual)
                    : 0;
            const float production =
                hooks.getCityViewCurrentCityStats
                    ? hooks.getCityViewCurrentCityStats(*detailedCityView).production
                    : 0.0f;
            key = mix(key, workDone);
            key = mix(key, productionCost);
            key = mix(key, production);
        }
    }
    return key;
}

void CityButton::update(bool isCityViewable) {
    isViewable_ = isCityViewable;

    moveButtonUpIfDeselected();

    const std::int64_t key = getUpdateKey(isCityViewable);
    if (!lastUpdateKey_.has_value() || *lastUpdateKey_ != key) {
        lastUpdateKey_ = key;
        rebuild(isCityViewable);
    }

    // Depends on the neighbors' units, which our key doesn't cover - cheap, so always done
    updateHiddenUnitMarkers(isCityViewable);
}

void CityButton::rebuild(bool isCityViewable) {
    const RuntimeHooks hooks = getRuntimeHooks();
    logic::civilization::Civilization* selectedPlayer =
        hooks.getCityViewingCiv ? hooks.getCityViewingCiv(foreignCityView) : viewingPlayer;
    static const logic::civilization::Civilization kEmptyCiv;
    const logic::civilization::Civilization& selectedCivRef =
        selectedPlayer != nullptr ? *selectedPlayer : kEmptyCiv;

    clearChildren();
    clearListeners();
    setButtonActions();

    // Top-to-bottom layout

    // If any air units in the city - add number indicator
    int visibleAirUnitCount = 0;
    if (const view::TileView* tileView = tileGroup_.tileView()) {
        const auto visibleUnits = resolveTileVisibleUnits(hooks, *tileView);
        for (const view::ForeignMapUnitView* unit : visibleUnits) {
            if (unit != nullptr && resolveIsUnitAirUnit(hooks, *unit)) {
                ++visibleAirUnitCount;
            }
        }
    }
    if (isCityViewable && visibleAirUnitCount > 0) {
        add(std::make_shared<AirUnitTable>(foreignCityView, visibleAirUnitCount))
            .padBottom(5.0f)
            .row();
    }

    // Add City strength table
    add(std::make_shared<DefenceTable>(foreignCityView, selectedCivRef)).row();

    // Add City main table: pop, name, religion, construction, nation icon
    cityTable_ = std::make_shared<CityTable>(foreignCityView);
    add(cityTable_).row();

    // If city state - add influence bar
    const bool isCS = hooks.isCityState ? hooks.isCityState(foreignCityView) : false;
    if (isCS && selectedPlayer != nullptr && hooks.cityCivKnows &&
        hooks.cityCivKnows(foreignCityView, *selectedPlayer) && hooks.getCityDiplomacyManagerWith) {
        if (auto diplomacyManager =
                hooks.getCityDiplomacyManagerWith(foreignCityView, *selectedPlayer)) {
            add(std::make_shared<InfluenceTable>(
                    diplomacyManager->getInfluence(), diplomacyManager->relationshipLevel()))
                .padTop(1.0f)
                .row();
        }
    }

    // Add statuses: connection, resistance, puppet, raze, WLTKD
    add(std::make_shared<StatusTable>(foreignCityView)).padTop(3.0f);

    pack();

    // If city damaged - add health bar
    // As in Civ V, a known city shows its damage whether or not it is in sight
    const int health = hooks.getCityHealth ? hooks.getCityHealth(foreignCityView) : 0;
    const int maxHealth = hooks.getCityMaxHealth ? hooks.getCityMaxHealth(foreignCityView) : 0;
    if (static_cast<float>(health) < static_cast<float>(maxHealth) && maxHealth > 0) {
        auto healthBar = images::ImageGetter::getHealthBar(
            static_cast<float>(health), static_cast<float>(maxHealth), 100.0f, 3.0f);
        addActor(healthBar);
        extensions::center(*healthBar, *this);
        healthBar->setY(cityTable_->getY() + cityTable_->getHeight() - healthBar->getHeight() - 1.0f);
    }

    setOrigin(gdx::Align::center);
    extensions::centerX(*this, tileGroup_);
}

void CityButton::updateHiddenUnitMarkers(bool isCityViewable) {
    // Remove obsolete markers
    if (cityTable_) {
        for (const auto& marker : listOfHiddenUnitMarkers_) {
            cityTable_->removeActor(marker.get());
        }
    }
    listOfHiddenUnitMarkers_.clear();

    if (!isCityViewable || !cityTable_) {
        return;
    }

    const RuntimeHooks hooks = getRuntimeHooks();
    const view::TileView* ownTileView = tileGroup_.tileView();
    if (ownTileView == nullptr) {
        return;
    }

    // Detect civilian in the city center
    if (!isButtonMoved_ && resolveTileCivilianUnit(hooks, *ownTileView) != nullptr) {
        insertHiddenUnitMarker(HiddenUnitMarkerPosition::Center);
    }

    const logic::map::HexCoord ownPos = resolveTilePosition(hooks, *ownTileView);
    for (const view::TileView* neighbor : tileGroup_.neighbors()) {
        if (neighbor == nullptr) {
            continue;
        }
        const logic::map::HexCoord direction = ownPos.minus(resolveTilePosition(hooks, *neighbor));

        if (isButtonMoved_) {
            // Detect civilian left-below the city
            if (resolveTileCivilianUnit(hooks, *neighbor) != nullptr &&
                direction.x == 0 && direction.eq(0, 1)) {
                insertHiddenUnitMarker(HiddenUnitMarkerPosition::Left);
            }
            // Detect military under the city
            else if (resolveTileMilitaryUnit(hooks, *neighbor) != nullptr && direction.eq(1, 1)) {
                insertHiddenUnitMarker(HiddenUnitMarkerPosition::Center);
            }
            // Detect civilian right-below the city
            else if (resolveTileCivilianUnit(hooks, *neighbor) != nullptr && direction.eq(1, 0)) {
                insertHiddenUnitMarker(HiddenUnitMarkerPosition::Right);
            }
        } else if (resolveTileMilitaryUnit(hooks, *neighbor) != nullptr) {
            // Detect military left from the city
            if (direction.eq(0, 1)) {
                insertHiddenUnitMarker(HiddenUnitMarkerPosition::Left);
            }
            // Detect military right from the city
            else if (direction.eq(1, 0)) {
                insertHiddenUnitMarker(HiddenUnitMarkerPosition::Right);
            }
        }
    }
}

void CityButton::insertHiddenUnitMarker(HiddenUnitMarkerPosition pos) {
    if (!cityTable_) {
        return;
    }
    const RuntimeHooks hooks = getRuntimeHooks();

    // Center of the city button +/- size of 1.5 tiles
    const float positionX =
        cityTable_->getWidth() / 2.0f + static_cast<float>(static_cast<int>(pos) - 1) * 60.0f;

    auto indicator = images::ImageGetter::getTriangle();
    indicator->setColor(detail::resolveCityCivInnerColor(hooks, foreignCityView));
    indicator->setSize(12.0f, 8.0f);
    indicator->setOrigin(gdx::Align::center);
    if (!isButtonMoved_) {
        indicator->setRotation(180.0f);
        indicator->setPosition(positionX - indicator->getWidth() / 2.0f, -indicator->getHeight());
    } else {
        // Height compensation because of asymmetrical icon
        indicator->setPosition(positionX - indicator->getWidth() / 2.0f, -indicator->getHeight());
    }
    cityTable_->addActor(indicator);
    listOfHiddenUnitMarkers_.push_back(std::move(indicator));
}

void CityButton::setButtonActions() {
    // So you can click anywhere on the button to go to the city
    setTouchable(gdx::Touchable::childrenOnly);

    const auto enterCityOrInfoPopup = [this]() {
        const RuntimeHooks hooks = getRuntimeHooks();

        // Second tap on the button will go to the city screen
        // if this city belongs to you and you are not iterating through the air units
        view::CityView* cityView =
            hooks.tryGetCityView ? hooks.tryGetCityView(foreignCityView) : nullptr;

        view::ForeignMapUnitView* selectedUnit = nullptr;
        if (GUI::isWorldLoaded() && hooks.getUnitTableSelectedUnit) {
            try {
                selectedUnit = hooks.getUnitTableSelectedUnit(GUI::getUnitTable());
            } catch (...) {
                selectedUnit = nullptr;
            }
        }

        const view::TileView* centerTile =
            hooks.getCityCenterTile ? hooks.getCityCenterTile(foreignCityView) : nullptr;
        const bool isIteratingAirUnits =
            selectedUnit != nullptr && resolveIsUnitAirUnit(hooks, *selectedUnit) &&
            resolveTileViewsEqual(hooks, resolveUnitTile(hooks, *selectedUnit), centerTile);

        // Foreign cities with a spy should offer both diplomacy and inspection.
        const bool isSpectator = viewingPlayer != nullptr && viewingPlayer->isSpectator;
        const bool openCityDirectly =
            belongsToViewingCiv() || isSpectator || utils::DebugUtils::VISIBLE_MAP;
        if (cityView != nullptr && !isIteratingAirUnits && openCityDirectly) {
            if (hooks.createCityScreen) {
                GUI::pushScreen([createFn = hooks.createCityScreen, cityView]() {
                    return createFn(*cityView);
                });
            }
        } else if (viewingPlayer != nullptr && hooks.isCityKnownTo &&
                   hooks.isCityKnownTo(foreignCityView, *viewingPlayer)) {
            foreignCityInfoPopup();
        }
    };

    const auto onLeftClick = [this, enterCityOrInfoPopup]() {
        // Clicking swings the button a little down to allow selection of units there.
        // This also allows to target selected units to move to the city tile from elsewhere.
        if (isButtonMoved_) {
            enterCityOrInfoPopup();
        } else {
            moveButtonDown();
            const RuntimeHooks hooks = getRuntimeHooks();
            if (GUI::isWorldLoaded()) {
                try {
                    auto& unitTable = GUI::getUnitTable();
                    view::ForeignMapUnitView* selectedUnit =
                        hooks.getUnitTableSelectedUnit
                            ? hooks.getUnitTableSelectedUnit(unitTable)
                            : nullptr;
                    if ((selectedUnit == nullptr || !resolveUnitHasMovement(hooks, *selectedUnit)) &&
                        belongsToViewingCiv()) {
                        if (hooks.unitTableCitySelected) {
                            hooks.unitTableCitySelected(unitTable, foreignCityView);
                        }
                    }
                } catch (...) {
                    // Ignore if UnitTable is unavailable in standalone contexts.
                }
            }
        }
    };

    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.attachOnClick) {
        hooks.attachOnClick(*this, onLeftClick);
    } else {
        addListener(std::make_shared<ButtonFilteredClickListener>(
            gdx::Input::Buttons::LEFT, onLeftClick));
    }

    if (hooks.attachOnRightClick) {
        hooks.attachOnRightClick(*this, enterCityOrInfoPopup);
    } else {
        addListener(std::make_shared<ButtonFilteredClickListener>(
            gdx::Input::Buttons::RIGHT, enterCityOrInfoPopup));
    }
}

void CityButton::moveButtonUpIfDeselected() {
    if (!GUI::isWorldLoaded()) {
        return;
    }
    const RuntimeHooks hooks = getRuntimeHooks();
    try {
        const auto& unitTable = GUI::getUnitTable();
        const view::ForeignCityView* selectedCity =
            hooks.getUnitTableSelectedCity ? hooks.getUnitTableSelectedCity(unitTable) : nullptr;
        const view::ForeignMapUnitView* selectedUnit =
            hooks.getUnitTableSelectedUnit ? hooks.getUnitTableSelectedUnit(unitTable) : nullptr;
        const bool hasSelectedSpy =
            hooks.hasUnitTableSelectedSpy ? hooks.hasUnitTableSelectedSpy(unitTable) : false;

        const view::TileView* unitTile =
            selectedUnit != nullptr ? resolveUnitTile(hooks, *selectedUnit) : nullptr;
        const view::TileView* centerTile =
            hooks.getCityCenterTile ? hooks.getCityCenterTile(foreignCityView) : nullptr;

        // When deselected, move city button to its original position
        if (!resolveForeignCitiesEqual(hooks, selectedCity, &foreignCityView) &&
            !resolveTileViewsEqual(hooks, unitTile, centerTile) && !hasSelectedSpy) {
            moveButtonUp();
        }
    } catch (...) {
        // Ignore if UnitTable is not wired yet.
    }
}

void CityButton::moveButtonDown() {
    if (isButtonMoved_) {
        return;
    }
    auto moveButtonAction = gdx::Actions::sequence({
        std::make_shared<InterpolatedMoveToAction>(
            tileGroup_.getX(), tileGroup_.getY() - getHeight(), 0.4f, swingOutInterpolation()),
        gdx::Actions::run([this]() {
            isButtonMoved_ = true;
            updateHiddenUnitMarkers(isViewable_);
        })
    });
    if (gdx::Group* parentGroup = getParent()) {
        // Move the whole cityButtonLayerGroup down, so the CityButton remains clickable
        parentGroup->addAction(std::move(moveButtonAction));
    } else {
        isButtonMoved_ = true;
        updateHiddenUnitMarkers(isViewable_);
    }
}

void CityButton::moveButtonUp() {
    if (!isButtonMoved_) {
        return;
    }
    auto moveButtonAction = gdx::Actions::sequence({
        std::make_shared<InterpolatedMoveToAction>(
            tileGroup_.getX(), tileGroup_.getY(), 0.4f, gdx::Interpolation::sine),
        gdx::Actions::run([this]() {
            isButtonMoved_ = false;
            updateHiddenUnitMarkers(isViewable_);
        })
    });
    if (gdx::Group* parentGroup = getParent()) {
        parentGroup->addAction(std::move(moveButtonAction));
    } else {
        isButtonMoved_ = false;
        updateHiddenUnitMarkers(isViewable_);
    }
}

void CityButton::foreignCityInfoPopup() {
    const RuntimeHooks hooks = getRuntimeHooks();

    const auto openDiplomacy = [this, hooks]() {
        if (!hooks.createDiplomacyScreen || !hooks.getCityOwningCiv) {
            return;
        }
        view::ForeignCivView* owningCiv = hooks.getCityOwningCiv(foreignCityView);
        if (owningCiv == nullptr) {
            return;
        }
        view::CivView* gameCivView =
            hooks.getCityGameViewCivView ? hooks.getCityGameViewCivView(foreignCityView) : nullptr;
        GUI::pushScreen([createFn = hooks.createDiplomacyScreen, gameCivView, owningCiv]() {
            return createFn(gameCivView, *owningCiv);
        });
    };

    const bool espionageVisible =
        (hooks.isCityEspionageEnabled && hooks.isCityEspionageEnabled(foreignCityView)) &&
        (viewingPlayer != nullptr && hooks.spyIsSetUpAtCity &&
         hooks.spyIsSetUpAtCity(foreignCityView, *viewingPlayer));
    view::CityView* espionageCityView =
        (espionageVisible && hooks.tryGetCityView) ? hooks.tryGetCityView(foreignCityView) : nullptr;

    const bool religionEnabled =
        hooks.isCityReligionEnabled ? hooks.isCityReligionEnabled(foreignCityView) : false;

    // If there's nothing to display because no Religion and no spy - skip popup
    if (!religionEnabled && !espionageVisible) {
        openDiplomacy();
        return;
    }

    if (!GUI::isWorldLoaded() || !hooks.openForeignCityInfoPopup) {
        openDiplomacy();
        return;
    }

    auto cityTableForPopup = std::make_shared<CityTable>(foreignCityView, true);

    std::function<void()> openCityView;
    if (espionageCityView != nullptr && hooks.createCityScreen) {
        openCityView = [createFn = hooks.createCityScreen, espionageCityView]() {
            GUI::pushScreen([createFn, espionageCityView]() {
                return createFn(*espionageCityView);
            });
        };
    }

    std::function<void()> onClose = [hooks]() {
        if (GUI::isWorldLoaded() && hooks.updateWorldScreenNextTurnButton) {
            try {
                hooks.updateWorldScreenNextTurnButton(GUI::getWorldScreen());
            } catch (...) {
                // Ignore if WorldScreen is no longer active.
            }
        }
    };

    try {
        hooks.openForeignCityInfoPopup(GUI::getWorldScreen(),
                                       foreignCityView,
                                       std::move(cityTableForPopup),
                                       religionEnabled,
                                       espionageCityView,
                                       openDiplomacy,
                                       std::move(openCityView),
                                       std::move(onClose));
    } catch (...) {
        openDiplomacy();
    }
}

// For debugging purposes
void CityButton::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    gdx::Table::draw(batch, parentAlpha);
}

void CityButton::act(float delta) {
    (void)delta;
    return; // actions should only be for the CityButtonLayerGroup
}

} // namespace unciv::ui::components::tilegroups::citybutton
