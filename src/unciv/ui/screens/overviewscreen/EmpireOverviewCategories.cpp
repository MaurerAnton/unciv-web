#include "unciv/ui/screens/overviewscreen/EmpireOverviewCategories.hpp"

#include "gdx/Scene2D.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"
#include "unciv/logic/trade/Trade.hpp"
#include "unciv/models/ruleset/tile/ResourceType.hpp"
#include "unciv/ui/screens/overviewscreen/CityOverviewTab.hpp"
#include "unciv/ui/screens/overviewscreen/EmpireOverviewScreen.hpp"
#include "unciv/ui/screens/overviewscreen/GlobalPoliticsOverviewTable.hpp"
#include "unciv/ui/screens/overviewscreen/InternationalProjectsOverviewTab.hpp"
#include "unciv/ui/screens/overviewscreen/NotificationsOverviewTable.hpp"
#include "unciv/ui/screens/overviewscreen/ReligionOverviewTab.hpp"

#include <mutex>
#include <utility>

namespace unciv::ui::screens::overviewscreen {

namespace {

std::mutex& categoriesHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

EmpireOverviewCategoriesUtil::RuntimeHooks& categoriesHooksStorage() {
    static EmpireOverviewCategoriesUtil::RuntimeHooks hooks;
    return hooks;
}

} // namespace

const std::array<EmpireOverviewCategories, EMPIRE_OVERVIEW_CATEGORIES_COUNT>&
EmpireOverviewCategoriesUtil::entries() {
    static const std::array<EmpireOverviewCategories, EMPIRE_OVERVIEW_CATEGORIES_COUNT> kEntries = {
        EmpireOverviewCategories::Cities,
        EmpireOverviewCategories::Stats,
        EmpireOverviewCategories::Trades,
        EmpireOverviewCategories::Units,
        EmpireOverviewCategories::Politics,
        EmpireOverviewCategories::Resources,
        EmpireOverviewCategories::Religion,
        EmpireOverviewCategories::Wonders,
        EmpireOverviewCategories::Projects,
        EmpireOverviewCategories::Notifications
    };
    return kEntries;
}

const std::array<EmpireOverviewCategories, EMPIRE_OVERVIEW_CATEGORIES_COUNT>&
EmpireOverviewCategoriesUtil::values() {
    return entries();
}

const std::string& EmpireOverviewCategoriesUtil::name(EmpireOverviewCategories category) {
    return models::metadata::overviewCategoryName(toOverviewCategory(category));
}

int EmpireOverviewCategoriesUtil::ordinal(EmpireOverviewCategories category) noexcept {
    return static_cast<int>(category);
}

std::optional<EmpireOverviewCategories> EmpireOverviewCategoriesUtil::fromName(
    std::string_view categoryName) {
    if (const auto parsed = models::metadata::overviewCategoryFromName(categoryName)) {
        return fromOverviewCategory(*parsed);
    }
    return std::nullopt;
}

const std::string& EmpireOverviewCategoriesUtil::iconName(EmpireOverviewCategories category) {
    static const std::string kCities = "OtherIcons/Cities";
    static const std::string kStats = "StatIcons/Gold";
    static const std::string kTrades = "StatIcons/Acquire";
    static const std::string kUnits = "OtherIcons/Shield";
    static const std::string kPolitics = "OtherIcons/Politics";
    static const std::string kResources = "StatIcons/Happiness";
    static const std::string kReligion = "StatIcons/Faith";
    static const std::string kWonders = "OtherIcons/Wonders";
    static const std::string kProjects = "OtherIcons/InternationalProjects";
    static const std::string kNotifications = "OtherIcons/Notifications";

    switch (category) {
        case EmpireOverviewCategories::Cities: return kCities;
        case EmpireOverviewCategories::Stats: return kStats;
        case EmpireOverviewCategories::Trades: return kTrades;
        case EmpireOverviewCategories::Units: return kUnits;
        case EmpireOverviewCategories::Politics: return kPolitics;
        case EmpireOverviewCategories::Resources: return kResources;
        case EmpireOverviewCategories::Religion: return kReligion;
        case EmpireOverviewCategories::Wonders: return kWonders;
        case EmpireOverviewCategories::Projects: return kProjects;
        case EmpireOverviewCategories::Notifications: return kNotifications;
    }
    return kCities;
}

components::input::KeyCharAndCode EmpireOverviewCategoriesUtil::shortcutKey(
    EmpireOverviewCategories category) {
    switch (category) {
        case EmpireOverviewCategories::Cities: return components::input::KeyCharAndCode('C');
        case EmpireOverviewCategories::Stats: return components::input::KeyCharAndCode('S');
        case EmpireOverviewCategories::Trades: return components::input::KeyCharAndCode('T');
        case EmpireOverviewCategories::Units: return components::input::KeyCharAndCode('U');
        case EmpireOverviewCategories::Politics: return components::input::KeyCharAndCode('P');
        case EmpireOverviewCategories::Resources: return components::input::KeyCharAndCode('R');
        case EmpireOverviewCategories::Religion: return components::input::KeyCharAndCode('F');
        case EmpireOverviewCategories::Wonders: return components::input::KeyCharAndCode('W');
        case EmpireOverviewCategories::Projects: return components::input::KeyCharAndCode('I');
        case EmpireOverviewCategories::Notifications: return components::input::KeyCharAndCode('N');
    }
    return components::input::KeyCharAndCode::UNKNOWN;
}

int EmpireOverviewCategoriesUtil::scrollAlign(EmpireOverviewCategories category) noexcept {
    switch (category) {
        case EmpireOverviewCategories::Cities:
        case EmpireOverviewCategories::Units:
        case EmpireOverviewCategories::Resources:
            return gdx::Align::topLeft;
        case EmpireOverviewCategories::Stats:
        case EmpireOverviewCategories::Trades:
        case EmpireOverviewCategories::Politics:
        case EmpireOverviewCategories::Religion:
        case EmpireOverviewCategories::Wonders:
        case EmpireOverviewCategories::Projects:
        case EmpireOverviewCategories::Notifications:
            return gdx::Align::top;
    }
    return gdx::Align::top;
}

std::shared_ptr<EmpireOverviewTab> EmpireOverviewCategoriesUtil::createTab(
    EmpireOverviewCategories category,
    const view::CivView& viewingPlayer,
    EmpireOverviewScreen& overviewScreen,
    std::shared_ptr<EmpireOverviewTabPersistableData> persistedData) {
    const RuntimeHooks hooks = getRuntimeHooks();
    switch (category) {
        case EmpireOverviewCategories::Cities:
            return std::make_shared<CityOverviewTab>(
                viewingPlayer, overviewScreen, std::move(persistedData));
        case EmpireOverviewCategories::Stats:
            if (hooks.createStatsTab) {
                return hooks.createStatsTab(
                    viewingPlayer, overviewScreen, std::move(persistedData));
            }
            return nullptr;
        case EmpireOverviewCategories::Trades:
            if (hooks.createTradesTab) {
                return hooks.createTradesTab(
                    viewingPlayer, overviewScreen, std::move(persistedData));
            }
            return nullptr;
        case EmpireOverviewCategories::Units:
            if (hooks.createUnitTab) {
                return hooks.createUnitTab(
                    viewingPlayer, overviewScreen, std::move(persistedData));
            }
            return nullptr;
        case EmpireOverviewCategories::Politics:
            return std::make_shared<GlobalPoliticsOverviewTable>(
                viewingPlayer, overviewScreen, std::move(persistedData));
        case EmpireOverviewCategories::Resources:
            if (hooks.createResourcesTab) {
                return hooks.createResourcesTab(
                    viewingPlayer, overviewScreen, std::move(persistedData));
            }
            return nullptr;
        case EmpireOverviewCategories::Religion:
            return std::make_shared<ReligionOverviewTab>(
                viewingPlayer, overviewScreen, std::move(persistedData));
        case EmpireOverviewCategories::Wonders:
            if (hooks.createWonderTab) {
                return hooks.createWonderTab(
                    viewingPlayer, overviewScreen, std::move(persistedData));
            }
            return nullptr;
        case EmpireOverviewCategories::Projects:
            return std::make_shared<InternationalProjectsOverviewTab>(
                viewingPlayer, overviewScreen);
        case EmpireOverviewCategories::Notifications:
            return std::make_shared<NotificationsOverviewTable>(
                viewingPlayer, overviewScreen, std::move(persistedData));
    }
    return nullptr;
}

bool EmpireOverviewCategoriesUtil::showDisabled(EmpireOverviewCategories category,
                                                const view::CivView& viewingPlayer) {
    const logic::civilization::Civilization& civ = viewingPlayer.getCiv();
    switch (category) {
        case EmpireOverviewCategories::Cities:
            return civ.cities.empty();
        case EmpireOverviewCategories::Stats:
            return viewingPlayer.isSpectator();
        case EmpireOverviewCategories::Trades: {
            for (const auto& [civId, diplomacyManager] : civ.diplomacy) {
                (void)civId;
                if (!diplomacyManager.trades.empty()) {
                    return false;
                }
            }
            for (const auto& [civId, diplomacyManager] : civ.diplomacy) {
                (void)civId;
                const logic::civilization::Civilization* otherCiv =
                    diplomacyManager.getOtherCivOrNull();
                if (otherCiv == nullptr) {
                    continue;
                }
                for (const logic::trade::TradeRequest& req : otherCiv->tradeRequests) {
                    if (req.requestingCiv == civ.civID) {
                        return false;
                    }
                }
            }
            return true;
        }
        case EmpireOverviewCategories::Units:
            return civ.units.getCivUnits().empty();
        case EmpireOverviewCategories::Politics:
            return civ.diplomacy.empty();
        case EmpireOverviewCategories::Resources: {
            for (const auto& supply : civ.detailedCivResources.entries()) {
                if (supply.resource.resourceType != models::ruleset::tile::ResourceType::Bonus) {
                    return false;
                }
            }
            return true;
        }
        case EmpireOverviewCategories::Wonders:
            return civ.naturalWonders.empty() && civ.cities.empty();
        case EmpireOverviewCategories::Notifications:
            return civ.notifications.empty() && civ.notificationsLog.empty();
        case EmpireOverviewCategories::Religion:
        case EmpireOverviewCategories::Projects:
            return false;
    }
    return false;
}

EmpireOverviewTabState EmpireOverviewCategoriesUtil::testState(
    EmpireOverviewCategories category,
    const view::CivView& viewingPlayer) {
    const logic::civilization::Civilization& civ = viewingPlayer.getCiv();
    switch (category) {
        case EmpireOverviewCategories::Religion: {
            if (civ.gameInfo == nullptr || !civ.gameInfo->isReligionEnabled()) {
                return EmpireOverviewTabState::Hidden;
            }
            if (civ.gameInfo->religions.empty()) {
                return EmpireOverviewTabState::Disabled;
            }
            return EmpireOverviewTabState::Normal;
        }
        case EmpireOverviewCategories::Projects: {
            if (civ.gameInfo == nullptr || civ.gameInfo->internationalProjects.empty()) {
                return EmpireOverviewTabState::Hidden;
            }
            if (!hasAvailableInternationalProjects(viewingPlayer)) {
                return EmpireOverviewTabState::Disabled;
            }
            return EmpireOverviewTabState::Normal;
        }
        default:
            return showDisabled(category, viewingPlayer)
                       ? EmpireOverviewTabState::Disabled
                       : EmpireOverviewTabState::Normal;
    }
}

std::optional<models::metadata::OverviewCategory>
EmpireOverviewCategoriesUtil::persistDataCategory(EmpireOverviewCategories category) noexcept {
    switch (category) {
        case EmpireOverviewCategories::Cities:
            return models::metadata::OverviewCategory::Cities;
        case EmpireOverviewCategories::Units:
            return models::metadata::OverviewCategory::Units;
        case EmpireOverviewCategories::Politics:
            return models::metadata::OverviewCategory::Politics;
        case EmpireOverviewCategories::Resources:
            return models::metadata::OverviewCategory::Resources;
        case EmpireOverviewCategories::Stats:
        case EmpireOverviewCategories::Trades:
        case EmpireOverviewCategories::Religion:
        case EmpireOverviewCategories::Wonders:
        case EmpireOverviewCategories::Projects:
        case EmpireOverviewCategories::Notifications:
            return std::nullopt;
    }
    return std::nullopt;
}

models::metadata::OverviewCategory EmpireOverviewCategoriesUtil::toOverviewCategory(
    EmpireOverviewCategories category) noexcept {
    switch (category) {
        case EmpireOverviewCategories::Cities:
            return models::metadata::OverviewCategory::Cities;
        case EmpireOverviewCategories::Stats:
            return models::metadata::OverviewCategory::Stats;
        case EmpireOverviewCategories::Trades:
            return models::metadata::OverviewCategory::Trades;
        case EmpireOverviewCategories::Units:
            return models::metadata::OverviewCategory::Units;
        case EmpireOverviewCategories::Politics:
            return models::metadata::OverviewCategory::Politics;
        case EmpireOverviewCategories::Resources:
            return models::metadata::OverviewCategory::Resources;
        case EmpireOverviewCategories::Religion:
            return models::metadata::OverviewCategory::Religion;
        case EmpireOverviewCategories::Wonders:
            return models::metadata::OverviewCategory::Wonders;
        case EmpireOverviewCategories::Projects:
            return models::metadata::OverviewCategory::Projects;
        case EmpireOverviewCategories::Notifications:
            return models::metadata::OverviewCategory::Notifications;
    }
    return models::metadata::OverviewCategory::Cities;
}

EmpireOverviewCategories EmpireOverviewCategoriesUtil::fromOverviewCategory(
    models::metadata::OverviewCategory category) noexcept {
    switch (category) {
        case models::metadata::OverviewCategory::Cities:
            return EmpireOverviewCategories::Cities;
        case models::metadata::OverviewCategory::Stats:
            return EmpireOverviewCategories::Stats;
        case models::metadata::OverviewCategory::Trades:
            return EmpireOverviewCategories::Trades;
        case models::metadata::OverviewCategory::Units:
            return EmpireOverviewCategories::Units;
        case models::metadata::OverviewCategory::Politics:
            return EmpireOverviewCategories::Politics;
        case models::metadata::OverviewCategory::Resources:
            return EmpireOverviewCategories::Resources;
        case models::metadata::OverviewCategory::Religion:
            return EmpireOverviewCategories::Religion;
        case models::metadata::OverviewCategory::Wonders:
            return EmpireOverviewCategories::Wonders;
        case models::metadata::OverviewCategory::Projects:
            return EmpireOverviewCategories::Projects;
        case models::metadata::OverviewCategory::Notifications:
            return EmpireOverviewCategories::Notifications;
    }
    return EmpireOverviewCategories::Cities;
}

void EmpireOverviewCategoriesUtil::ensurePersistableDeserializersRegistered() {
    static std::once_flag onceFlag;
    std::call_once(onceFlag, []() {
        models::metadata::OverviewPersistableData::registerCategoryDeserializer(
            models::metadata::OverviewCategory::Cities,
            [](const nlohmann::json& j)
                -> std::shared_ptr<models::metadata::OverviewTabPersistableData> {
                return CityOverviewTab::CityTabPersistableData::fromJson(j);
            });
        models::metadata::OverviewPersistableData::registerCategoryDeserializer(
            models::metadata::OverviewCategory::Politics,
            [](const nlohmann::json& j)
                -> std::shared_ptr<models::metadata::OverviewTabPersistableData> {
                return GlobalPoliticsOverviewTable::DiplomacyTabPersistableData::fromJson(j);
            });
    });
}

void EmpireOverviewCategoriesUtil::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(categoriesHooksMutex());
    categoriesHooksStorage() = std::move(hooks);
}

EmpireOverviewCategoriesUtil::RuntimeHooks EmpireOverviewCategoriesUtil::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(categoriesHooksMutex());
    return categoriesHooksStorage();
}

void EmpireOverviewCategoriesUtil::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(categoriesHooksMutex());
    categoriesHooksStorage() = RuntimeHooks{};
}

} // namespace unciv::ui::screens::overviewscreen
