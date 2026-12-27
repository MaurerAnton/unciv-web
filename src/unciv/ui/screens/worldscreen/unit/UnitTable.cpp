#include "unciv/ui/screens/worldscreen/unit/UnitTable.hpp"

#include "gdx/Gdx.hpp"
#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/models/skins/SkinStrings.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/ActorAttachments.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"
#include "unciv/ui/images/IconTextButton.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/worldscreen/unit/IdleUnitButton.hpp"
#include "unciv/view/CivView.hpp"
#include "unciv/view/ForeignMapUnitView.hpp"

#include <algorithm>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::ui::screens::worldscreen::unit {

namespace {

std::mutex& unitTableHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

UnitTable::RuntimeHooks& unitTableHooksSlot() {
    static UnitTable::RuntimeHooks hooks;
    return hooks;
}

void clearTableFully(gdx::Table& table) {
    table.clearChildren();
    table.clearActions();
    table.clearListeners();
}

/**
 * Default standalone fallback for `UnitPresenter` used until the `unit::presenter` batch
 * registers `UnitTable::RuntimeHooks::createUnitPresenter`.
 */
class DefaultUnitPresenter final : public UnitTable::IUnitPresenter {
public:
    std::optional<logic::map::HexCoord> position() const override {
        const auto unit = selectedUnit();
        if (!unit.has_value()) {
            return std::nullopt;
        }
        const auto tile = unit->getTile();
        return tile ? std::optional<logic::map::HexCoord>(tile->position()) : std::nullopt;
    }

    std::optional<view::MapUnitView> selectedUnit() const override {
        if (selectedUnits_.empty()) {
            return std::nullopt;
        }
        return selectedUnits_.front();
    }

    const std::vector<view::MapUnitView>& selectedUnits() const override { return selectedUnits_; }
    std::vector<view::MapUnitView>& selectedUnits() override { return selectedUnits_; }

    bool selectedUnitIsSwapping() const override { return selectedUnitIsSwapping_; }
    void setSelectedUnitIsSwapping(bool value) override { selectedUnitIsSwapping_ = value; }

    bool selectedUnitIsConnectingRoad() const override { return selectedUnitIsConnectingRoad_; }
    void setSelectedUnitIsConnectingRoad(bool value) override {
        selectedUnitIsConnectingRoad_ = value;
    }

    void selectUnit(const std::optional<view::MapUnitView>& unitView, bool append) override {
        if (!append) {
            selectedUnits_.clear();
        }
        if (unitView.has_value()) {
            selectedUnits_.push_back(*unitView);
            if (view::isPreparingParadrop(*unitView) || view::isPreparingAirSweep(*unitView)) {
                selectedUnits_.back().tryResetAction();
            }
        }
        selectedUnitIsSwapping_ = false;
        selectedUnitIsConnectingRoad_ = false;
    }

private:
    std::vector<view::MapUnitView> selectedUnits_;
    bool selectedUnitIsSwapping_ = false;
    bool selectedUnitIsConnectingRoad_ = false;
};

/**
 * Default standalone fallback for `CityPresenter` used until the `unit::presenter` batch
 * registers `UnitTable::RuntimeHooks::createCityPresenter`.
 */
class DefaultCityPresenter final : public UnitTable::ICityPresenter {
public:
    explicit DefaultCityPresenter(std::shared_ptr<UnitTable::IUnitPresenter> unitPresenter)
        : unitPresenter_(std::move(unitPresenter)) {}

    std::optional<logic::map::HexCoord> position() const override {
        if (!selectedCity_.has_value()) {
            return std::nullopt;
        }
        return view::location(*selectedCity_);
    }

    std::optional<view::ForeignCityView> selectedCity() const override { return selectedCity_; }

    bool selectCity(const view::ForeignCityView& city) override {
        if (unitPresenter_) {
            if (unitPresenter_->selectedUnitIsConnectingRoad() &&
                !unitPresenter_->selectedUnits().empty()) {
                const view::MapUnitView firstUnit = unitPresenter_->selectedUnits().front();
                unitPresenter_->selectUnit(firstUnit, false);
                unitPresenter_->setSelectedUnitIsConnectingRoad(true); // selectUnit resets this
            } else {
                unitPresenter_->selectUnit(std::nullopt, false);
            }
        }
        if (selectedCity_.has_value() && selectedCity_->equals(city)) {
            return false;
        }
        selectedCity_ = city;
        return true;
    }

private:
    std::shared_ptr<UnitTable::IUnitPresenter> unitPresenter_;
    std::optional<view::ForeignCityView> selectedCity_;
};

/**
 * Default standalone fallback for `SpyPresenter` used until the `unit::presenter` batch
 * registers `UnitTable::RuntimeHooks::createSpyPresenter`.
 */
class DefaultSpyPresenter final : public UnitTable::ISpyPresenter {
public:
    std::optional<logic::map::HexCoord> position() const override {
        if (!selectedSpy_.has_value()) {
            return std::nullopt;
        }
        if (const auto cityView = selectedSpy_->getCityViewOrNull()) {
            return view::location(*cityView);
        }
        return std::nullopt;
    }

    bool shouldBeShown() const override { return selectedSpy_.has_value(); }

    std::optional<view::SpyView> selectedSpy() const override { return selectedSpy_; }

    void selectSpy(const std::optional<view::SpyView>& spyView) override {
        selectedSpy_ = spyView;
    }

private:
    std::optional<view::SpyView> selectedSpy_;
};

/**
 * Default standalone fallback for `SummaryPresenter` used until the `unit::presenter` batch
 * registers `UnitTable::RuntimeHooks::createSummaryPresenter`.
 */
class DefaultSummaryPresenter final : public UnitTable::Presenter {
public:
    explicit DefaultSummaryPresenter(UnitTable& unitTable) : unitTable_(unitTable) {}

    std::optional<logic::map::HexCoord> position() const override { return std::nullopt; }

    void update() override {
        if (unitTable_.closeButton) {
            unitTable_.closeButton->setVisible(false);
        }
    }

private:
    UnitTable& unitTable_;
};

} // namespace

void UnitTable::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(unitTableHooksMutex());
    unitTableHooksSlot() = std::move(hooks);
}

UnitTable::RuntimeHooks UnitTable::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(unitTableHooksMutex());
    return unitTableHooksSlot();
}

void UnitTable::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(unitTableHooksMutex());
    unitTableHooksSlot() = RuntimeHooks{};
}

worldmap::WorldMapHolder* UnitTable::resolveMapHolder(WorldScreen& worldScreenRef) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getMapHolder) {
        if (auto* holder = hooks.getMapHolder(worldScreenRef)) {
            return holder;
        }
    }
    const auto guiHooks = GUI::getRuntimeHooks();
    if (guiHooks.getWorldScreenMapHolder) {
        return guiHooks.getWorldScreenMapHolder(worldScreenRef);
    }
    return nullptr;
}

UnitTable::UnitTable(WorldScreen& worldScreenRef)
    : worldScreen(worldScreenRef),
      unitIconHolder(std::make_shared<gdx::Table>()),
      unitNameLabel(components::extensions::toLabel("", gdx::Color::WHITE, 24)),
      unitIconNameGroup(std::make_shared<gdx::Table>()),
      promotionsTable(std::make_shared<gdx::Table>()),
      descriptionTable(std::make_shared<gdx::Table>()),
      bg_(std::make_shared<gdx::Image>(
          basescreen::BaseScreen::skinStrings.getUiBackground(
              "WorldScreen/UnitTable",
              std::string(models::skins::SkinStrings::roundedEdgeRectangleMidShape),
              components::extensions::darken(
                  basescreen::BaseScreen::skinStrings.skinConfig.baseColor, 0.5f)))) {
    unitNameLabel->setAlignment(gdx::Align::center);
    promotionsTable->defaults().padRight(5.0f);

    worldmap::WorldMapHolder* mapHolder = resolveMapHolder(worldScreen);
    prevIdleUnitButton_ = std::make_shared<IdleUnitButton>(
        *this, mapHolder, true, components::input::KeyboardBinding::PrevIdleButton);
    nextIdleUnitButton_ = std::make_shared<IdleUnitButton>(
        *this, mapHolder, false, components::input::KeyboardBinding::NextIdleButton);

    const RuntimeHooks hooks = getRuntimeHooks();
    unitPresenter_ = hooks.createUnitPresenter
                         ? hooks.createUnitPresenter(*this, worldScreen)
                         : std::make_shared<DefaultUnitPresenter>();
    cityPresenter_ = hooks.createCityPresenter
                         ? hooks.createCityPresenter(*this, unitPresenter_)
                         : std::make_shared<DefaultCityPresenter>(unitPresenter_);
    spyPresenter_ = hooks.createSpyPresenter
                        ? hooks.createSpyPresenter(*this)
                        : std::make_shared<DefaultSpyPresenter>();
    summaryPresenter_ = hooks.createSummaryPresenter
                            ? hooks.createSummaryPresenter(*this)
                            : std::make_shared<DefaultSummaryPresenter>(*this);

    presenter_ = summaryPresenter_.get();

    pad(5.0f);
    setTouchable(gdx::Touchable::enabled);
    setBackground(basescreen::BaseScreen::skinStrings.getUiBackground(
        "WorldScreen/UnitTable",
        std::string(models::skins::SkinStrings::roundedEdgeRectangleMidShape)));
    addActor(bg_);

    promotionsTable->setTouchable(gdx::Touchable::enabled);

    closeButton = components::extensions::addRoundCloseButton(*this, [this]() {
        selectUnit();
        setWorldScreenShouldUpdate(true);
    });
    // This is the only place we don't want the BACK keyshortcut getCloseButton assigns
    if (closeButton) {
        components::input::keyShortcuts(*closeButton).clear();
        if (auto* closeGroup = dynamic_cast<gdx::Group*>(closeButton.get())) {
            for (gdx::Actor* child : components::extensions::allChildren(*closeGroup)) {
                if (auto attachments = components::input::ActorAttachments::getOrNull(child)) {
                    attachments->keyShortcuts.clear();
                }
            }
        }
    }

    auto contentTable = std::make_shared<gdx::Table>();
    auto moveBetweenUnitsTable = std::make_shared<gdx::Table>();
    moveBetweenUnitsTable->add(prevIdleUnitButton_);
    unitIconNameGroup->add(unitIconHolder);
    images::padTopDescent(unitIconNameGroup->add(unitNameLabel));
    unitIconHolder->setTouchable(gdx::Touchable::enabled);
    unitNameLabel->setTouchable(gdx::Touchable::enabled);
    moveBetweenUnitsTable->add(unitIconNameGroup);
    moveBetweenUnitsTable->add(nextIdleUnitButton_);
    contentTable->add(moveBetweenUnitsTable).fill().row();

    separator = components::extensions::addSeparator(*contentTable).padBottom(5.0f).actor;
    contentTable->add(promotionsTable).row();
    contentTable->add(descriptionTable);
    contentTable->setTouchable(gdx::Touchable::enabled);
    components::input::onClick(*contentTable, [this]() {
        if (presenter_ != nullptr) {
            if (const auto pos = presenter_->position(); pos.has_value()) {
                setWorldScreenMapCenterPosition(pos->toHexCoord(), false, false);
            }
        }
    });
    add(contentTable).expand();
}

std::optional<view::MapUnitView> UnitTable::selectedUnit() const {
    if (presenter_ == unitPresenter_.get() && unitPresenter_) {
        return unitPresenter_->selectedUnit();
    }
    return std::nullopt;
}

std::optional<view::ForeignCityView> UnitTable::selectedCity() const {
    if (presenter_ == cityPresenter_.get() && cityPresenter_) {
        return cityPresenter_->selectedCity();
    }
    return std::nullopt;
}

std::optional<view::SpyView> UnitTable::selectedSpy() const {
    if (presenter_ == spyPresenter_.get() && spyPresenter_) {
        return spyPresenter_->selectedSpy();
    }
    return std::nullopt;
}

const std::vector<view::MapUnitView>& UnitTable::selectedUnits() const {
    static const std::vector<view::MapUnitView> kEmpty;
    return unitPresenter_ ? unitPresenter_->selectedUnits() : kEmpty;
}

std::vector<view::MapUnitView>& UnitTable::selectedUnits() {
    static std::vector<view::MapUnitView> fallbackEmpty;
    return unitPresenter_ ? unitPresenter_->selectedUnits() : fallbackEmpty;
}

bool UnitTable::selectedUnitIsSwapping() const {
    return unitPresenter_ ? unitPresenter_->selectedUnitIsSwapping() : false;
}

void UnitTable::setSelectedUnitIsSwapping(bool value) {
    if (unitPresenter_) {
        unitPresenter_->setSelectedUnitIsSwapping(value);
    }
}

bool UnitTable::selectedUnitIsConnectingRoad() const {
    return unitPresenter_ ? unitPresenter_->selectedUnitIsConnectingRoad() : false;
}

void UnitTable::setSelectedUnitIsConnectingRoad(bool value) {
    if (unitPresenter_) {
        unitPresenter_->setSelectedUnitIsConnectingRoad(value);
    }
}

const std::string& UnitTable::nameLabelText() const {
    return unitNameLabel->getText();
}

void UnitTable::setNameLabelText(const std::string& value) {
    if (unitNameLabel->getText() != value) {
        unitNameLabel->setText(value);
        // We need to reload the health bar of the unit in the icon - happens e.g. when picking the Heal Instantly promotion
        shouldUpdate = true;
    }
}

void UnitTable::selectUnit(const std::optional<view::MapUnitView>& unitView, bool append) {
    presenter_ = unitView.has_value() ? static_cast<Presenter*>(unitPresenter_.get())
                                      : summaryPresenter_.get();
    if (unitPresenter_) {
        unitPresenter_->selectUnit(unitView, append);
    }
    resetUnitTable();
}

void UnitTable::selectSpy(const std::optional<view::SpyView>& spyView) {
    presenter_ = spyPresenter_.get();
    if (spyPresenter_) {
        spyPresenter_->selectSpy(spyView);
    }
    resetUnitTable();
}

bool UnitTable::citySelected(const view::ForeignCityView& city) {
    presenter_ = cityPresenter_.get();
    const bool result = cityPresenter_ ? cityPresenter_->selectCity(city) : false;
    resetUnitTable();
    setWorldScreenShouldUpdate(true);
    return result;
}

void UnitTable::update() {
    if (closeButton) {
        closeButton->setVisible(true);
    }

    if (presenter_ == nullptr || !presenter_->shouldBeShown()) {
        presenter_ = summaryPresenter_.get();
    }
    if (presenter_ != nullptr) {
        presenter_->update();
    }

    std::vector<view::MapUnitView> civUnits;
    if (view::GameView* gameView = getWorldScreenSelectedGameView()) {
        civUnits = gameView->civView.getUnits();
    }

    // With no units of our own (e.g. spectators, or a civ that lost all units), the summary
    // (idle/skipping units) is meaningless - hide the whole table instead of showing an empty round artifact.
    setVisible(presenter_ != summaryPresenter_.get() || !civUnits.empty());

    // more efficient to do this check once for both
    const bool hasIdleUnits = std::any_of(
        civUnits.begin(), civUnits.end(),
        [](const view::MapUnitView& unit) { return unit.isIdle(); });
    if (hasIdleUnits) {
        if (prevIdleUnitButton_) {
            prevIdleUnitButton_->enable();
        }
        if (nextIdleUnitButton_) {
            nextIdleUnitButton_->enable();
        }
    } else {
        if (prevIdleUnitButton_) {
            prevIdleUnitButton_->disable();
        }
        if (nextIdleUnitButton_) {
            nextIdleUnitButton_->disable();
        }
    }

    if (!shouldUpdate) {
        return;
    }

    resetUnitTable();

    if (presenter_ != nullptr) {
        presenter_->updateWhenNeeded();
    }

    pack();
    if (closeButton) {
        closeButton->setPosition(
            getWidth() - closeButton->getWidth() * 3.0f / 4.0f,
            getHeight() - closeButton->getHeight() * 3.0f / 4.0f);
        closeButton->toFront();
    }
    if (bg_) {
        bg_->setSize(getWidth() - 3.0f, getHeight() - 3.0f);
        components::extensions::center(*bg_, *this);
    }
    shouldUpdate = false;
}

void UnitTable::resetUnitTable() {
    clearTableFully(*unitIconHolder);
    clearTableFully(*promotionsTable);
    descriptionTable->clearListeners();
    // ImageWithCustomSize remembers width and returns it when Table asks for prefWidth
    if (separator) {
        separator->setWidth(0.0f);
    }
    shouldUpdate = true;
}

void UnitTable::tileSelected(const view::TileView& selectedTileView,
                             const std::optional<view::MapUnitView>& forceSelectUnitView) {
    if (!selectedTileView.isExplored()) {
        return; // We don't know anything that exists here!
    }

    const std::optional<view::MapUnitView> previouslySelectedUnit = selectedUnit();
    const std::size_t previousNumberOfSelectedUnits = selectedUnits().size();
    const std::optional<view::MapUnitView> curUnit = selectedUnit();

    // Do not select a different unit or city center if we click on it to swap our current unit to it
    if (selectedUnitIsSwapping() && curUnit.has_value() && curUnit->canSwapTo(selectedTileView)) {
        return;
    }
    // Do not select a different unit while in Air Sweep mode
    if (curUnit.has_value() && view::isPreparingAirSweep(*curUnit)) {
        return;
    }

    view::GameView* gameView = getWorldScreenSelectedGameView();
    if (gameView == nullptr) {
        return;
    }
    const view::CivView& civView = gameView->civView;
    const std::vector<view::MapUnitView>& curSelectedUnits = selectedUnits();

    auto isEligible = [&](const view::ForeignMapUnitView& unitView) -> bool {
        if (!(unitView.isOwnedByViewer() || civView.isSpectator())) {
            return false;
        }
        for (const auto& selected : curSelectedUnits) {
            if (selected.equals(unitView)) {
                return false;
            }
        }
        return true;
    };

    // This is the Civ 5 Order of selection:
    // 1. City
    // 2. GP + Settlers
    // 3. Military
    // 4. Other civilian (Workers)
    // 5. None (Deselect)
    // However we deviate from it because there was a poll on Discord that clearly showed that
    // people would prefer the military unit to always be preferred over GP, so we use this:
    // 1. City
    // 2. Military
    // 3. GP + Settlers
    // 4. Other civilian (Workers)
    // 5. None (Deselect)

    const std::optional<view::ForeignMapUnitView> civUnit = selectedTileView.civilianUnit();
    const std::optional<view::ForeignMapUnitView> milUnit = selectedTileView.militaryUnit();

    std::optional<view::ForeignMapUnitView> priorityUnit = std::nullopt;
    if (milUnit.has_value() && isEligible(*milUnit)) {
        priorityUnit = milUnit;
    } else if (civUnit.has_value() && isEligible(*civUnit)) {
        priorityUnit = civUnit;
    }

    const bool curEqualsCiv =
        curUnit.has_value() && civUnit.has_value() && curUnit->equals(*civUnit);
    const bool curEqualsMil =
        curUnit.has_value() && milUnit.has_value() && curUnit->equals(*milUnit);

    std::optional<view::ForeignMapUnitView> nextUnitView = std::nullopt;
    if (!curUnit.has_value()) {
        nextUnitView = priorityUnit;
    } else if (curEqualsCiv && milUnit.has_value() && isEligible(*milUnit)) {
        nextUnitView = std::nullopt;
    } else if (curEqualsMil && civUnit.has_value() && isEligible(*civUnit)) {
        nextUnitView = civUnit;
    } else {
        nextUnitView = priorityUnit;
    }

    // Cache the city once - the underlying tile is live, shared state that can be mutated by
    // the next-turn thread (e.g. city razed) between the isCityCenter() check and its use
    const std::optional<view::ForeignCityView> selectedTileCity = selectedTileView.owningCity();
    const bool isCitySelected =
        selectedTileView.isCityCenter() &&
        selectedTileCity.has_value() &&
        (selectedTileCity->isOwnedByViewer() || civView.isSpectator()) &&
        !selectedUnitIsConnectingRoad();

    if (forceSelectUnitView.has_value()) {
        selectUnit(forceSelectUnitView);
    } else if (isCitySelected) {
        citySelected(*selectedTileCity);
    } else if (nextUnitView.has_value()) {
        const std::optional<view::MapUnitView> mapUnitView = nextUnitView->tryGetMapUnitView();
        if (!mapUnitView.has_value()) {
            throw std::logic_error("UnitTable::tileSelected: eligible unit has no MapUnitView");
        }
        selectUnit(mapUnitView, components::extensions::isShiftKeyPressed(gdx::Gdx::input()));
    } else {
        // toggle selection if same unit is clicked again by player
        const std::shared_ptr<view::TileView> prevTile =
            previouslySelectedUnit.has_value() ? previouslySelectedUnit->getTile() : nullptr;
        if (prevTile != nullptr && selectedTileView == *prevTile) {
            selectUnit();
            shouldUpdate = true;
        }
    }

    if (selectedUnit() != previouslySelectedUnit ||
        selectedUnits().size() != previousNumberOfSelectedUnits) {
        shouldUpdate = true;
    }
}

view::GameView* UnitTable::getWorldScreenSelectedGameView() const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getSelectedGameView) {
        return hooks.getSelectedGameView(worldScreen);
    }
    return nullptr;
}

void UnitTable::setWorldScreenShouldUpdate(bool value) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.setShouldUpdate) {
        hooks.setShouldUpdate(worldScreen, value);
        return;
    }
    const auto guiHooks = GUI::getRuntimeHooks();
    if (guiHooks.setWorldScreenShouldUpdate) {
        guiHooks.setWorldScreenShouldUpdate(worldScreen, value);
        return;
    }
    const auto gameHooks = UncivGame::getRuntimeHooks();
    if (gameHooks.setWorldScreenShouldUpdate) {
        gameHooks.setWorldScreenShouldUpdate(worldScreen, value);
    }
}

void UnitTable::setWorldScreenMapCenterPosition(const logic::map::HexCoord& coord,
                                                bool immediately,
                                                bool selectUnitFlag) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.setMapCenterPosition) {
        hooks.setMapCenterPosition(worldScreen, coord, immediately, selectUnitFlag);
    }
}

void UnitTable::act(float delta) {
    gdx::Table::act(delta);
}

void UnitTable::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    gdx::Table::draw(batch, parentAlpha);
}

gdx::Actor* UnitTable::hit(float x, float y, bool touchable) {
    return gdx::Table::hit(x, y, touchable);
}

} // namespace unciv::ui::screens::worldscreen::unit
