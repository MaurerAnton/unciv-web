#include "unciv/ui/screens/worldscreen/worldmap/OverlayButtonData.hpp"

#include "gdx/Graphics.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/automation/unit/UnitAutomation.hpp"
#include "unciv/models/UncivSound.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/audio/SoundPlayer.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"
#include "unciv/ui/components/widgets/UnitIconGroup.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/images/Portrait.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/espionage/EspionageScreen.hpp"
#include "unciv/ui/screens/worldscreen/worldmap/WorldMapHolder.hpp"
#include "unciv/view/CivView.hpp"

#include <algorithm>
#include <utility>
#include <vector>

namespace unciv::ui::screens::worldscreen::worldmap {

// --- MoveHereOverlayButtonData ---

MoveHereOverlayButtonData::MoveHereOverlayButtonData(
    std::unordered_map<view::MapUnitView, int> unitToTurnsToDestinationMap,
    view::TileView targetTileView)
    : unitToTurnsToDestination(std::move(unitToTurnsToDestinationMap)),
      tileView(std::move(targetTileView)) {}

std::shared_ptr<gdx::Actor> MoveHereOverlayButtonData::createButton(
    WorldMapHolder& worldMapHolder) {
    return getMoveHereButton(worldMapHolder);
}

std::shared_ptr<gdx::Group> MoveHereOverlayButtonData::getMoveHereButton(
    WorldMapHolder& worldMapHolder) {
    bool isParadrop = !unitToTurnsToDestination.empty();
    for (const auto& [unit, turns] : unitToTurnsToDestination) {
        (void)turns;
        if (!unit.isPreparingParadrop()) {
            isParadrop = false;
            break;
        }
    }

    std::shared_ptr<gdx::Actor> image;
    if (isParadrop) {
        image = images::ImageGetter::getUnitActionPortrait("Paradrop", buttonSize / 2.0f);
    } else {
        auto statIcon = images::ImageGetter::getStatIcon("Movement");
        statIcon->setColor(images::ImageGetter::charcoal());
        statIcon->setWidth(buttonSize / 2.0f);
        statIcon->setHeight(buttonSize / 2.0f);
        image = std::move(statIcon);
    }

    auto innerCircle = components::extensions::surroundWithCircle(image, buttonSize - 2.0f, false);
    auto moveHereButton = components::extensions::surroundWithCircle(
        innerCircle, buttonSize, false, images::ImageGetter::charcoal());

    if (!isParadrop && !unitToTurnsToDestination.empty()) {
        auto it = unitToTurnsToDestination.begin();
        int maxTurns = it->second;
        for (++it; it != unitToTurnsToDestination.end(); ++it) {
            if (it->second > maxTurns) {
                maxTurns = it->second;
            }
        }
        auto numberLabel = components::extensions::toLabel(
            models::translations::tr(maxTurns), gdx::Color::WHITE, 14);
        numberLabel->setAlignment(gdx::Align::center);
        auto innerNumberCircle = components::extensions::surroundWithCircle(
            numberLabel,
            smallerCircleSizes - 2.0f,
            true,
            components::extensions::darken(
                basescreen::BaseScreen::skinStrings.skinConfig.baseColor, 0.3f));
        auto numberCircle = components::extensions::surroundWithCircle(
            innerNumberCircle, smallerCircleSizes, false);
        moveHereButton->addActor(numberCircle);
    }

    if (!unitToTurnsToDestination.empty()) {
        const view::MapUnitView& firstUnit = unitToTurnsToDestination.begin()->first;
        std::shared_ptr<gdx::Group> unitIcon;
        if (unitToTurnsToDestination.size() == 1) {
            unitIcon = std::make_shared<components::widgets::UnitIconGroup>(
                firstUnit.getUnit(), smallerCircleSizes, true);
        } else {
            auto countLabel = components::extensions::toLabel(
                models::translations::tr(static_cast<int>(unitToTurnsToDestination.size())),
                firstUnit.civ().getInnerColor().cpy());
            countLabel->setAlignment(gdx::Align::center);
            unitIcon = components::extensions::surroundWithCircle(
                countLabel, smallerCircleSizes, true, firstUnit.civ().getOuterColor().cpy());
        }
        unitIcon->setY(buttonSize - unitIcon->getHeight());
        moveHereButton->addActor(unitIcon);
    }

    std::vector<view::MapUnitView> unitsThatCanMove;
    unitsThatCanMove.reserve(unitToTurnsToDestination.size());
    for (const auto& [unit, turns] : unitToTurnsToDestination) {
        (void)turns;
        if (unit.hasMovement()) {
            unitsThatCanMove.push_back(unit);
        }
    }

    if (unitsThatCanMove.empty()) {
        moveHereButton->getColor().a = 0.5f;
    } else {
        const view::TileView targetTile = tileView;
        components::input::onActivation(
            *moveHereButton,
            models::UncivSound::Silent,
            [&worldMapHolder, unitsThatCanMove = std::move(unitsThatCanMove), targetTile]() {
                worldMapHolder.moveUnitToTargetTile(unitsThatCanMove, targetTile);
            });
        components::input::keyShortcuts(*moveHereButton)
            .add(components::input::KeyCharAndCode::TAB);
    }

    return moveHereButton;
}

// --- SwapWithOverlayButtonData ---

SwapWithOverlayButtonData::SwapWithOverlayButtonData(view::MapUnitView unit,
                                                     view::TileView targetTileView)
    : unitView(std::move(unit)), tileView(std::move(targetTileView)) {}

std::shared_ptr<gdx::Actor> SwapWithOverlayButtonData::createButton(
    WorldMapHolder& worldMapHolder) {
    return getSwapWithButton(worldMapHolder);
}

std::shared_ptr<gdx::Group> SwapWithOverlayButtonData::getSwapWithButton(
    WorldMapHolder& worldMapHolder) {
    auto swapWithButton = std::make_shared<gdx::Group>();
    swapWithButton->setSize(buttonSize, buttonSize);
    swapWithButton->addActor(images::ImageGetter::getCircle(gdx::Color::WHITE, buttonSize));

    auto swapIcon = images::ImageGetter::getImage("OtherIcons/Swap");
    swapIcon->setColor(images::ImageGetter::charcoal());
    components::extensions::setSize(*swapIcon, buttonSize / 2.0f);
    components::extensions::center(*swapIcon, *swapWithButton);
    swapWithButton->addActor(swapIcon);

    auto unitIcon = std::make_shared<components::widgets::UnitIconGroup>(
        unitView.getUnit(), smallerCircleSizes, true);
    unitIcon->setY(buttonSize - unitIcon->getHeight());
    swapWithButton->addActor(unitIcon);

    const view::MapUnitView capturedUnit = unitView;
    const view::TileView capturedTile = tileView;
    components::input::onActivation(
        *swapWithButton,
        models::UncivSound::Silent,
        [&worldMapHolder, capturedUnit, capturedTile]() {
            worldMapHolder.swapMoveUnitToTargetTile(capturedUnit, capturedTile);
        });
    components::input::keyShortcuts(*swapWithButton).add(components::input::KeyCharAndCode::TAB);

    return swapWithButton;
}

// --- ConnectRoadOverlayButtonData ---

ConnectRoadOverlayButtonData::ConnectRoadOverlayButtonData(view::MapUnitView unit,
                                                           view::TileView targetTileView)
    : unitView(std::move(unit)), tileView(std::move(targetTileView)) {}

std::shared_ptr<gdx::Actor> ConnectRoadOverlayButtonData::createButton(
    WorldMapHolder& worldMapHolder) {
    return getConnectRoadButton(worldMapHolder);
}

std::shared_ptr<gdx::Group> ConnectRoadOverlayButtonData::getConnectRoadButton(
    WorldMapHolder& worldMapHolder) {
    auto connectRoadButton = std::make_shared<gdx::Group>();
    connectRoadButton->setSize(buttonSize, buttonSize);

    auto roadPortrait =
        images::ImageGetter::getUnitActionPortrait("RoadConnection", buttonSize * 0.8f);
    components::extensions::center(*roadPortrait, *connectRoadButton);
    connectRoadButton->addActor(roadPortrait);

    auto unitIcon = std::make_shared<components::widgets::UnitIconGroup>(
        unitView.getUnit(), smallerCircleSizes, true);
    unitIcon->setY(buttonSize - unitIcon->getHeight());
    connectRoadButton->addActor(unitIcon);

    const view::MapUnitView capturedUnit = unitView;
    const view::TileView capturedTile = tileView;
    components::input::onActivation(
        *connectRoadButton,
        models::UncivSound::Silent,
        [&worldMapHolder, capturedUnit, capturedTile]() {
            connectRoadToTargetTile(worldMapHolder, capturedUnit, capturedTile);
        });
    components::input::keyShortcuts(*connectRoadButton)
        .add(components::input::KeyboardBinding::ConnectRoad);

    return connectRoadButton;
}

void ConnectRoadOverlayButtonData::connectRoadToTargetTile(WorldMapHolder& worldMapHolder,
                                                           view::MapUnitView unit,
                                                           const view::TileView& targetTileView) {
    unit.tryStartRoadConnection(targetTileView);
    logic::automation::unit::UnitAutomation::automateUnitMoves(unit.getUnit());

    audio::SoundPlayer::play(models::UncivSound("wagon"));

    worldMapHolder.setWorldScreenShouldUpdate(true);
    worldMapHolder.removeUnitActionOverlay();

    // Make highlighting go away
    worldMapHolder.setSelectedUnitIsConnectingRoad(false);
}

// --- MoveSpyOverlayButtonData ---

MoveSpyOverlayButtonData::MoveSpyOverlayButtonData(
    view::SpyView spy,
    std::optional<view::ForeignCityView> targetCityView)
    : spyView(std::move(spy)), cityView(std::move(targetCityView)) {}

std::shared_ptr<gdx::Actor> MoveSpyOverlayButtonData::createButton(
    WorldMapHolder& worldMapHolder) {
    return getMoveSpyButton(worldMapHolder);
}

std::shared_ptr<gdx::Group> MoveSpyOverlayButtonData::getMoveSpyButton(
    WorldMapHolder& worldMapHolder) {
    auto spyActionButton = std::make_shared<gdx::Group>();
    spyActionButton->setSize(buttonSize, buttonSize);
    spyActionButton->addActor(images::ImageGetter::getCircle(gdx::Color::WHITE, buttonSize));

    if (cityView.has_value()) {
        auto moveIcon = images::ImageGetter::getStatIcon("Movement");
        moveIcon->setName("Button");
        moveIcon->setColor(images::ImageGetter::charcoal());
        components::extensions::setSize(*moveIcon, buttonSize / 2.0f);
        components::extensions::center(*moveIcon, *spyActionButton);
        spyActionButton->addActor(moveIcon);

        auto spyBadge = components::extensions::surroundWithCircle(
            images::ImageGetter::getImage("OtherIcons/Spy_White"),
            smallerCircleSizes,
            true,
            images::ImageGetter::charcoal());
        spyBadge->setPosition(2.0f, spyActionButton->getHeight() - 2.0f, gdx::Align::topLeft);
        spyActionButton->addActor(spyBadge);
    } else {
        auto closeIcon = images::ImageGetter::getImage("OtherIcons/Close");
        closeIcon->setName("Button");
        closeIcon->setColor(gdx::Color::RED);
        components::extensions::setSize(*closeIcon, buttonSize / 2.0f);
        components::extensions::center(*closeIcon, *spyActionButton);
        spyActionButton->addActor(closeIcon);
    }

    view::SpyView capturedSpy = spyView;
    std::optional<view::ForeignCityView> capturedCity = cityView;
    components::input::onActivation(
        *spyActionButton,
        models::UncivSound::Silent,
        [&worldMapHolder, capturedSpy, capturedCity]() mutable {
            auto pushEspionage = [&worldMapHolder]() {
                UncivGame* game = worldMapHolder.getWorldScreenGame();
                logic::civilization::Civilization* selectedCiv = worldMapHolder.getSelectedCiv();
                if (game != nullptr && selectedCiv != nullptr) {
                    WorldScreen& worldScreenRef = worldMapHolder.worldScreen;
                    game->pushScreen(
                        [selectedCiv, &worldScreenRef]() -> std::shared_ptr<basescreen::BaseScreen> {
                            return std::make_shared<espionage::EspionageScreen>(
                                *selectedCiv, worldScreenRef);
                        });
                }
            };

            if (capturedCity.has_value()) {
                capturedSpy.tryMoveTo(*capturedCity);
                pushEspionage();
            } else {
                pushEspionage();
                worldMapHolder.selectSpy(std::nullopt);
            }
            worldMapHolder.removeUnitActionOverlay();
            worldMapHolder.selectedTile = std::nullopt;
            worldMapHolder.setWorldScreenShouldUpdate(true);
            worldMapHolder.selectSpy(std::nullopt);
        });
    components::input::keyShortcuts(*spyActionButton).add(components::input::KeyCharAndCode::TAB);
    components::input::keyShortcuts(*spyActionButton)
        .add(components::input::KeyCharAndCode::RETURN);

    return spyActionButton;
}

} // namespace unciv::ui::screens::worldscreen::worldmap
