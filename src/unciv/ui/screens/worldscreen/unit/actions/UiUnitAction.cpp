#include "unciv/ui/screens/worldscreen/unit/actions/UiUnitAction.hpp"

#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/images/Portrait.hpp"
#include "unciv/ui/popups/UnitUpgradeMenu.hpp"
#include "unciv/ui/screens/worldscreen/unit/actions/UiOnlyUnitActions.hpp"

#include <ostream>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace unciv::ui::screens::worldscreen::unit::actions {

namespace {

struct UiUnitActionTypeDescriptor {
    UiUnitActionType uiType;
    std::string name;
    std::optional<models::UnitActionType> logicType;
    std::string uiOnlyValue;
    std::optional<std::string> portraitName;
    bool isSkippingToNextUnit;
    models::UncivSound uncivSound;
    int defaultPage;
    float defaultUseFrequency;
};

const std::array<UiUnitActionTypeDescriptor, UI_UNIT_ACTION_TYPE_COUNT>& descriptors() {
    static const std::array<UiUnitActionTypeDescriptor, UI_UNIT_ACTION_TYPE_COUNT> kTable = {{
        {UiUnitActionType::StopEscortFormation, "StopEscortFormation",
         models::UnitActionType::StopEscortFormation, "", std::string("StopEscort"),
         false, models::UncivSound::Click, 1, 50.0f},
        {UiUnitActionType::EscortFormation, "EscortFormation",
         models::UnitActionType::EscortFormation, "", std::string("Escort"),
         false, models::UncivSound::Click, 1, 50.0f},
        {UiUnitActionType::SwapUnits, "SwapUnits",
         std::nullopt, "Swap units", std::string("Swap"),
         false, models::UncivSound::Click, 0, 60.0f},
        {UiUnitActionType::Automate, "Automate",
         models::UnitActionType::Automate, "", std::string("Automate"),
         true, models::UncivSound::Click, 0, 25.0f},
        {UiUnitActionType::ConnectRoad, "ConnectRoad",
         std::nullopt, "Connect road", std::string("RoadConnection"),
         false, models::UncivSound::Click, 0, 25.0f},
        {UiUnitActionType::StopAutomation, "StopAutomation",
         models::UnitActionType::StopAutomation, "", std::string("Stop"),
         false, models::UncivSound::Click, 0, 10.0f},
        {UiUnitActionType::StopMovement, "StopMovement",
         models::UnitActionType::StopMovement, "", std::string("StopMove"),
         false, models::UncivSound::Click, 0, 20.0f},
        {UiUnitActionType::ShowUnitDestination, "ShowUnitDestination",
         std::nullopt, "Show unit destination", std::string("ShowUnitDestination"),
         false, models::UncivSound::Click, 1, 30.0f},
        {UiUnitActionType::Sleep, "Sleep",
         models::UnitActionType::Sleep, "", std::string("Sleep"),
         true, models::UncivSound::Click, 0, 29.0f},
        {UiUnitActionType::SleepUntilHealed, "SleepUntilHealed",
         models::UnitActionType::SleepUntilHealed, "", std::string("Sleep"),
         true, models::UncivSound::Click, 0, 44.0f},
        {UiUnitActionType::Fortify, "Fortify",
         models::UnitActionType::Fortify, "", std::string("Fortify"),
         true, models::UncivSound::Fortify, 0, 30.0f},
        {UiUnitActionType::FortifyUntilHealed, "FortifyUntilHealed",
         models::UnitActionType::FortifyUntilHealed, "", std::string("FortifyUntilHealed"),
         true, models::UncivSound::Fortify, 0, 45.0f},
        {UiUnitActionType::Guard, "Guard",
         models::UnitActionType::Guard, "", std::string("Guard"),
         true, models::UncivSound::Fortify, 0, 0.0f},
        {UiUnitActionType::Explore, "Explore",
         models::UnitActionType::Explore, "", std::string("Explore"),
         true, models::UncivSound::Click, 0, 5.0f},
        {UiUnitActionType::StopExploration, "StopExploration",
         models::UnitActionType::StopExploration, "", std::string("Stop"),
         false, models::UncivSound::Click, 0, 20.0f},
        {UiUnitActionType::Promote, "Promote",
         std::nullopt, "Promote", std::string("Promote"),
         false, models::UncivSound::Promote, 0, 150.0f},
        {UiUnitActionType::Upgrade, "Upgrade",
         models::UnitActionType::Upgrade, "", std::string("Upgrade"),
         true, models::UncivSound::Upgrade, 0, 120.0f},
        {UiUnitActionType::Transform, "Transform",
         models::UnitActionType::Transform, "", std::string("Transform"),
         true, models::UncivSound::Upgrade, 0, 70.0f},
        {UiUnitActionType::Pillage, "Pillage",
         models::UnitActionType::Pillage, "", std::string("Pillage"),
         false, models::UncivSound::Click, 0, 65.0f},
        {UiUnitActionType::Paradrop, "Paradrop",
         models::UnitActionType::Paradrop, "", std::string("Paradrop"),
         false, models::UncivSound::Click, 0, 60.0f},
        {UiUnitActionType::AirSweep, "AirSweep",
         models::UnitActionType::AirSweep, "", std::string("AirSweep"),
         false, models::UncivSound::Click, 0, 90.0f},
        {UiUnitActionType::SetUp, "SetUp",
         models::UnitActionType::SetUp, "", std::string("SetUp"),
         false, models::UncivSound::Setup, 0, 85.0f},
        {UiUnitActionType::FoundCity, "FoundCity",
         models::UnitActionType::FoundCity, "", std::string("FoundCity"),
         true, models::UncivSound::Chimes, 0, 80.0f},
        {UiUnitActionType::ConstructImprovement, "ConstructImprovement",
         std::nullopt, "Construct improvement", std::string("ConstructImprovement"),
         false, models::UncivSound::Click, 0, 85.0f},
        {UiUnitActionType::Repair, "Repair",
         models::UnitActionType::Repair, "", std::string("Repair"),
         true, models::UncivSound::Construction, 0, 90.0f},
        {UiUnitActionType::CreateImprovement, "CreateImprovement",
         models::UnitActionType::CreateImprovement, "", std::nullopt,
         false, models::UncivSound::Chimes, 0, 85.0f},
        {UiUnitActionType::HurryResearch, "HurryResearch",
         models::UnitActionType::HurryResearch, "", std::string("HurryResearch"),
         true, models::UncivSound::Chimes, 0, 76.0f},
        {UiUnitActionType::HurryPolicy, "HurryPolicy",
         models::UnitActionType::HurryPolicy, "", std::string("HurryPolicy"),
         true, models::UncivSound::Chimes, 0, 76.0f},
        {UiUnitActionType::HurryWonder, "HurryWonder",
         models::UnitActionType::HurryWonder, "", std::string("HurryConstruction"),
         true, models::UncivSound::Chimes, 0, 75.0f},
        {UiUnitActionType::HurryBuilding, "HurryBuilding",
         models::UnitActionType::HurryBuilding, "", std::string("HurryConstruction"),
         true, models::UncivSound::Chimes, 0, 75.0f},
        {UiUnitActionType::ConductTradeMission, "ConductTradeMission",
         models::UnitActionType::ConductTradeMission, "", std::string("ConductTradeMission"),
         true, models::UncivSound::Chimes, 0, 70.0f},
        {UiUnitActionType::FoundReligion, "FoundReligion",
         models::UnitActionType::FoundReligion, "", std::string("FoundReligion"),
         true, models::UncivSound::Choir, 0, 80.0f},
        {UiUnitActionType::TriggerUnique, "TriggerUnique",
         models::UnitActionType::TriggerUnique, "", std::nullopt,
         false, models::UncivSound::Chimes, 0, 80.0f},
        {UiUnitActionType::SpreadReligion, "SpreadReligion",
         models::UnitActionType::SpreadReligion, "", std::nullopt,
         true, models::UncivSound::Choir, 0, 68.0f},
        {UiUnitActionType::RemoveHeresy, "RemoveHeresy",
         models::UnitActionType::RemoveHeresy, "", std::string("RemoveHeresy"),
         true, models::UncivSound::Fire, 0, 69.0f},
        {UiUnitActionType::EnhanceReligion, "EnhanceReligion",
         models::UnitActionType::EnhanceReligion, "", std::string("EnhanceReligion"),
         true, models::UncivSound::Choir, 0, 79.0f},
        {UiUnitActionType::DisbandUnit, "DisbandUnit",
         std::nullopt, "Disband unit", std::string("DisbandUnit"),
         false, models::UncivSound::Click, 1, 0.0f},
        {UiUnitActionType::GiftUnit, "GiftUnit",
         models::UnitActionType::GiftUnit, "", std::string("Present"),
         true, models::UncivSound::Silent, 1, 5.0f},
        {UiUnitActionType::Skip, "Skip",
         models::UnitActionType::Skip, "", std::string("Skip"),
         true, models::UncivSound::Silent, 0, 0.0f},
        {UiUnitActionType::ShowAdditionalActions, "ShowAdditionalActions",
         std::nullopt, "Show more", std::string("ShowMore"),
         false, models::UncivSound::Click, 0, 0.0f},
        {UiUnitActionType::HideAdditionalActions, "HideAdditionalActions",
         std::nullopt, "Back", std::string("HideMore"),
         false, models::UncivSound::Click, 1, 0.0f},
        {UiUnitActionType::AddInCapital, "AddInCapital",
         models::UnitActionType::AddInCapital, "", std::string("AddInCapital"),
         true, models::UncivSound::Chimes, 0, 80.0f},
    }};
    return kTable;
}

const UiUnitActionTypeDescriptor& descriptorOf(UiUnitActionType actionType) {
    const auto idx = static_cast<std::size_t>(actionType);
    const auto& table = descriptors();
    if (idx >= table.size()) {
        throw std::out_of_range("Invalid UiUnitActionType enumerator");
    }
    return table[idx];
}

UiUnitActionTypeUtil::ImageGetterFn portrait(std::string name) {
    return [portraitName = std::move(name)]() -> std::shared_ptr<gdx::Actor> {
        return images::ImageGetter::getUnitActionPortrait(portraitName);
    };
}

const std::string& safeParam(const std::vector<std::string>& params, std::size_t index) {
    static const std::string kEmpty;
    return index < params.size() ? params[index] : kEmpty;
}

} // namespace

// ============================================================================
// UiUnitActionTypeUtil
// ============================================================================

const std::array<UiUnitActionType, UI_UNIT_ACTION_TYPE_COUNT>& UiUnitActionTypeUtil::entries() {
    static const std::array<UiUnitActionType, UI_UNIT_ACTION_TYPE_COUNT> kEntries = [] {
        std::array<UiUnitActionType, UI_UNIT_ACTION_TYPE_COUNT> arr{};
        const auto& table = descriptors();
        for (std::size_t i = 0; i < table.size(); ++i) {
            arr[i] = table[i].uiType;
        }
        return arr;
    }();
    return kEntries;
}

const std::array<UiUnitActionType, UI_UNIT_ACTION_TYPE_COUNT>& UiUnitActionTypeUtil::values() {
    return entries();
}

const std::string& UiUnitActionTypeUtil::name(UiUnitActionType actionType) {
    return descriptorOf(actionType).name;
}

int UiUnitActionTypeUtil::ordinal(UiUnitActionType actionType) noexcept {
    return static_cast<int>(actionType);
}

std::optional<models::UnitActionType> UiUnitActionTypeUtil::type(
    UiUnitActionType actionType) {
    return descriptorOf(actionType).logicType;
}

const std::string& UiUnitActionTypeUtil::value(UiUnitActionType actionType) {
    const auto& desc = descriptorOf(actionType);
    if (desc.logicType.has_value()) {
        return models::UnitActionTypeUtil::value(*desc.logicType);
    }
    return desc.uiOnlyValue;
}

UiUnitActionTypeUtil::ImageGetterFn UiUnitActionTypeUtil::imageGetter(UiUnitActionType actionType) {
    const auto& desc = descriptorOf(actionType);
    if (!desc.portraitName.has_value()) {
        return {};
    }
    return portrait(*desc.portraitName);
}

bool UiUnitActionTypeUtil::isSkippingToNextUnit(UiUnitActionType actionType) {
    return descriptorOf(actionType).isSkippingToNextUnit;
}

const models::UncivSound& UiUnitActionTypeUtil::uncivSound(UiUnitActionType actionType) {
    return descriptorOf(actionType).uncivSound;
}

float UiUnitActionTypeUtil::defaultUseFrequency(UiUnitActionType actionType) {
    return descriptorOf(actionType).defaultUseFrequency;
}

components::input::KeyboardBinding UiUnitActionTypeUtil::binding(UiUnitActionType actionType) {
    if (actionType == UiUnitActionType::CreateImprovement) {
        return components::input::KeyboardBinding::Create;
    }
    return components::input::KeyboardBindingUtil::safeValueOf(name(actionType))
        .value_or(components::input::KeyboardBinding::None);
}

float UiUnitActionTypeUtil::getDefaultUseFrequency(
    UiUnitActionType actionType,
    const view::MapUnitView& unit,
    const view::UnitActionView* unitAction) {
    const float baseFreq = defaultUseFrequency(actionType);
    switch (actionType) {
        case UiUnitActionType::Sleep:
            return view::isSleeping(unit) ? 21.0f : baseFreq;
        case UiUnitActionType::SleepUntilHealed:
            return view::isSleepingUntilHealed(unit) ? 20.0f : baseFreq;
        case UiUnitActionType::Fortify:
            return (unitAction != nullptr && unitAction->isCurrentAction) ? 10.0f : baseFreq;
        case UiUnitActionType::FortifyUntilHealed:
            return (unitAction != nullptr && unitAction->isCurrentAction) ? 10.0f : baseFreq;
        case UiUnitActionType::CreateImprovement:
            return unit.hasUnique(models::ruleset::unique::UniqueType::CreateWaterImprovements)
                       ? 82.0f
                       : baseFreq;
        case UiUnitActionType::GiftUnit:
            return (unitAction == nullptr || !unitAction->available) ? 1.0f : baseFreq;
        default:
            return baseFreq;
    }
}

float UiUnitActionTypeUtil::getUseFrequency(
    UiUnitActionType actionType,
    const view::MapUnitView& unit,
    const view::UnitActionView* unitAction) {
    if (unitAction != nullptr && unitAction->priority.has_value()) {
        return *unitAction->priority;
    }
    return getDefaultUseFrequency(actionType, unit, unitAction);
}

int UiUnitActionTypeUtil::getPage(UiUnitActionType actionType, const view::MapUnitView& unit) {
    switch (actionType) {
        case UiUnitActionType::Automate:
            return (unit.hasUnique(models::ruleset::unique::UniqueType::BuildImprovements) ||
                    unit.hasUnique(models::ruleset::unique::UniqueType::AutomationPrimaryAction))
                       ? 0
                       : 1;
        case UiUnitActionType::Sleep:
            // Sleep moves to second page if current action is SleepUntilHealed or if unit is
            // wounded and it is not already the current action.
            return (view::isSleepingUntilHealed(unit) ||
                    (unit.unitHealth() < 100 &&
                     !(view::isSleeping(unit) && !view::isActionUntilHealed(unit))))
                       ? 1
                       : 0;
        case UiUnitActionType::SleepUntilHealed:
            // SleepUntilHealed only moves to the second page if Sleep is the current action.
            return (view::isSleeping(unit) && !view::isActionUntilHealed(unit)) ? 1 : 0;
        case UiUnitActionType::Fortify:
            // Fortify moves to second page if current action is FortifyUntilHealed or if unit is
            // wounded and it is not already the current action.
            return (view::isFortifyingUntilHealed(unit) ||
                    (unit.unitHealth() < 100 &&
                     !(unit.isFortified() && !view::isActionUntilHealed(unit))))
                       ? 1
                       : 0;
        case UiUnitActionType::FortifyUntilHealed:
            // FortifyUntilHealed only moves to the second page if Fortify is the current action.
            return (unit.isFortified() && !view::isActionUntilHealed(unit)) ? 1 : 0;
        case UiUnitActionType::Explore:
            return view::isCivilian(unit) ? 1 : 0;
        default:
            return descriptorOf(actionType).defaultPage;
    }
}

std::optional<UiUnitActionType> UiUnitActionTypeUtil::forType(models::UnitActionType logicType) {
    static const std::unordered_map<models::UnitActionType, UiUnitActionType> kByType = [] {
        std::unordered_map<models::UnitActionType, UiUnitActionType> map;
        for (const auto& desc : descriptors()) {
            if (desc.logicType.has_value()) {
                map.emplace(*desc.logicType, desc.uiType);
            }
        }
        return map;
    }();
    auto it = kByType.find(logicType);
    if (it == kByType.end()) {
        return std::nullopt;
    }
    return it->second;
}

UiUnitActionType UiUnitActionTypeUtil::of(models::UnitActionType logicType) {
    if (auto found = forType(logicType); found.has_value()) {
        return *found;
    }
    throw std::logic_error(
        "UiUnitActionType is missing an entry for " + models::UnitActionTypeUtil::name(logicType));
}

UiUnitActionType UiUnitActionTypeUtil::valueOf(std::string_view enumName) {
    if (auto found = safeValueOf(enumName); found.has_value()) {
        return *found;
    }
    throw std::invalid_argument("Unknown UiUnitActionType: " + std::string(enumName));
}

std::optional<UiUnitActionType> UiUnitActionTypeUtil::safeValueOf(std::string_view enumName) {
    for (const auto& desc : descriptors()) {
        if (desc.name == enumName) {
            return desc.uiType;
        }
    }
    return std::nullopt;
}

void UiUnitActionTypeUtil::registerRuntimeHooks() {
    auto upgradeMenuHooks = popups::UnitUpgradeMenu::getRuntimeHooks();
    if (!upgradeMenuHooks.getUpgradeSound) {
        upgradeMenuHooks.getUpgradeSound = []() {
            return uncivSound(UiUnitActionType::Upgrade);
        };
    }
    popups::UnitUpgradeMenu::setRuntimeHooks(std::move(upgradeMenuHooks));
}

std::ostream& operator<<(std::ostream& os, UiUnitActionType actionType) {
    return os << UiUnitActionTypeUtil::name(actionType);
}

// ============================================================================
// UiUnitAction
// ============================================================================

UiUnitAction::UiUnitAction(
    UiUnitActionType uiTypeVal,
    std::optional<float> useFrequencyVal,
    std::optional<std::string> titleVal,
    bool isCurrentActionVal,
    std::optional<models::UncivSound> uncivSoundVal,
    std::optional<view::UnitActionView> unitActionVal,
    std::optional<models::UnitActionConfirmation> confirmationVal,
    std::function<void()> actionVal)
    : uiType(uiTypeVal),
      useFrequency(useFrequencyVal.value_or(UiUnitActionTypeUtil::defaultUseFrequency(uiTypeVal))),
      title(titleVal.has_value() ? std::move(*titleVal) : UiUnitActionTypeUtil::value(uiTypeVal)),
      isCurrentAction(isCurrentActionVal),
      uncivSound(uncivSoundVal.has_value()
                     ? std::move(*uncivSoundVal)
                     : UiUnitActionTypeUtil::uncivSound(uiTypeVal)),
      unitAction(std::move(unitActionVal)),
      confirmation(std::move(confirmationVal)),
      action(std::move(actionVal)) {}

UiUnitAction::UiUnitAction(UiUnitActionType uiTypeVal, std::function<void()> actionVal)
    : UiUnitAction(uiTypeVal,
                   std::nullopt,
                   std::nullopt,
                   false,
                   std::nullopt,
                   std::nullopt,
                   std::nullopt,
                   std::move(actionVal)) {}

UiUnitAction::UiUnitAction(const view::MapUnitView& unit,
                           const view::UnitActionView& unitActionView)
    : UiUnitAction(
          UiUnitActionTypeUtil::of(unitActionView.type),
          UiUnitActionTypeUtil::getUseFrequency(
              UiUnitActionTypeUtil::of(unitActionView.type), unit, &unitActionView),
          unitActionView.title,
          unitActionView.isCurrentAction,
          std::nullopt,
          unitActionView,
          unitActionView.confirmation,
          unitActionView.available
              ? std::function<void()>([unitCopy = unit,
                                       actionType = unitActionView.type,
                                       actionId = unitActionView.id]() mutable {
                    unitCopy.tryInvokeUnitAction(actionType, actionId);
                })
              : std::function<void()>{}) {}

std::shared_ptr<gdx::Actor> UiUnitAction::getIcon(float size) const {
    if (auto getter = UiUnitActionTypeUtil::imageGetter(uiType); getter) {
        return getter();
    }

    // For TriggerUnique, the id is the unique's text.
    std::optional<models::ruleset::unique::Unique> associatedUnique;
    if (uiType == UiUnitActionType::TriggerUnique &&
        unitAction.has_value() &&
        unitAction->id.has_value()) {
        associatedUnique.emplace(*unitAction->id);
    }

    using models::ruleset::unique::UniqueType;
    switch (uiType) {
        case UiUnitActionType::CreateImprovement: {
            const auto params = models::translations::getPlaceholderParameters(title);
            return images::ImageGetter::getImprovementPortrait(safeParam(params, 0), size);
        }
        case UiUnitActionType::SpreadReligion: {
            const auto params = models::translations::getPlaceholderParameters(title);
            const std::string& religionName = safeParam(params, 0);
            return images::ImageGetter::getReligionPortrait(
                images::ImageGetter::religionIconExists(religionName) ? religionName : "Pantheon",
                size);
        }
        case UiUnitActionType::TriggerUnique: {
            if (!associatedUnique.has_value() || !associatedUnique->type.has_value()) {
                return images::ImageGetter::getUnitActionPortrait("Star", size);
            }
            const auto& params = associatedUnique->params;
            switch (*associatedUnique->type) {
                case UniqueType::OneTimeEnterGoldenAge:
                case UniqueType::OneTimeEnterGoldenAgeTurns:
                    return images::ImageGetter::getUnitActionPortrait("StartGoldenAge", size);

                case UniqueType::GainFreeBuildings:
                case UniqueType::RemoveBuilding:
                case UniqueType::OneTimeSellBuilding:
                case UniqueType::OneTimeFreeUnit:
                case UniqueType::FreeSpecificBuildings:
                    return images::ImageGetter::getConstructionPortrait(safeParam(params, 0), size);

                case UniqueType::OneTimeAmountFreeUnits:
                    return images::ImageGetter::getConstructionPortrait(safeParam(params, 1), size);

                case UniqueType::OneTimeFreePolicy:
                case UniqueType::OneTimeAmountFreePolicies:
                case UniqueType::OneTimeAdoptPolicyOrBelief:
                case UniqueType::OneTimeRemovePolicy:
                case UniqueType::OneTimeRemovePolicyRefund:
                    return images::ImageGetter::getUnitActionPortrait("HurryPolicy", size);

                case UniqueType::OneTimeRevealEntireMap:
                case UniqueType::OneTimeRevealSpecificMapTiles:
                case UniqueType::OneTimeRevealCrudeMap:
                    return images::ImageGetter::getUnitActionPortrait("Explore", size);

                case UniqueType::OneTimeConsumeResources:
                case UniqueType::OneTimeProvideResources:
                case UniqueType::OneTimeGainResource:
                    return images::ImageGetter::getResourcePortrait(safeParam(params, 1), size);

                case UniqueType::OneTimeChangeTerrain:
                    return images::ImageGetter::getUnitActionPortrait("Transform", size);

                case UniqueType::OneTimeAddResource:
                    return images::ImageGetter::getResourcePortrait(safeParam(params, 0), size);

                case UniqueType::OneTimeRemoveResourcesFromTile:
                case UniqueType::OneTimeRemoveImprovementsFromTile:
                    return images::ImageGetter::getUnitActionPortrait("Pillage", size);

                case UniqueType::OneTimeGainPopulation:
                case UniqueType::OneTimeGainPopulationRandomCity:
                    return images::ImageGetter::getStatIcon("Population", size);

                case UniqueType::OneTimeGainStat:
                    return images::ImageGetter::getStatIcon(safeParam(params, 1), size);

                case UniqueType::OneTimeGainStatRange:
                    return images::ImageGetter::getStatIcon(safeParam(params, 2), size);

                case UniqueType::OneTimeUnitHeal:
                    return images::ImageGetter::getPromotionPortrait("Heal Instantly", size);

                case UniqueType::OneTimeUnitGainXP:
                case UniqueType::OneTimeSpiesLevelUp:
                    return images::ImageGetter::getUnitActionPortrait("Promote", size);

                case UniqueType::OneTimeUnitUpgrade:
                case UniqueType::OneTimeUnitSpecialUpgrade:
                    return images::ImageGetter::getUnitActionPortrait("Upgrade", size);

                case UniqueType::UnitsGainPromotion:
                case UniqueType::OneTimeUnitGainPromotion:
                case UniqueType::OneTimeUnitRemovePromotion:
                case UniqueType::OneTimeUnitGainStatus:
                case UniqueType::OneTimeUnitLoseStatus:
                    return images::ImageGetter::getPromotionPortrait(safeParam(params, 1), size);

                case UniqueType::OneTimeFreeBelief:
                case UniqueType::OneTimeGainPantheon:
                case UniqueType::OneTimeGainProphet:
                    return images::ImageGetter::getUnitActionPortrait("EnhanceReligion", size);

                case UniqueType::OneTimeUnitDamage:
                    return images::ImageGetter::getUnitActionPortrait("Pillage", size);

                case UniqueType::FreeStatBuildings:
                    return images::ImageGetter::getUnitActionPortrait("HurryConstruction", size);

                case UniqueType::TriggerEvent:
                    return images::ImageGetter::getUniquePortrait(safeParam(params, 0), size);

                case UniqueType::OneTimeUnitGainMovement:
                    return images::ImageGetter::getUnitActionPortrait("MoveTo", size);

                case UniqueType::OneTimeUnitLoseMovement:
                    return images::ImageGetter::getUnitActionPortrait("StopMove", size);

                case UniqueType::OneTimeUnitDestroyed:
                    return images::ImageGetter::getUnitActionPortrait("DisbandUnit", size);

                case UniqueType::OneTimeFreeTechRuins:
                case UniqueType::OneTimeAmountFreeTechs:
                case UniqueType::OneTimeFreeTech:
                    return images::ImageGetter::getUnitActionPortrait("HurryResearch", size);

                case UniqueType::OneTimeGainTechPercent:
                    return images::ImageGetter::getTechIconPortrait(safeParam(params, 1), size);

                case UniqueType::OneTimeDiscoverTech:
                    return images::ImageGetter::getTechIconPortrait(safeParam(params, 0), size);

                case UniqueType::OneTimeUnitTakeOverCityState:
                    return images::ImageGetter::getUnitActionPortrait("ConductTradeMission", size);

                default:
                    return images::ImageGetter::getUnitActionPortrait("Star", size);
            }
        }
        default:
            return images::ImageGetter::getUnitActionPortrait("Star", size);
    }
}

// ============================================================================
// UiUnitActions
// ============================================================================

std::vector<UiUnitAction> UiUnitActions::getUnitActions(const view::MapUnitView& unit) {
    const std::vector<view::UnitActionView> viewActions = unit.getActions();
    std::vector<UiUnitAction> uiOnlyActions = UiOnlyUnitActions::getUnitActions(unit);

    std::vector<UiUnitAction> result;
    result.reserve(viewActions.size() + uiOnlyActions.size());
    for (const view::UnitActionView& actionView : viewActions) {
        result.emplace_back(unit, actionView);
    }
    for (UiUnitAction& uiAction : uiOnlyActions) {
        result.push_back(std::move(uiAction));
    }
    return result;
}

int UiUnitActions::getActionDefaultPage(const view::MapUnitView& unit,
                                        UiUnitActionType uiUnitActionType) {
    return UiUnitActionTypeUtil::getPage(uiUnitActionType, unit);
}

std::pair<UiUnitAction, UiUnitAction> UiUnitActions::getPagingActions(
    const view::MapUnitView& unit, UnitActionsTable& actionsTable) {
    return UiOnlyUnitActions::getPagingActions(unit, actionsTable);
}

} // namespace unciv::ui::screens::worldscreen::unit::actions
