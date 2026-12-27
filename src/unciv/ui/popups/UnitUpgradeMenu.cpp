#include "unciv/ui/popups/UnitUpgradeMenu.hpp"

#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActionsUpgrade.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/audio/SoundPlayer.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"
#include "unciv/ui/components/widgets/ColorMarkupLabel.hpp"
#include "unciv/ui/objectdescriptions/BaseUnitDescriptions.hpp"
#include "unciv/view/ForeignCivView.hpp"
#include "unciv/view/TileView.hpp"

#include <mutex>
#include <utility>

namespace unciv::ui::popups {

namespace {

std::mutex& unitUpgradeMenuHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

UnitUpgradeMenu::RuntimeHooks& unitUpgradeMenuHooksSlot() {
    static UnitUpgradeMenu::RuntimeHooks hooks;
    return hooks;
}

} // namespace

void UnitUpgradeMenu::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(unitUpgradeMenuHooksMutex());
    unitUpgradeMenuHooksSlot() = std::move(hooks);
}

UnitUpgradeMenu::RuntimeHooks UnitUpgradeMenu::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(unitUpgradeMenuHooksMutex());
    return unitUpgradeMenuHooksSlot();
}

void UnitUpgradeMenu::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(unitUpgradeMenuHooksMutex());
    unitUpgradeMenuHooksSlot() = RuntimeHooks{};
}

models::UncivSound UnitUpgradeMenu::resolveUpgradeSound() {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getUpgradeSound) {
        return hooks.getUpgradeSound();
    }
    return models::UncivSound::Upgrade;
}

UnitUpgradeMenu::UnitUpgradeMenu(gdx::Stage& stage,
                                 const gdx::Actor& positionNextTo,
                                 view::MapUnitView unit,
                                 logic::map::mapunit::PossibleUpgrade upgrade,
                                 bool enable,
                                 bool callbackAfterAnimation,
                                 std::function<void()> onButtonClicked)
    : ScrollableAnimatedMenuPopup(stage, positionNextTo),
      unit_(std::move(unit)),
      upgrade_(std::move(upgrade)),
      enable_(enable),
      callbackAfterAnimation_(callbackAfterAnimation),
      onButtonClicked_(std::move(onButtonClicked)) {
    initializeMenu();
}

UnitUpgradeMenu::UnitUpgradeMenu(DeferShowTag tag,
                                 gdx::Stage& stage,
                                 const gdx::Actor& positionNextTo,
                                 view::MapUnitView unit,
                                 logic::map::mapunit::PossibleUpgrade upgrade,
                                 bool enable,
                                 bool callbackAfterAnimation,
                                 std::function<void()> onButtonClicked)
    : ScrollableAnimatedMenuPopup(tag, stage, positionNextTo),
      unit_(std::move(unit)),
      upgrade_(std::move(upgrade)),
      enable_(enable),
      callbackAfterAnimation_(callbackAfterAnimation),
      onButtonClicked_(std::move(onButtonClicked)) {
    initializeMenu();
}

std::shared_ptr<UnitUpgradeMenu> UnitUpgradeMenu::create(
    gdx::Stage& stage,
    const gdx::Actor& positionNextTo,
    view::MapUnitView unit,
    logic::map::mapunit::PossibleUpgrade upgrade,
    bool enable,
    bool callbackAfterAnimation,
    std::function<void()> onButtonClicked) {
    std::shared_ptr<UnitUpgradeMenu> menu(new UnitUpgradeMenu(
        DeferShowTag{},
        stage,
        positionNextTo,
        std::move(unit),
        std::move(upgrade),
        enable,
        callbackAfterAnimation,
        std::move(onButtonClicked)));
    menu->scheduleCreateAndShow();
    return menu;
}

void UnitUpgradeMenu::initializeMenu() {
    setName("UnitUpgradeMenu");
    auto action = [this]() {
        if (anyButtonWasClicked() && onButtonClicked_) {
            onButtonClicked_();
        }
    };
    if (callbackAfterAnimation_) {
        afterCloseCallback = std::move(action);
    } else {
        closeListeners.push_back(std::move(action));
    }
}

const models::ruleset::unit::BaseUnit& UnitUpgradeMenu::unitToUpgradeTo() const {
    if (unitToUpgradeToCache_ == nullptr) {
        unitToUpgradeToCache_ = &upgrade_.getUpgradedUnit();
    }
    return *unitToUpgradeToCache_;
}

std::vector<view::MapUnitView>& UnitUpgradeMenu::allUpgradableUnits() {
    if (!allUpgradableUnits_.has_value()) {
        std::vector<view::MapUnitView> filtered;
        const std::string& baseUnitName = unit_.getBaseUnit().name;
        const models::ruleset::unit::BaseUnit& targetUnit = unitToUpgradeTo();
        for (const view::MapUnitView& candidate : unit_.civ().getUnits()) {
            if (candidate.getBaseUnit().name != baseUnitName) {
                continue;
            }
            if (!view::hasMovement(candidate)) {
                continue;
            }
            const std::shared_ptr<view::TileView> tile = candidate.getTile();
            const view::ForeignCivView* owner = tile ? tile->getOwner() : nullptr;
            if (owner == nullptr || !owner->equals(candidate.civ())) {
                continue;
            }
            if (candidate.isEmbarked()) {
                continue;
            }
            if (!candidate.canUpgradeTo(targetUnit)) {
                continue;
            }
            filtered.push_back(candidate);
        }
        allUpgradableUnits_ = std::move(filtered);
    }
    return *allUpgradableUnits_;
}

std::shared_ptr<gdx::Table> UnitUpgradeMenu::createScrollableContent() {
    return objectdescriptions::BaseUnitDescriptions::getUpgradeInfoTable(
        logic::map::mapunit::actions::UnitActionsUpgrade::getUpgradeTitle(upgrade_),
        unit_.getBaseUnit(),
        unitToUpgradeTo());
}

std::shared_ptr<gdx::Table> UnitUpgradeMenu::createFixedContent() {
    auto table = std::make_shared<gdx::Table>();
    auto singleButton = getButton(
        "Upgrade",
        components::input::KeyboardBinding::Upgrade,
        [this]() { doUpgrade(); });
    // Using Gdx standard disabled flag here, not extension `isEnabled`: these have full styling.
    singleButton->setDisabled(!enable_);
    table->add(std::move(singleButton)).growX().row();

    const int allCount = static_cast<int>(allUpgradableUnits().size());
    if (allCount <= 1) {
        return table;
    }

    const int allCost = upgrade_.goldCostOfUpgrade * allCount;
    const models::Counter<std::string> allResources = upgrade_.newResourceRequirements * allCount;
    const std::string upgradeAllText =
        "Upgrade all [" + std::to_string(allCount) + "] [" + unit_.name() + "] ([" +
        std::to_string(allCost) + "] gold)";
    auto upgradeAllButton = getButton(
        upgradeAllText,
        components::input::KeyboardBinding::UpgradeAll,
        [this]() { doAllUpgrade(); });

    const view::CivView civ = unit_.civ();
    const bool insufficientGold = civ.gold() < allCost;
    const std::string insufficientResources = getInsufficientResourcesMessage(allResources, civ);
    upgradeAllButton->setDisabled(insufficientGold || !insufficientResources.empty());
    table->add(std::move(upgradeAllButton)).padTop(7.0f).growX().row();

    if (insufficientResources.empty()) {
        return table;
    }

    auto label = std::make_shared<components::widgets::ColorMarkupLabel>(
        insufficientResources, gdx::Color::SCARLET);
    table->add(std::move(label)).center();
    return table;
}

std::string UnitUpgradeMenu::getInsufficientResourcesMessage(
    const models::Counter<std::string>& requiredResources,
    const view::CivView& civ) {
    if (requiredResources.isEmpty()) {
        return "";
    }
    const gdx::OrderedMap<std::string, int> available = civ.getCivResourcesByName();
    std::string sb;
    for (const auto& [name, amount] : requiredResources) {
        const int difference = amount - available.getOrDefault(name, 0);
        if (difference <= 0) {
            continue;
        }
        if (sb.empty()) {
            sb.push_back('\n');
        }
        sb += models::translations::tr(
            "Need [" + std::to_string(difference) + "] more [" + name + "]");
    }
    return sb;
}

void UnitUpgradeMenu::doUpgrade() {
    audio::SoundPlayer::play(resolveUpgradeSound());
    unit_.tryUpgradeTo(unitToUpgradeTo());
}

void UnitUpgradeMenu::doAllUpgrade() {
    audio::SoundPlayer::playRepeated(resolveUpgradeSound());
    const models::ruleset::unit::BaseUnit& targetUnit = unitToUpgradeTo();
    for (view::MapUnitView& upgradable : allUpgradableUnits()) {
        upgradable.tryUpgradeTo(targetUnit);
    }
}

} // namespace unciv::ui::popups
