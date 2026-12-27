#include "unciv/ui/screens/overviewscreen/ResourcesOverviewTab.hpp"

#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/Constants.hpp"
#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/trade/Trade.hpp"
#include "unciv/logic/trade/TradeOfferType.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/ResourceType.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/UncivTooltip.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <mutex>
#include <unordered_set>
#include <utility>

namespace unciv::ui::screens::overviewscreen {

namespace {

std::mutex& resourcesTabHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

ResourcesOverviewTab::RuntimeHooks& resourcesTabHooksSlot() {
    static ResourcesOverviewTab::RuntimeHooks hooks;
    return hooks;
}

} // namespace

// ============================================================================
// ResourcesTabPersistableData
// ============================================================================

nlohmann::json ResourcesOverviewTab::ResourcesTabPersistableData::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    if (vertical) {
        j["vertical"] = true;
    }
    return j;
}

void ResourcesOverviewTab::ResourcesTabPersistableData::readFromJson(const nlohmann::json& j) {
    vertical = false;
    if (j.is_object() && j.contains("vertical") && j["vertical"].is_boolean()) {
        vertical = j["vertical"].get<bool>();
    }
}

std::shared_ptr<models::metadata::OverviewTabPersistableData>
ResourcesOverviewTab::ResourcesTabPersistableData::clone() const {
    return std::make_shared<ResourcesTabPersistableData>(vertical);
}

bool ResourcesOverviewTab::ResourcesTabPersistableData::equals(
    const models::metadata::OverviewTabPersistableData& other) const {
    if (const auto* typed = dynamic_cast<const ResourcesTabPersistableData*>(&other)) {
        return vertical == typed->vertical;
    }
    return models::metadata::OverviewTabPersistableData::equals(other);
}

// ============================================================================
// Hooks & Static Metadata
// ============================================================================

void ResourcesOverviewTab::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(resourcesTabHooksMutex());
    resourcesTabHooksSlot() = std::move(hooks);
}

ResourcesOverviewTab::RuntimeHooks ResourcesOverviewTab::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(resourcesTabHooksMutex());
    return resourcesTabHooksSlot();
}

void ResourcesOverviewTab::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(resourcesTabHooksMutex());
    resourcesTabHooksSlot() = RuntimeHooks{};
}

const std::string& ResourcesOverviewTab::originName(ExtraInfoOrigin origin) {
    static const std::string kUnimproved = "Unimproved";
    static const std::string kCelebrating = "CelebratingWLTK";
    static const std::string kDemanding = "DemandingWLTK";
    static const std::string kTradeOffer = "TradeOffer";
    static const std::string kStockpile = "Stockpile";
    switch (origin) {
        case ExtraInfoOrigin::Unimproved: return kUnimproved;
        case ExtraInfoOrigin::CelebratingWLTK: return kCelebrating;
        case ExtraInfoOrigin::DemandingWLTK: return kDemanding;
        case ExtraInfoOrigin::TradeOffer: return kTradeOffer;
        case ExtraInfoOrigin::Stockpile: return kStockpile;
    }
    return kUnimproved;
}

const std::string& ResourcesOverviewTab::horizontalCaption(ExtraInfoOrigin origin) {
    static const std::string kUnimproved = "Unimproved";
    static const std::string kCelebrating = "We Love The King Day";
    static const std::string kDemanding = "WLTK demand";
    static const std::string kTradeOffer = "Trade offer";
    static const std::string kStockpile = "Stockpiled resources";
    switch (origin) {
        case ExtraInfoOrigin::Unimproved: return kUnimproved;
        case ExtraInfoOrigin::CelebratingWLTK: return kCelebrating;
        case ExtraInfoOrigin::DemandingWLTK: return kDemanding;
        case ExtraInfoOrigin::TradeOffer: return kTradeOffer;
        case ExtraInfoOrigin::Stockpile: return kStockpile;
    }
    return kUnimproved;
}

const std::string& ResourcesOverviewTab::verticalCaption(ExtraInfoOrigin origin) {
    static const std::string kUnimproved = "Unimproved";
    static const std::string kCelebrating = "WLTK+";
    static const std::string kDemanding = "WLTK-";
    static const std::string kTradeOffer = "Trade offer";
    static const std::string kStockpile = "Stockpile";
    switch (origin) {
        case ExtraInfoOrigin::Unimproved: return kUnimproved;
        case ExtraInfoOrigin::CelebratingWLTK: return kCelebrating;
        case ExtraInfoOrigin::DemandingWLTK: return kDemanding;
        case ExtraInfoOrigin::TradeOffer: return kTradeOffer;
        case ExtraInfoOrigin::Stockpile: return kStockpile;
    }
    return kUnimproved;
}

const std::string& ResourcesOverviewTab::originTooltip(ExtraInfoOrigin origin) {
    static const std::string kUnimproved =
        "Number of tiles with this resource\nin your territory, without an\nappropriate improvement to use it";
    static const std::string kCelebrating =
        "Number of your cities celebrating\n'We Love The King Day' thanks\nto access to this resource";
    static const std::string kDemanding =
        "Number of your cities\ndemanding this resource for\n'We Love The King Day'";
    static const std::string kTradeOffer = "Resources we're offering in trades";
    static const std::string kStockpile = "The currently accumulated stockpile amount";
    switch (origin) {
        case ExtraInfoOrigin::Unimproved: return kUnimproved;
        case ExtraInfoOrigin::CelebratingWLTK: return kCelebrating;
        case ExtraInfoOrigin::DemandingWLTK: return kDemanding;
        case ExtraInfoOrigin::TradeOffer: return kTradeOffer;
        case ExtraInfoOrigin::Stockpile: return kStockpile;
    }
    return kUnimproved;
}

std::optional<ResourcesOverviewTab::ExtraInfoOrigin> ResourcesOverviewTab::safeValueOfOrigin(
    const std::string& name) {
    if (name == "Unimproved") return ExtraInfoOrigin::Unimproved;
    if (name == "CelebratingWLTK") return ExtraInfoOrigin::CelebratingWLTK;
    if (name == "DemandingWLTK") return ExtraInfoOrigin::DemandingWLTK;
    if (name == "TradeOffer") return ExtraInfoOrigin::TradeOffer;
    if (name == "Stockpile") return ExtraInfoOrigin::Stockpile;
    return std::nullopt;
}

std::shared_ptr<gdx::Group> ResourcesOverviewTab::getTurnImage(bool vertical) {
    auto image = images::ImageGetter::getImage("OtherIcons/Turn right");
    image->setColor(basescreen::BaseScreen::skinStrings.skinConfig.baseColor);
    if (vertical) {
        image->setRotation(image->getRotation() + 90.0f);
    }
    return components::extensions::surroundWithCircle(
        std::move(image), kIconSize, true, gdx::Color::LIGHT_GRAY);
}

// ============================================================================
// ResourcesOverviewTab Construction & Lifecycle
// ============================================================================

ResourcesOverviewTab::ResourcesOverviewTab(
    view::CivView viewingPlayerView,
    EmpireOverviewScreen* screen,
    std::shared_ptr<models::metadata::OverviewTabPersistableData> persistedData)
    : gdx::Table(),
      viewingPlayer(std::move(viewingPlayerView)),
      overviewScreen(screen),
      gameInfo(viewingPlayer.getCiv().gameInfo),
      turnImageH_(getTurnImage(false)),
      turnImageV_(getTurnImage(true)),
      resourceDrilldown_(viewingPlayer.getCiv().detailedCivResources),
      extraDrilldown_(getExtraDrilldown()),
      fixedContent_(std::make_shared<gdx::Table>()) {
    if (auto typed = std::dynamic_pointer_cast<ResourcesTabPersistableData>(persistedData)) {
        persistableData = std::move(typed);
    } else {
        persistableData = std::make_shared<ResourcesTabPersistableData>();
        if (persistedData) {
            persistableData->readFromJson(persistedData->toJson());
        }
    }

    // Collect distinct civ-wide non-bonus visible resources across both supply lists
    const auto& civState = viewingPlayer.getCiv().state;
    std::unordered_set<std::string> seenNames;
    auto considerList = [&](const models::ruleset::tile::ResourceSupplyList& list) {
        for (const auto& supply : list) {
            const auto& res = supply.resource;
            if (res.resourceType == models::ruleset::tile::ResourceType::Bonus) {
                continue;
            }
            if (res.hasUnique(models::ruleset::unique::UniqueType::NotShownOnWorldScreen,
                              civState)) {
                continue;
            }
            if (res.isCityWide()) {
                continue;
            }
            if (!seenNames.insert(res.name).second) {
                continue;
            }
            const models::ruleset::tile::TileResource* canonical =
                gameInfo != nullptr ? gameInfo->ruleset.tileResources.getPtr(res.name) : nullptr;
            resources_.push_back(canonical != nullptr ? canonical : &supply.resource);
        }
    };
    considerList(resourceDrilldown_);
    considerList(extraDrilldown_);

    const models::metadata::LocaleCollator collator = resolveCollator();
    std::stable_sort(
        resources_.begin(),
        resources_.end(),
        [&collator](const models::ruleset::tile::TileResource* lhs,
                    const models::ruleset::tile::TileResource* rhs) {
            const int lhsType = static_cast<int>(lhs->resourceType);
            const int rhsType = static_cast<int>(rhs->resourceType);
            if (lhsType != rhsType) {
                return lhsType < rhsType;
            }
            return collator.compare(models::translations::tr(lhs->name, /*hideIcons=*/true),
                                    models::translations::tr(rhs->name, /*hideIcons=*/true)) < 0;
        });

    origins_ = resourceDrilldown_.origins();

    for (const auto& entry : extraDrilldown_) {
        const auto originOpt = safeValueOfOrigin(entry.origin);
        if (!originOpt.has_value()) {
            continue;
        }
        if (std::find(extraOrigins_.begin(), extraOrigins_.end(), *originOpt) ==
            extraOrigins_.end()) {
            extraOrigins_.push_back(*originOpt);
        }
    }

    defaults().pad(kDefaultPad);
    top();
    fixedContent_->defaults().pad(kDefaultPad);

    components::input::onClick(*turnImageH_, [this]() {
        persistableData->vertical = true;
        update();
    });
    components::input::onClick(*turnImageV_, [this]() {
        persistableData->vertical = false;
        update();
    });

    update();
}

void ResourcesOverviewTab::activated(int index,
                                     const std::string& caption,
                                     components::widgets::TabbedPager& /*pager*/) {
    if (caption.empty()) {
        return; // Called from EmpireOverviewScreen.resume()
    }
    const auto& categories = models::metadata::allOverviewCategories();
    if (index < 0 || static_cast<std::size_t>(index) >= categories.size()) {
        return;
    }
    const auto category = categories[static_cast<std::size_t>(index)];
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.setPersistStateLast && overviewScreen != nullptr) {
        hooks.setPersistStateLast(*overviewScreen, category);
    } else if (hooks.getGame && overviewScreen != nullptr) {
        if (UncivGame* g = hooks.getGame(*overviewScreen)) {
            g->settings.overview.last = category;
        }
    } else if (UncivGame::isCurrentInitialized()) {
        UncivGame::current().settings.overview.last = category;
    }
}

std::shared_ptr<gdx::Actor> ResourcesOverviewTab::getFixedContent() {
    return fixedContent_;
}

std::optional<float> ResourcesOverviewTab::select(const std::string& /*selection*/) {
    return std::nullopt;
}

models::metadata::LocaleCollator ResourcesOverviewTab::resolveCollator() const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getGame && overviewScreen != nullptr) {
        if (UncivGame* g = hooks.getGame(*overviewScreen)) {
            return g->settings.getCollatorFromLocale();
        }
    }
    if (UncivGame::isCurrentInitialized()) {
        return UncivGame::current().settings.getCollatorFromLocale();
    }
    return models::metadata::LocaleCollator();
}

// ============================================================================
// Label & Deficit Helpers
// ============================================================================

std::shared_ptr<gdx::Label> ResourcesOverviewTab::getLabel(
    const models::ruleset::tile::ResourceSupplyList& list,
    const models::ruleset::tile::TileResource& resource,
    const std::string& origin) const {
    const auto* entry = list.get(resource, origin);
    if (entry == nullptr) {
        return nullptr;
    }
    auto label = getLabel(list, resource, origin, entry->amount);
    if (origin == originName(ExtraInfoOrigin::Unimproved)) {
        const models::ruleset::tile::TileResource* resourcePtr = &resource;
        components::input::onClick(*label, [this, resourcePtr]() {
            if (gameInfo == nullptr) {
                return;
            }
            const auto filter = [this](const logic::map::tile::Tile& tile) -> bool {
                const auto* owner = tile.getOwner();
                if (owner == nullptr) {
                    return false;
                }
                const auto& selfCiv = viewingPlayer.getCiv();
                if (owner != &selfCiv && !(owner->isCityState && owner->getAllyCiv() == &selfCiv)) {
                    return false;
                }
                return countAsUnimproved(tile);
            };
            const auto notification = gameInfo->getExploredResourcesNotification(
                viewingPlayer.getCiv(), resourcePtr, (std::numeric_limits<int>::max)(), filter);
            const RuntimeHooks hooks = getRuntimeHooks();
            if (hooks.showOneTimeNotification && overviewScreen != nullptr) {
                hooks.showOneTimeNotification(*overviewScreen, notification);
            }
        });
    }
    return label;
}

std::shared_ptr<gdx::Label> ResourcesOverviewTab::getTotalLabel(
    const models::ruleset::tile::ResourceSupplyList& list,
    const models::ruleset::tile::TileResource& resource) const {
    return getLabel(list, resource, kTotalLabel, list.sumBy(resource));
}

std::shared_ptr<gdx::Label> ResourcesOverviewTab::getLabel(
    const models::ruleset::tile::ResourceSupplyList& list,
    const models::ruleset::tile::TileResource& resource,
    const std::string& origin,
    int amount) const {
    const gdx::Color color =
        isDeficit(list, resource, origin, amount) ? gdx::Color::RED : gdx::Color::WHITE;
    const bool prependPlus =
        resource.isStockpiled() && amount >= 0 && origin != originName(ExtraInfoOrigin::Stockpile);
    const std::string text = (prependPlus ? "+" : "") + std::to_string(amount);
    return components::extensions::toLabel(text, color);
}

int ResourcesOverviewTab::getOrZero(const models::ruleset::tile::ResourceSupplyList& list,
                                    const models::ruleset::tile::TileResource& resource,
                                    const std::string& origin) {
    const auto* entry = list.get(resource, origin);
    return entry != nullptr ? entry->amount : 0;
}

bool ResourcesOverviewTab::isDeficit(const models::ruleset::tile::ResourceSupplyList& list,
                                     const models::ruleset::tile::TileResource& resource,
                                     const std::string& origin,
                                     int amount) const {
    if (resource.isStockpiled() && origin != originName(ExtraInfoOrigin::Stockpile)) {
        // Negative income will not run into deficit next turn if stockpile covers it
        return amount < -getOrZero(list, resource, originName(ExtraInfoOrigin::Stockpile));
    }
    if (origin != kTotalLabel) {
        // Consumption is only problematic if total supply is overcommitted
        return amount < 0 && list.sumBy(resource) < 0;
    }
    if (amount != 0) {
        return amount < 0;
    }
    return getOrZero(extraDrilldown_, resource, originName(ExtraInfoOrigin::DemandingWLTK)) > 0;
}

std::shared_ptr<gdx::Actor> ResourcesOverviewTab::getResourceImage(const std::string& name) const {
    auto portrait = images::ImageGetter::getResourcePortrait(name, kIconSize);
    components::input::onClick(*portrait, [this, name]() {
        if (gameInfo == nullptr) {
            return;
        }
        const auto notification =
            gameInfo->getExploredResourcesNotification(viewingPlayer.getCiv(), name);
        const RuntimeHooks hooks = getRuntimeHooks();
        if (hooks.showOneTimeNotification && overviewScreen != nullptr) {
            hooks.showOneTimeNotification(*overviewScreen, notification);
        }
    });
    return portrait;
}

std::shared_ptr<gdx::Label> ResourcesOverviewTab::getResourceNameLabel(
    const models::ruleset::tile::TileResource& resource) const {
    const bool deficit =
        isDeficit(resourceDrilldown_, resource, kTotalLabel, resourceDrilldown_.sumBy(resource));
    const gdx::Color color = deficit ? gdx::Color::RED : gdx::Color::WHITE;
    auto label = components::extensions::toLabel(
        resource.name, color, Constants::defaultFontSize, gdx::Align::left, /*hideIcons=*/true);
    const std::string link = resource.makeLink();
    components::input::onClick(*label, [this, link]() {
        const RuntimeHooks hooks = getRuntimeHooks();
        if (hooks.openCivilopedia && overviewScreen != nullptr) {
            hooks.openCivilopedia(*overviewScreen, link);
        } else {
            GUI::openCivilopedia(link);
        }
    });
    return label;
}

// ============================================================================
// Table Layout Rendering
// ============================================================================

void ResourcesOverviewTab::update() {
    clearChildren();
    clearListeners();
    fixedContent_->clearChildren();
    fixedContent_->clearListeners();
    if (persistableData->vertical) {
        updateVertical();
    } else {
        updateHorizontal();
    }
}

void ResourcesOverviewTab::updateHorizontal() {
    // First row of table has all the icons
    add(turnImageH_);
    for (const auto* resource : resources_) {
        auto img = getResourceImage(resource->name);
        components::addTooltip(*img, resource->name, 26.0f, false, gdx::Align::topRight,
                               gdx::Align::topLeft, /*hideIcons=*/true);
        add(std::move(img));
    }
    components::extensions::addSeparator(*this);

    // One detail row per origin
    for (const std::string& origin : origins_) {
        add(components::extensions::toLabel(gdx::str::removeSuffix(origin, "+"))).left();
        for (const auto* resource : resources_) {
            add(std::shared_ptr<gdx::Actor>(getLabel(resourceDrilldown_, *resource, origin)));
        }
        row();
    }
    components::extensions::pad(
        components::extensions::addSeparator(*this, gdx::Color::GRAY), 0.0f, kDefaultPad);

    // One row for the totals
    add(components::extensions::toLabel(kTotalLabel)).left();
    for (const auto* resource : resources_) {
        add(std::shared_ptr<gdx::Actor>(getTotalLabel(resourceDrilldown_, *resource)));
    }

    // Separate rows for origins not part of the totals
    if (!extraOrigins_.empty()) {
        components::extensions::addSeparator(*this);
        for (ExtraInfoOrigin origin : extraOrigins_) {
            auto captionLabel = components::extensions::toLabel(horizontalCaption(origin));
            components::addTooltip(*captionLabel, originTooltip(origin), kTooltipSize, false,
                                   gdx::Align::topRight, gdx::Align::left);
            add(std::move(captionLabel)).left();
            for (const auto* resource : resources_) {
                add(std::shared_ptr<gdx::Actor>(
                    getLabel(extraDrilldown_, *resource, originName(origin))));
            }
            row();
        }
    }
}

void ResourcesOverviewTab::updateVertical() {
    // Group origins by base name (stripping trailing "+") preserving first-seen order
    std::vector<std::pair<std::string, std::vector<std::string>>> groupedOrigins;
    for (const std::string& origin : origins_) {
        const std::string key = gdx::str::removeSuffix(origin, "+");
        auto it = std::find_if(groupedOrigins.begin(), groupedOrigins.end(),
                               [&key](const auto& entry) { return entry.first == key; });
        if (it == groupedOrigins.end()) {
            groupedOrigins.push_back({key, {origin}});
        } else {
            it->second.push_back(origin);
        }
    }

    // First row of table (in fixedContent) has all the origin labels
    fixedContent_->add(turnImageV_).size(kIconSize);
    fixedContent_->add();
    components::extensions::addSeparatorVertical(*fixedContent_, gdx::Color::GRAY).pad(0.0f);
    for (const auto& [key, group] : groupedOrigins) {
        (void)group;
        fixedContent_->add(components::extensions::toLabel(key));
    }
    fixedContent_->add(components::extensions::toLabel(kTotalLabel));
    components::extensions::addSeparatorVertical(*fixedContent_, gdx::Color::GRAY).pad(0.0f);
    for (ExtraInfoOrigin origin : extraOrigins_) {
        auto label = components::extensions::toLabel(verticalCaption(origin));
        components::addTooltip(*label, originTooltip(origin), kTooltipSize, false,
                               gdx::Align::bottom, gdx::Align::topRight);
        fixedContent_->add(std::move(label));
    }
    components::extensions::pad(
        components::extensions::addSeparator(*fixedContent_), 0.0f, kDefaultPad);

    // One detail row per resource
    for (const auto* resource : resources_) {
        add(getResourceImage(resource->name));
        add(getResourceNameLabel(*resource));
        components::extensions::addSeparatorVertical(*this, gdx::Color::GRAY).pad(0.0f);
        for (const auto& [key, group] : groupedOrigins) {
            if (group.size() == 1) {
                add(std::shared_ptr<gdx::Actor>(getLabel(resourceDrilldown_, *resource, key)));
            } else {
                auto subTable = std::make_shared<gdx::Table>();
                for (std::size_t idx = 0; idx < group.size(); ++idx) {
                    auto lbl = getLabel(resourceDrilldown_, *resource, group[idx]);
                    subTable->add(std::shared_ptr<gdx::Actor>(std::move(lbl)))
                        .padLeft(idx == 0 ? 0.0f : kDefaultPad);
                }
                add(std::move(subTable));
            }
        }
        add(std::shared_ptr<gdx::Actor>(getTotalLabel(resourceDrilldown_, *resource)));
        components::extensions::addSeparatorVertical(*this, gdx::Color::GRAY).pad(0.0f);
        for (ExtraInfoOrigin origin : extraOrigins_) {
            add(std::shared_ptr<gdx::Actor>(
                getLabel(extraDrilldown_, *resource, originName(origin))));
        }
        row();
    }

    if (resources_.empty()) {
        return; // Can happen when opening overview on turn 0 before founding a city
    }
    components::extensions::equalizeColumns({fixedContent_.get(), this});
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.resizePage && overviewScreen != nullptr) {
        hooks.resizePage(*overviewScreen, *this);
    }
}

// ============================================================================
// Extra Drilldown Collection
// ============================================================================

bool ResourcesOverviewTab::countAsUnimproved(const logic::map::tile::Tile& tile) const {
    const auto* resource = tile.getTileResource();
    if (resource == nullptr) {
        return false;
    }
    const auto& civ = viewingPlayer.getCiv();
    return civ.canSeeResource(resource) &&
           resource->resourceType != models::ruleset::tile::ResourceType::Bonus &&
           !tile.providesResources(civ);
}

models::ruleset::tile::ResourceSupplyList ResourcesOverviewTab::getExtraDrilldown() const {
    models::ruleset::tile::ResourceSupplyList newResourceSupplyList(/*keepZeroAmounts=*/true);
    if (gameInfo == nullptr) {
        return newResourceSupplyList;
    }

    const auto& civ = viewingPlayer.getCiv();
    const auto& tileResources = gameInfo->ruleset.tileResources;

    auto addUnimproved = [&](const logic::city::City& city) {
        for (const logic::map::tile::Tile* tile : city.getTiles()) {
            if (tile != nullptr && countAsUnimproved(*tile)) {
                newResourceSupplyList.add(tile->getTileResource(),
                                          originName(ExtraInfoOrigin::Unimproved));
            }
        }
    };

    // Show resources relevant to WLTK day and/or needing improvement
    for (const auto& cityPtr : civ.cities) {
        if (!cityPtr) {
            continue;
        }
        const logic::city::City& city = *cityPtr;
        if (!city.demandedResource.empty()) {
            if (const auto* wltkResource = tileResources.getPtr(city.demandedResource)) {
                if (city.isWeLoveTheKingDayActive()) {
                    newResourceSupplyList.add(*wltkResource,
                                              originName(ExtraInfoOrigin::CelebratingWLTK));
                } else {
                    newResourceSupplyList.add(*wltkResource,
                                              originName(ExtraInfoOrigin::DemandingWLTK));
                }
            }
        }
        addUnimproved(city);
    }

    for (const logic::civilization::Civilization* otherCiv : civ.getKnownCivs()) {
        if (otherCiv == nullptr) {
            continue;
        }
        // Show resources received through trade
        for (const auto& trade : otherCiv->tradeRequests) {
            if (trade.requestingCiv != civ.civID) {
                continue;
            }
            for (const auto& offer : trade.trade.theirOffers) {
                if (offer.type == logic::trade::TradeOfferType::Strategic_Resource ||
                    offer.type == logic::trade::TradeOfferType::Luxury_Resource) {
                    if (const auto* res = tileResources.getPtr(offer.name)) {
                        newResourceSupplyList.add(*res, originName(ExtraInfoOrigin::TradeOffer),
                                                  offer.amount);
                    }
                }
            }
        }

        // Show resources your city-state allies have left unimproved
        if (!otherCiv->isCityState || otherCiv->getAllyCiv() != &civ) {
            continue;
        }
        for (const auto& cityPtr : otherCiv->cities) {
            if (cityPtr) {
                addUnimproved(*cityPtr);
            }
        }
    }

    // Show unlocked strategic resources even if you have no access at all
    for (const auto& [resName, resource] : tileResources) {
        (void)resName;
        if (resource.resourceType != models::ruleset::tile::ResourceType::Strategic) {
            continue;
        }
        if (viewingPlayer.canSeeResource(resource)) {
            newResourceSupplyList.add(resource, "No source", 0);
        }
    }

    // A row for stockpiled resources if required.
    // Note viewingPlayer.detailedCivResources will NOT include stockpiles if current income is zero.
    for (const std::string& resourceName : civ.resourceStockpiles.keys()) {
        const auto* resource = tileResources.getPtr(resourceName);
        if (resource == nullptr) {
            continue;
        }
        if (resource->hasUnique(models::ruleset::unique::UniqueType::NotShownOnWorldScreen,
                                civ.state)) {
            continue;
        }
        newResourceSupplyList.add(*resource, originName(ExtraInfoOrigin::Stockpile),
                                  civ.getResourceAmount(*resource));
    }

    return newResourceSupplyList;
}

} // namespace unciv::ui::screens::overviewscreen
