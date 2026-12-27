#include "unciv/ui/screens/overviewscreen/CityOverviewTabColumn.hpp"

#include "gdx/Graphics.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/battle/CityCombatant.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/city/CityConstructions.hpp"
#include "unciv/logic/city/CityResources.hpp"
#include "unciv/logic/city/CityStats.hpp"
#include "unciv/logic/city/managers/CityPopulationManager.hpp"
#include "unciv/logic/city/managers/CityReligionManager.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/managers/ReligionManager.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/models/Religion.hpp"
#include "unciv/models/ruleset/PerpetualConstruction.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/ResourceSupplyList.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/UncivTooltip.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/extensions/ViewExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/images/Portrait.hpp"
#include "unciv/ui/screens/overviewscreen/EmpireOverviewCategories.hpp"
#include "unciv/ui/screens/overviewscreen/EmpireOverviewScreen.hpp"

#include <cmath>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::ui::screens::overviewscreen {

namespace {

std::mutex& cityColumnHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

CityOverviewTabColumn::RuntimeHooks& cityColumnHooksStorage() {
    static CityOverviewTabColumn::RuntimeHooks hooks;
    return hooks;
}

int kotlinRoundToInt(float value) {
    if (std::isnan(value)) {
        return 0;
    }
    if (value >= static_cast<float>((std::numeric_limits<int>::max)())) {
        return (std::numeric_limits<int>::max)();
    }
    if (value <= static_cast<float>((std::numeric_limits<int>::min)())) {
        return (std::numeric_limits<int>::min)();
    }
    return static_cast<int>(std::floor(value + 0.5f));
}

} // namespace

// ============================================================================
// CityOverviewColumnProvider
// ============================================================================

std::string CityOverviewColumnProvider::sortDirectionName(GridSortDirection dir) {
    switch (dir) {
        case GridSortDirection::None: return "None";
        case GridSortDirection::Ascending: return "Ascending";
        case GridSortDirection::Descending: return "Descending";
    }
    return "None";
}

CityOverviewColumnProvider::GridSortDirection CityOverviewColumnProvider::sortDirectionFromName(
    std::string_view name) {
    if (name == "None") return GridSortDirection::None;
    if (name == "Ascending") return GridSortDirection::Ascending;
    if (name == "Descending") return GridSortDirection::Descending;
    throw std::invalid_argument("Unknown SortDirection: " + std::string(name));
}

// ============================================================================
// CityOverviewTabColumn::CityWideResourceColumn
// ============================================================================

CityOverviewTabColumn::CityWideResourceColumn::CityWideResourceColumn(
    models::ruleset::tile::TileResource resourceVal)
    : resource(std::move(resourceVal)) {}

std::string CityOverviewTabColumn::CityWideResourceColumn::columnId() const {
    return "CityWideResourceColumn:" + resource.name;
}

std::string CityOverviewTabColumn::CityWideResourceColumn::headerTip() const {
    return models::translations::tr(resource.name);
}

int CityOverviewTabColumn::CityWideResourceColumn::align() const {
    return gdx::Align::center;
}

bool CityOverviewTabColumn::CityWideResourceColumn::fillX() const {
    return false;
}

bool CityOverviewTabColumn::CityWideResourceColumn::expandX() const {
    return false;
}

bool CityOverviewTabColumn::CityWideResourceColumn::equalizeHeight() const {
    return false;
}

CityOverviewColumnProvider::SortDirection
CityOverviewTabColumn::CityWideResourceColumn::defaultSort() const {
    return SortDirection::Descending;
}

std::shared_ptr<gdx::Actor> CityOverviewTabColumn::CityWideResourceColumn::getHeaderActor(
    float iconSize) const {
    return images::ImageGetter::getResourcePortrait(resource.name, iconSize);
}

int CityOverviewTabColumn::CityWideResourceColumn::getEntryValue(
    logic::city::City* const& item) const {
    if (item == nullptr) {
        return 0;
    }
    // Resource supply
    int supplySum = 0;
    const auto available = logic::city::CityResources::getCityResourcesAvailableToCity(*item);
    for (const auto& supply : available.entries()) {
        if (supply.resource == resource) {
            supplySum += supply.amount;
        }
    }
    // Resource stockpile
    return supplySum + item->resourceStockpiles.get(resource.name);
}

std::vector<CityOverviewColumnProviderPtr> CityOverviewTabColumn::CityWideResourceColumn::getColumns(
    const logic::civilization::Civilization& viewingPlayer) {
    std::vector<CityOverviewColumnProviderPtr> result;
    if (viewingPlayer.gameInfo == nullptr) {
        return result;
    }
    for (const auto& [resName, tileResource] : viewingPlayer.gameInfo->ruleset.tileResources) {
        (void)resName;
        if (!tileResource.isCityWide()) {
            continue;
        }
        const auto hiddenUniques = tileResource.getMatchingUniques(
            models::ruleset::unique::UniqueType::NotShownOnWorldScreen, viewingPlayer.state);
        if (!hiddenUniques.empty()) {
            continue;
        }
        result.push_back(std::make_shared<CityWideResourceColumn>(tileResource));
    }
    return result;
}

// ============================================================================
// CityOverviewTabColumn
// ============================================================================

CityOverviewTabColumn::CityOverviewTabColumn(Kind kindVal)
    : kind_(kindVal),
      stat_(models::stats::StatUtil::safeValueOf(kindName(kindVal))) {}

const std::array<CityOverviewTabColumn::Kind, CityOverviewTabColumn::KIND_COUNT>&
CityOverviewTabColumn::kinds() {
    static const std::array<Kind, KIND_COUNT> kKinds = {
        Kind::CityColumn,
        Kind::Status,
        Kind::ConstructionIcon,
        Kind::Construction,
        Kind::Population,
        Kind::Food,
        Kind::Gold,
        Kind::Science,
        Kind::Production,
        Kind::Culture,
        Kind::Happiness,
        Kind::Faith,
        Kind::WLTK,
        Kind::Garrison,
        Kind::CityDefense,
        Kind::Religion
    };
    return kKinds;
}

const std::string& CityOverviewTabColumn::kindName(Kind kind) {
    static const std::string kCityColumn = "CityColumn";
    static const std::string kStatus = "Status";
    static const std::string kConstructionIcon = "ConstructionIcon";
    static const std::string kConstruction = "Construction";
    static const std::string kPopulation = "Population";
    static const std::string kFood = "Food";
    static const std::string kGold = "Gold";
    static const std::string kScience = "Science";
    static const std::string kProduction = "Production";
    static const std::string kCulture = "Culture";
    static const std::string kHappiness = "Happiness";
    static const std::string kFaith = "Faith";
    static const std::string kWLTK = "WLTK";
    static const std::string kGarrison = "Garrison";
    static const std::string kCityDefense = "CityDefense";
    static const std::string kReligion = "Religion";

    switch (kind) {
        case Kind::CityColumn: return kCityColumn;
        case Kind::Status: return kStatus;
        case Kind::ConstructionIcon: return kConstructionIcon;
        case Kind::Construction: return kConstruction;
        case Kind::Population: return kPopulation;
        case Kind::Food: return kFood;
        case Kind::Gold: return kGold;
        case Kind::Science: return kScience;
        case Kind::Production: return kProduction;
        case Kind::Culture: return kCulture;
        case Kind::Happiness: return kHappiness;
        case Kind::Faith: return kFaith;
        case Kind::WLTK: return kWLTK;
        case Kind::Garrison: return kGarrison;
        case Kind::CityDefense: return kCityDefense;
        case Kind::Religion: return kReligion;
    }
    return kCityColumn;
}

std::optional<CityOverviewTabColumn::Kind> CityOverviewTabColumn::kindFromName(
    std::string_view name) {
    for (Kind kind : kinds()) {
        if (kindName(kind) == name) {
            return kind;
        }
    }
    return std::nullopt;
}

CityOverviewColumnProviderPtr CityOverviewTabColumn::provider(Kind kind) {
    static const std::array<CityOverviewColumnProviderPtr, KIND_COUNT> kProviders = {
        CityOverviewColumnProviderPtr(new CityOverviewTabColumn(Kind::CityColumn)),
        CityOverviewColumnProviderPtr(new CityOverviewTabColumn(Kind::Status)),
        CityOverviewColumnProviderPtr(new CityOverviewTabColumn(Kind::ConstructionIcon)),
        CityOverviewColumnProviderPtr(new CityOverviewTabColumn(Kind::Construction)),
        CityOverviewColumnProviderPtr(new CityOverviewTabColumn(Kind::Population)),
        CityOverviewColumnProviderPtr(new CityOverviewTabColumn(Kind::Food)),
        CityOverviewColumnProviderPtr(new CityOverviewTabColumn(Kind::Gold)),
        CityOverviewColumnProviderPtr(new CityOverviewTabColumn(Kind::Science)),
        CityOverviewColumnProviderPtr(new CityOverviewTabColumn(Kind::Production)),
        CityOverviewColumnProviderPtr(new CityOverviewTabColumn(Kind::Culture)),
        CityOverviewColumnProviderPtr(new CityOverviewTabColumn(Kind::Happiness)),
        CityOverviewColumnProviderPtr(new CityOverviewTabColumn(Kind::Faith)),
        CityOverviewColumnProviderPtr(new CityOverviewTabColumn(Kind::WLTK)),
        CityOverviewColumnProviderPtr(new CityOverviewTabColumn(Kind::Garrison)),
        CityOverviewColumnProviderPtr(new CityOverviewTabColumn(Kind::CityDefense)),
        CityOverviewColumnProviderPtr(new CityOverviewTabColumn(Kind::Religion))
    };
    const std::size_t idx = static_cast<std::size_t>(kind);
    return idx < kProviders.size() ? kProviders[idx] : kProviders[0];
}

std::vector<CityOverviewColumnProviderPtr> CityOverviewTabColumn::getColumns(
    const logic::civilization::Civilization& viewingPlayer) {
    std::vector<CityOverviewColumnProviderPtr> columns;
    columns.reserve(KIND_COUNT + 4);
    for (Kind kind : kinds()) {
        columns.push_back(provider(kind));
    }
    auto dynamicCols = CityWideResourceColumn::getColumns(viewingPlayer);
    for (auto& col : dynamicCols) {
        columns.push_back(std::move(col));
    }
    return columns;
}

CityOverviewColumnProviderPtr CityOverviewTabColumn::findColumnById(
    const std::vector<CityOverviewColumnProviderPtr>& columns,
    std::string_view id) {
    for (const auto& col : columns) {
        if (col && col->columnId() == id) {
            return col;
        }
    }
    return nullptr;
}

std::string CityOverviewTabColumn::getCityProductionText(const logic::city::City& item) {
    const std::string currentConstructionSnapshot = item.cityConstructions.currentConstructionName();
    std::string result = models::translations::tr(currentConstructionSnapshot, true);
    if (!currentConstructionSnapshot.empty()) {
        if (const models::ruleset::PerpetualConstruction* perpetual =
                models::ruleset::PerpetualConstruction::getByName(currentConstructionSnapshot)) {
            result += perpetual->getProductionTooltip(item);
        } else {
            result += components::extensions::getTurnsToConstructionString(
                item.cityConstructions, currentConstructionSnapshot);
        }
    }
    return result;
}

const std::string& CityOverviewTabColumn::name() const {
    return kindName(kind_);
}

std::string CityOverviewTabColumn::columnId() const {
    return kindName(kind_);
}

std::string CityOverviewTabColumn::headerTip() const {
    switch (kind_) {
        case Kind::CityColumn:
            return "Name";
        case Kind::Status:
            return "Status\n(puppet, resistance or being razed)";
        case Kind::Construction:
            return "Current construction";
        case Kind::WLTK:
            return "We Love The King Day";
        case Kind::Garrison:
            return "Garrisoned by unit";
        case Kind::CityDefense:
            return "City defense";
        case Kind::Religion:
            return "Majority Religion";
        default:
            return kindName(kind_);
    }
}

int CityOverviewTabColumn::align() const {
    switch (kind_) {
        case Kind::CityColumn:
        case Kind::Construction:
            return gdx::Align::left;
        default:
            return gdx::Align::center;
    }
}

bool CityOverviewTabColumn::fillX() const {
    return kind_ == Kind::CityColumn;
}

bool CityOverviewTabColumn::expandX() const {
    return false;
}

bool CityOverviewTabColumn::equalizeHeight() const {
    return kind_ == Kind::Construction;
}

CityOverviewColumnProvider::SortDirection CityOverviewTabColumn::defaultSort() const {
    switch (kind_) {
        case Kind::CityColumn:
        case Kind::Construction:
        case Kind::WLTK:
        case Kind::Garrison:
        case Kind::CityDefense:
            return SortDirection::Ascending;
        default:
            return SortDirection::Descending;
    }
}

bool CityOverviewTabColumn::isVisible(const view::CivView& viewingPlayer) const {
    switch (kind_) {
        case Kind::Faith:
        case Kind::Religion:
            return viewingPlayer.isReligionEnabled();
        default:
            return true;
    }
}

CityOverviewColumnProvider::Comparator CityOverviewTabColumn::getComparator() const {
    switch (kind_) {
        case Kind::CityColumn:
            return [](logic::city::City* const& lhs, logic::city::City* const& rhs) -> int {
                const std::string leftName =
                    lhs != nullptr ? models::translations::tr(lhs->name, true) : std::string();
                const std::string rightName =
                    rhs != nullptr ? models::translations::tr(rhs->name, true) : std::string();
                return components::ISortableGridContentProviderCompanion::collator().compare(
                    leftName, rightName);
            };
        case Kind::Construction:
            return [](logic::city::City* const& lhs, logic::city::City* const& rhs) -> int {
                const std::string leftName =
                    lhs != nullptr
                        ? models::translations::tr(
                              lhs->cityConstructions.currentConstructionName(), true)
                        : std::string();
                const std::string rightName =
                    rhs != nullptr
                        ? models::translations::tr(
                              rhs->cityConstructions.currentConstructionName(), true)
                        : std::string();
                return components::ISortableGridContentProviderCompanion::collator().compare(
                    leftName, rightName);
            };
        case Kind::WLTK: {
            auto baseComp = BaseProvider::getComparator();
            return [baseComp = std::move(baseComp)](
                       logic::city::City* const& lhs, logic::city::City* const& rhs) -> int {
                const int primary = baseComp(lhs, rhs);
                if (primary != 0) {
                    return primary;
                }
                const std::string leftRes =
                    lhs != nullptr ? models::translations::tr(lhs->demandedResource, true)
                                   : std::string();
                const std::string rightRes =
                    rhs != nullptr ? models::translations::tr(rhs->demandedResource, true)
                                   : std::string();
                return leftRes < rightRes ? -1 : (leftRes > rightRes ? 1 : 0);
            };
        }
        case Kind::Garrison:
            return [](logic::city::City* const& lhs, logic::city::City* const& rhs) -> int {
                const auto* leftUnit = lhs != nullptr ? lhs->getGarrison() : nullptr;
                const auto* rightUnit = rhs != nullptr ? rhs->getGarrison() : nullptr;
                const std::string leftName =
                    leftUnit != nullptr ? models::translations::tr(leftUnit->name, true)
                                        : std::string();
                const std::string rightName =
                    rightUnit != nullptr ? models::translations::tr(rightUnit->name, true)
                                         : std::string();
                return components::ISortableGridContentProviderCompanion::collator().compare(
                    leftName, rightName);
            };
        case Kind::CityDefense:
            return [this](logic::city::City* const& lhs, logic::city::City* const& rhs) -> int {
                const int leftVal = getEntryValue(lhs);
                const int rightVal = getEntryValue(rhs);
                if (leftVal != rightVal) {
                    return (leftVal > rightVal) - (leftVal < rightVal);
                }
                const int leftHealth = lhs != nullptr ? lhs->getMaxHealth() : 0;
                const int rightHealth = rhs != nullptr ? rhs->getMaxHealth() : 0;
                return (leftHealth > rightHealth) - (leftHealth < rightHealth);
            };
        default:
            return BaseProvider::getComparator();
    }
}

std::shared_ptr<gdx::Actor> CityOverviewTabColumn::getHeaderActor(float iconSize) const {
    switch (kind_) {
        case Kind::CityColumn: {
            auto icon = images::ImageGetter::getImage("UnitIcons/Settler");
            icon->setColor(images::ImageGetter::charcoal());
            return components::extensions::surroundWithCircle(std::move(icon), iconSize);
        }
        case Kind::Status:
            return images::ImageGetter::getImage("OtherIcons/CityStatus");
        case Kind::ConstructionIcon:
            return nullptr;
        case Kind::Construction:
            return components::ISortableGridContentProviderCompanion::getCircledIcon(
                "OtherIcons/Settings", iconSize);
        case Kind::WLTK:
            return components::ISortableGridContentProviderCompanion::getCircledIcon(
                "OtherIcons/WLTK 2", iconSize, gdx::Color::TAN);
        case Kind::Garrison:
            return components::ISortableGridContentProviderCompanion::getCircledIcon(
                "OtherIcons/Shield", iconSize);
        case Kind::CityDefense:
            return components::ISortableGridContentProviderCompanion::getCircledIcon(
                "BuildingIcons/Walls", iconSize);
        case Kind::Religion:
            return components::ISortableGridContentProviderCompanion::getCircledIcon(
                "ReligionIcons/Religion", iconSize);
        default:
            return images::ImageGetter::getStatIcon(kindName(kind_));
    }
}

int CityOverviewTabColumn::getEntryValue(logic::city::City* const& item) const {
    if (item == nullptr) {
        return 0;
    }
    switch (kind_) {
        case Kind::CityColumn:
        case Kind::Construction:
            return 0;
        case Kind::Status:
            if (item->isBeingRazed) return 3;
            if (item->isInResistance()) return 2;
            if (item->isPuppet) return 1;
            return 0;
        case Kind::ConstructionIcon:
            return item->cityConstructions.turnsToConstruction(
                item->cityConstructions.currentConstructionName());
        case Kind::Population:
            return item->population.population;
        case Kind::Happiness: {
            float sum = 0.0f;
            for (const auto& [source, amount] : item->cityStats.happinessList) {
                (void)source;
                sum += amount;
            }
            return kotlinRoundToInt(sum);
        }
        case Kind::WLTK:
            return item->isWeLoveTheKingDayActive() ? 1 : 0;
        case Kind::Garrison:
            return item->getGarrison() != nullptr ? 1 : 0;
        case Kind::CityDefense: {
            logic::battle::CityCombatant combatant(*item);
            return combatant.getDefendingStrength();
        }
        case Kind::Religion:
            if (item->civ != nullptr && item->civ->religionManager.religion != nullptr) {
                return item->religion.getFollowersOf(item->civ->religionManager.religion->name);
            }
            return 0;
        default:
            if (!stat_.has_value()) {
                return 0;
            }
            return kotlinRoundToInt(item->cityStats.currentCityStats[*stat_]);
    }
}

std::shared_ptr<gdx::Actor> CityOverviewTabColumn::getEntryActor(
    logic::city::City* const& item,
    float iconSize,
    EmpireOverviewScreen* const& actionContext) const {
    if (item == nullptr) {
        return nullptr;
    }
    switch (kind_) {
        case Kind::CityColumn: {
            auto button = components::extensions::toTextButton(item->name, std::nullopt, true);
            logic::city::City* cityPtr = item;
            EmpireOverviewScreen* screenPtr = actionContext;
            components::input::onClick(*button, [screenPtr, cityPtr]() {
                if (screenPtr == nullptr || cityPtr == nullptr) {
                    return;
                }
                const RuntimeHooks hooks = CityOverviewTabColumn::getRuntimeHooks();
                if (hooks.openCityScreen) {
                    hooks.openCityScreen(*screenPtr, *cityPtr);
                }
            });
            return button;
        }
        case Kind::Status: {
            const char* iconPath = nullptr;
            if (item->isBeingRazed) {
                iconPath = "OtherIcons/Fire";
            } else if (item->isInResistance()) {
                iconPath = "StatIcons/Resistance";
            } else if (item->isPuppet) {
                iconPath = "OtherIcons/Puppet";
            } else {
                return nullptr;
            }
            return components::extensions::surroundWithCircle(
                images::ImageGetter::getImage(iconPath),
                iconSize * 0.7f,
                true,
                gdx::Color::CLEAR);
        }
        case Kind::ConstructionIcon: {
            const std::string construction = item->cityConstructions.currentConstructionName();
            if (construction.empty()) {
                return nullptr;
            }
            return images::ImageGetter::getConstructionPortrait(construction, iconSize * 0.8f);
        }
        case Kind::Construction:
            return components::extensions::toLabel(getCityProductionText(*item));
        case Kind::WLTK: {
            if (item->isWeLoveTheKingDayActive()) {
                auto icon = components::extensions::surroundWithCircle(
                    images::ImageGetter::getImage("OtherIcons/WLTK 1"),
                    iconSize,
                    true,
                    gdx::Color::CLEAR);
                components::UncivTooltipBase::addTooltip(
                    *icon,
                    "[" + std::to_string(item->getFlag(logic::city::CityFlags::WeLoveTheKing)) +
                        "] turns",
                    18.0f,
                    false,
                    gdx::Align::topRight,
                    gdx::Align::topLeft);
                return icon;
            }
            if (!item->demandedResource.empty()) {
                auto icon = images::ImageGetter::getResourcePortrait(
                    item->demandedResource, iconSize * 0.7f);
                components::UncivTooltipBase::addTooltip(
                    *icon,
                    "Demanding [" + item->demandedResource + "]",
                    18.0f,
                    false,
                    gdx::Align::topRight,
                    gdx::Align::topLeft);
                logic::city::City* cityPtr = item;
                EmpireOverviewScreen* screenPtr = actionContext;
                components::input::onClick(*icon, [screenPtr, cityPtr]() {
                    if (screenPtr == nullptr || cityPtr == nullptr || cityPtr->civ == nullptr ||
                        cityPtr->civ->gameInfo == nullptr) {
                        return;
                    }
                    screenPtr->showOneTimeNotification(
                        cityPtr->civ->gameInfo->getExploredResourcesNotification(
                            *cityPtr->civ, cityPtr->demandedResource));
                });
                return icon;
            }
            return nullptr;
        }
        case Kind::Garrison: {
            logic::map::mapunit::MapUnit* unit = item->getGarrison();
            if (unit == nullptr) {
                return nullptr;
            }
            const std::string unitName = unit->displayName();
            const std::string iconName =
                unit->hasBaseUnit() ? unit->getBaseUnit().getIconName() : unit->name;
            auto unitIcon = images::ImageGetter::getConstructionPortrait(iconName, iconSize * 0.7f);
            components::UncivTooltipBase::addTooltip(
                *unitIcon,
                unitName,
                18.0f,
                false,
                gdx::Align::topRight,
                gdx::Align::topLeft);
            const int unitId = unit->id;
            EmpireOverviewScreen* screenPtr = actionContext;
            components::input::onClick(*unitIcon, [screenPtr, unitId]() {
                if (screenPtr != nullptr) {
                    screenPtr->select(EmpireOverviewCategories::Units, std::to_string(unitId));
                }
            });
            return unitIcon;
        }
        case Kind::CityDefense:
            return components::extensions::toLabel(
                std::to_string(getEntryValue(item)) + "/" + std::to_string(item->getMaxHealth()));
        case Kind::Religion: {
            const models::Religion* cityReligion = item->religion.getMajorityReligion();
            if (cityReligion == nullptr) {
                return nullptr;
            }
            auto icon = images::ImageGetter::getReligionPortrait(
                cityReligion->name, iconSize * 0.7f);
            if (item->religion.religionThisIsTheHolyCityOf.has_value() &&
                *item->religion.religionThisIsTheHolyCityOf == cityReligion->name) {
                components::extensions::addCapitalIndicator(
                    *icon, 0.9f, 0.5f, 0.9f, "ReligionIcons/Holy");
            }
            return icon;
        }
        default:
            return BaseProvider::getEntryActor(item, iconSize, actionContext);
    }
}

std::shared_ptr<gdx::Actor> CityOverviewTabColumn::getTotalsActor(
    const std::vector<logic::city::City*>& items) const {
    switch (kind_) {
        case Kind::CityColumn:
            return components::extensions::toLabel("{Total} " + std::to_string(items.size()));
        case Kind::Status:
        case Kind::ConstructionIcon:
        case Kind::Construction:
        case Kind::CityDefense:
            return nullptr;
        case Kind::Religion: {
            if (items.empty() || items.front() == nullptr || items.front()->civ == nullptr) {
                return nullptr;
            }
            const models::Religion* ourReligion =
                items.front()->civ->religionManager.religion;
            if (ourReligion == nullptr) {
                return nullptr;
            }
            int faithfulCitiesCount = 0;
            for (const logic::city::City* city : items) {
                if (city == nullptr) {
                    continue;
                }
                const models::Religion* majority = city->religion.getMajorityReligion();
                if (majority != nullptr && *majority == *ourReligion) {
                    ++faithfulCitiesCount;
                }
            }
            return components::extensions::toLabel(faithfulCitiesCount);
        }
        default:
            return BaseProvider::getTotalsActor(items);
    }
}

void CityOverviewTabColumn::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(cityColumnHooksMutex());
    cityColumnHooksStorage() = std::move(hooks);
}

CityOverviewTabColumn::RuntimeHooks CityOverviewTabColumn::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(cityColumnHooksMutex());
    return cityColumnHooksStorage();
}

void CityOverviewTabColumn::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(cityColumnHooksMutex());
    cityColumnHooksStorage() = RuntimeHooks{};
}

} // namespace unciv::ui::screens::overviewscreen
