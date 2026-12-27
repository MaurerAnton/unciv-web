#include "unciv/ui/screens/cityscreen/CityStatsTable.hpp"

#include "gdx/Graphics.hpp"
#include "unciv/Constants.hpp"
#include "unciv/GUI.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/city/CityFocus.hpp"
#include "unciv/logic/city/GreatPersonPointsBreakdown.hpp"
#include "unciv/models/Religion.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/Specialist.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/models/stats/Stats.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/UncivTooltip.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/fonts/Fonts.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/images/Portrait.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/cityscreen/DetailedStatsPopup.hpp"
#include "unciv/ui/screens/cityscreen/GreatPersonPointsBreakdownPopup.hpp"
#include "unciv/ui/screens/cityscreen/SpecialistAllocationTable.hpp"
#include "unciv/view/CityView.hpp"
#include "unciv/view/CivView.hpp"

#include <algorithm>
#include <cmath>
#include <mutex>
#include <utility>
#include <vector>

namespace unciv::ui::screens::cityscreen {

namespace {

std::mutex& cityStatsTableHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

CityStatsTable::RuntimeHooks& cityStatsTableHooksSlot() {
    static CityStatsTable::RuntimeHooks hooks;
    return hooks;
}

int roundToInt(float value) {
    return static_cast<int>(std::floor(value + 0.5f));
}

std::shared_ptr<components::widgets::ExpanderTab> createFallbackCitizenManagementExpander(
    std::function<void()> onChange) {
    components::widgets::ExpanderTab::Config config;
    config.title = "{Citizen Management}";
    config.fontSize = Constants::defaultFontSize;
    config.persistenceID = std::string("CityStatsTable.CitizenManagement");
    config.startsOutOpened = false;
    config.toggleKeyName =
        components::input::KeyboardBindingUtil::name(
            components::input::KeyboardBinding::CitizenManagement);
    config.onChange = std::move(onChange);
    config.initContent = [](gdx::Table& inner) {
        inner.add(std::make_shared<gdx::Table>());
    };
    return std::make_shared<components::widgets::ExpanderTab>(std::move(config));
}

std::shared_ptr<components::widgets::ExpanderTab> createFallbackReligionInfoExpander(
    const view::CityView& cityView,
    std::function<void()> onChange) {
    const models::Religion* majorityReligion = cityView.getMajorityReligion();
    const std::string iconName =
        majorityReligion != nullptr ? majorityReligion->getIconName() : std::string("Religion");
    const std::string labelText =
        majorityReligion != nullptr ? majorityReligion->getReligionDisplayName()
                                    : std::string("None");

    components::widgets::ExpanderTab::Config config;
    config.title = "Majority Religion: [" + labelText + "]";
    config.fontSize = Constants::defaultFontSize;
    config.icon = images::ImageGetter::getReligionPortrait(iconName, 30.0f);
    config.defaultPad = 0.0f;
    config.persistenceID = std::string("CityStatsTable.Religion");
    config.startsOutOpened = false;
    config.toggleKeyName =
        components::input::KeyboardBindingUtil::name(
            components::input::KeyboardBinding::ReligionDetail);
    config.onChange = std::move(onChange);
    config.initContent = [](gdx::Table& inner) {
        auto placeholder = std::make_shared<gdx::Table>();
        placeholder->defaults().center().pad(5.0f);
        inner.add(std::move(placeholder));
    };
    return std::make_shared<components::widgets::ExpanderTab>(std::move(config));
}

} // namespace

void CityStatsTable::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(cityStatsTableHooksMutex());
    cityStatsTableHooksSlot() = std::move(hooks);
}

CityStatsTable::RuntimeHooks CityStatsTable::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(cityStatsTableHooksMutex());
    return cityStatsTableHooksSlot();
}

void CityStatsTable::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(cityStatsTableHooksMutex());
    cityStatsTableHooksSlot() = RuntimeHooks{};
}

// ============================================================================
// CityStatsTable::MiniStatsTable
// ============================================================================

CityStatsTable::MiniStatsTable::MiniStatsTable(CityStatsTable& owner, std::optional<bool> wasOpen)
    : gdx::Table(), owner_(owner) {
    // Measured before instantiating ExpanderTab, so update(wasOpen) must not touch expander_
    update(wasOpen);
    pack();
}

void CityStatsTable::MiniStatsTable::update() {
    const std::optional<bool> isOpen =
        owner_.expander_ ? std::optional<bool>(owner_.expander_->isOpen()) : std::nullopt;
    update(isOpen);
}

void CityStatsTable::MiniStatsTable::update(std::optional<bool> expanderIsOpen) {
    clearChildren();
    clearListeners();

    view::CityView* cityView = owner_.resolveCityView();
    if (cityView == nullptr) {
        return;
    }

    const gdx::Color selected =
        basescreen::BaseScreen::skin ? basescreen::BaseScreen::skin->getColor("selection")
                                     : gdx::Color::WHITE;
    const bool religionEnabled = cityView->viewingCiv().isReligionEnabled();
    const bool editable = owner_.canCityBeChanged();
    const bool cramped = owner_.isCrampedPortrait();

    for (models::stats::Stat stat : models::stats::StatUtil::entries()) {
        if (stat == models::stats::Stat::Faith && !religionEnabled) {
            continue;
        }
        const float amount = cityView->getCurrentCityStats()[stat];
        auto icon = std::make_shared<gdx::Table>();
        const logic::city::CityFocus focus = logic::city::CityFocusUtil::safeValueOf(stat);
        logic::city::CityFocus toggledFocus = focus;

        if (focus == cityView->getCityFocus()) {
            icon->add(components::extensions::surroundWithCircle(
                images::ImageGetter::getStatIcon(models::stats::StatUtil::name(stat)),
                27.0f, false, selected));
            toggledFocus = logic::city::CityFocus::NoFocus;
        } else {
            icon->add(components::extensions::surroundWithCircle(
                images::ImageGetter::getStatIcon(models::stats::StatUtil::name(stat)),
                27.0f, false, gdx::Color::CLEAR));
        }

        if (editable) {
            const auto binding =
                components::input::KeyboardBindingUtil::safeValueOf(
                    logic::city::CityFocusUtil::bindingName(toggledFocus))
                    .value_or(components::input::KeyboardBinding::None);
            components::input::onActivation(*icon, binding, [this, toggledFocus]() {
                if (view::CityView* cv = owner_.resolveCityView()) {
                    cv->trySetCityFocus(toggledFocus);
                }
                const RuntimeHooks hooks = CityStatsTable::getRuntimeHooks();
                if (hooks.updateAsync && owner_.cityScreen_ != nullptr) {
                    hooks.updateAsync(*owner_.cityScreen_);
                }
            });
        }

        add(std::move(icon)).size(27.0f).padRight(3.0f);

        float valueToDisplay = amount;
        if (stat == models::stats::Stat::Happiness) {
            float happinessSum = 0.0f;
            for (const auto& [source, val] : cityView->getHappinessList()) {
                (void)source;
                happinessSum += val;
            }
            valueToDisplay = happinessSum;
        }
        add(components::extensions::toLabel(roundToInt(valueToDisplay))).padRight(5.0f);

        if (cramped && (!expanderIsOpen.has_value() || !*expanderIsOpen) &&
            stat == models::stats::Stat::Gold) {
            row();
        }
    }
}

// ============================================================================
// CityStatsTable
// ============================================================================

CityStatsTable::CityStatsTable(CityScreen& cityScreen)
    : gdx::Table(),
      cityScreen_(&cityScreen),
      lowerTable_(std::make_shared<gdx::Table>()),
      lowerPane_(std::make_shared<components::widgets::AutoScrollPane>(lowerTable_)) {
    miniStatsTable_ = std::make_shared<MiniStatsTable>(
        *this, components::widgets::ExpanderTab::wasOpen("CityStatsTable"));

    detailedStatsButton_ = components::extensions::toTextButton("Stats");
    if (!detailedStatsButton_->getCells().empty() && detailedStatsButton_->getCells().front()) {
        detailedStatsButton_->getCells().front()->pad(10.0f);
    }
    components::input::onActivation(
        *detailedStatsButton_, components::input::KeyboardBinding::ShowStats, [this]() {
            if (cityScreen_ != nullptr) {
                auto popup = std::make_shared<DetailedStatsPopup>(*cityScreen_);
                popup->open();
            }
        });

    pad(2.0f);
    setBackground(basescreen::BaseScreen::skinStrings.getUiBackground(
        "CityScreen/CityStatsTable/Background",
        std::nullopt,
        components::extensions::colorFromRGB(194, 180, 131)));

    const bool cramped = isCrampedPortrait();
    components::widgets::ExpanderTab::Config expanderConfig;
    expanderConfig.title = "";
    expanderConfig.startsOutOpened = !cramped;
    expanderConfig.persistenceID = std::string("CityStatsTable");
    expanderConfig.defaultPad = 7.0f;
    expanderConfig.headerPad = cramped ? 7.0f : 6.0f;
    expanderConfig.topPad = 0.0f; // Remove space between miniStatsTable and detailedStatsButton
    expanderConfig.expanderWidth = miniStatsTable_->getWidth();
    expanderConfig.expanderHeight = miniStatsTable_->getHeight();
    expanderConfig.onChange = [this]() {
        const RuntimeHooks hooks = getRuntimeHooks();
        if (hooks.updateWithoutConstructionAndMap && cityScreen_ != nullptr) {
            hooks.updateWithoutConstructionAndMap(*cityScreen_);
        }
    };
    expanderConfig.initContent = [this](gdx::Table& inner) {
        lowerCell_ = &inner.add(lowerPane_).grow();
    };

    expander_ = std::make_shared<components::widgets::ExpanderTab>(std::move(expanderConfig));
    expander_->headerContent->add(miniStatsTable_).growX();

    gdx::Color innerTint = images::ImageGetter::charcoal().cpy();
    innerTint.a = 0.8f;
    expander_->setBackground(basescreen::BaseScreen::skinStrings.getUiBackground(
        "CityScreen/CityStatsTable/InnerTable",
        std::nullopt,
        innerTint));
    expander_->header->setBackground(nullptr); // Make header transparent
    // Keeps header height dynamic when portrait row count changes on toggle
    expander_->setDynamicHeaderSize();
    // Do not toggle expander when clicking stat icons
    expander_->toggleOnIconOnly();

    lowerPane_->setOverscroll(false, false);
    lowerPane_->setScrollingDisabled(/*x=*/true, /*y=*/false);
    lowerTable_->defaults().space(4.0f);

    add(expander_).growX();
}

view::CityView* CityStatsTable::resolveCityView() const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getCityView && cityScreen_ != nullptr) {
        return hooks.getCityView(*cityScreen_);
    }
    return nullptr;
}

gdx::Stage* CityStatsTable::resolveStage() const {
    if (gdx::Stage* st = getStage()) {
        return st;
    }
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getStage && cityScreen_ != nullptr) {
        return hooks.getStage(*cityScreen_);
    }
    return nullptr;
}

bool CityStatsTable::canChangeState() const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.canChangeState && cityScreen_ != nullptr) {
        return hooks.canChangeState(*cityScreen_);
    }
    return false;
}

bool CityStatsTable::canCityBeChanged() const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.canCityBeChanged && cityScreen_ != nullptr) {
        return hooks.canCityBeChanged(*cityScreen_);
    }
    const view::CityView* cityView = resolveCityView();
    return canChangeState() && cityView != nullptr && !cityView->isPuppet();
}

bool CityStatsTable::isCrampedPortrait() const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.isCrampedPortrait && cityScreen_ != nullptr) {
        return hooks.isCrampedPortrait(*cityScreen_);
    }
    return false;
}

void CityStatsTable::update(float height) {
    miniStatsTable_->update();

    lowerTable_->clearChildren();
    lowerTable_->clearListeners();

    lowerTable_->add(detailedStatsButton_).row();
    addText();

    // Begin lowerTable
    addCitizenManagement();
    addGreatPersonPointInfo();

    const view::CityView* cityView = resolveCityView();
    if (cityView != nullptr) {
        if (!cityView->getMaxSpecialists().isEmpty()) {
            addSpecialistInfo();
        }
        if (!cityView->getNumberOfFollowers().empty() &&
            cityView->viewingCiv().isReligionEnabled()) {
            addReligionInfo();
        }
    }

    addBuildingsInfo();

    lowerTable_->pack();
    lowerPane_->layout();
    lowerPane_->updateVisualScroll();
    expander_->header->pack(); // Set header height accurately before setting maxHeight
    if (lowerCell_ != nullptr) {
        lowerCell_->maxHeight(height - expander_->header->getHeight() - 8.0f);
    }
    expander_->pack(); // Ensure ScrollPane is immediately scrollable without requiring a click
    pack();            // Update self last
}

void CityStatsTable::onContentResize() {
    pack();
    if (gdx::Stage* st = resolveStage()) {
        setPosition(st->getWidth() - kPosFromEdge,
                    st->getHeight() - kPosFromEdge,
                    gdx::Align::topRight);
    }
}

void CityStatsTable::addText() {
    view::CityView* cityView = resolveCityView();
    if (cityView == nullptr) {
        return;
    }

    const std::string unassignedPopString =
        models::translations::tr("{Unassigned population}: ") +
        models::translations::tr(cityView->getFreePopulation()) + "/" +
        models::translations::tr(cityView->getPopulationCount());
    auto unassignedPopLabel = components::extensions::toLabel(unassignedPopString);
    if (canChangeState()) {
        components::input::onClick(*unassignedPopLabel, [this]() {
            if (view::CityView* cv = resolveCityView()) {
                cv->tryReassignPopulation();
            }
            const RuntimeHooks hooks = getRuntimeHooks();
            if (hooks.updateAsync && cityScreen_ != nullptr) {
                hooks.updateAsync(*cityScreen_);
            }
        });
    }

    std::string turnsToExpansionString;
    if (cityView->getCurrentCityStats().culture > 0.0f && cityView->hasChoosableTiles()) {
        const int remainingCulture =
            cityView->getCultureToNextTile() - cityView->getCultureStored();
        int turnsToExpansion = static_cast<int>(
            std::ceil(static_cast<double>(remainingCulture) /
                      static_cast<double>(cityView->getCurrentCityStats().culture)));
        if (turnsToExpansion < 1) {
            turnsToExpansion = 1;
        }
        turnsToExpansionString =
            models::translations::tr("[" + std::to_string(turnsToExpansion) + "] turns to expansion");
    } else {
        turnsToExpansionString = models::translations::tr("Stopped expansion");
    }
    if (cityView->hasChoosableTiles()) {
        turnsToExpansionString += " (" + std::to_string(cityView->getCultureStored()) +
                                  components::fonts::Fonts::cultureStr + "/" +
                                  std::to_string(cityView->getCultureToNextTile()) +
                                  components::fonts::Fonts::cultureStr + ")";
    }

    std::string turnsToPopRaw;
    if (view::isStarving(*cityView)) {
        const auto turnsOpt = cityView->getNumTurnsToStarvation();
        turnsToPopRaw = "[" + (turnsOpt.has_value() ? std::to_string(*turnsOpt) : std::string("null")) +
                        "] turns to lose population";
    } else {
        const auto* currentUnit =
            cityView->getRuleset().units.getPtr(view::currentConstructionName(*cityView));
        if (currentUnit != nullptr &&
            currentUnit->hasUnique(
                models::ruleset::unique::UniqueType::ConvertFoodToProductionWhenConstructed)) {
            turnsToPopRaw = "Food converts to production";
        } else if (view::isGrowing(*cityView)) {
            const auto turnsOpt = cityView->getNumTurnsToNewPopulation();
            turnsToPopRaw =
                "[" + (turnsOpt.has_value() ? std::to_string(*turnsOpt) : std::string("null")) +
                "] turns to new population";
        } else {
            turnsToPopRaw = "Stopped population growth";
        }
    }
    std::string turnsToPopString = models::translations::tr(turnsToPopRaw);
    turnsToPopString += " (" + std::to_string(cityView->getFoodStored()) +
                        components::fonts::Fonts::foodStr + "/" +
                        std::to_string(cityView->getFoodToNextPopulation()) +
                        components::fonts::Fonts::foodStr + ")";

    lowerTable_->add(std::move(unassignedPopLabel)).row();
    lowerTable_->add(components::extensions::toLabel(turnsToExpansionString)).row();
    lowerTable_->add(components::extensions::toLabel(turnsToPopString)).row();

    auto tableWithIcons = std::make_shared<gdx::Table>(); // Each row has a SINGLE actor
    tableWithIcons->defaults().pad(2.0f);
    if (cityView->isInResistance()) {
        auto resistanceRow = std::make_shared<gdx::Table>();
        resistanceRow->add(images::ImageGetter::getImage("StatIcons/Resistance"))
            .size(20.0f)
            .padRight(2.0f);
        resistanceRow->add(components::extensions::toLabel(
            "In resistance for another [" +
            std::to_string(cityView->getFlag(logic::city::CityFlags::Resistance)) + "] turns"));
        tableWithIcons->add(std::move(resistanceRow)).row();
    }

    auto resourceTable = std::make_shared<gdx::Table>();
    // Preserve Counter<TileResource> insertion-order & zero-removal semantics without std::hash
    std::vector<std::pair<const models::ruleset::tile::TileResource*, int>> resourceCounter;
    auto addResourceCount =
        [&resourceCounter](const models::ruleset::tile::TileResource* resource, int amount) {
            if (resource == nullptr || amount == 0) {
                return;
            }
            for (auto it = resourceCounter.begin(); it != resourceCounter.end(); ++it) {
                if (it->first->name == resource->name) {
                    it->second += amount;
                    if (it->second == 0) {
                        resourceCounter.erase(it);
                    }
                    return;
                }
            }
            resourceCounter.emplace_back(resource, amount);
        };

    const auto& cityState = cityView->getState();
    const auto& rulesetResources = cityView->getRuleset().tileResources;

    // Supply
    const auto cityResources = cityView->getCityResourcesAvailableToCity();
    for (const auto& resourceSupply : cityResources) {
        if (resourceSupply.resource
                .getMatchingUniques(models::ruleset::unique::UniqueType::NotShownOnWorldScreen,
                                    cityState)
                .empty()) {
            const auto* canonical = rulesetResources.getPtr(resourceSupply.resource.name);
            addResourceCount(canonical != nullptr ? canonical : &resourceSupply.resource,
                             resourceSupply.amount);
        }
    }

    // Stockpiles
    for (const auto& [resourceName, amount] : cityView->getResourceStockpiles()) {
        const auto* resourceObj = rulesetResources.getPtr(resourceName);
        if (resourceObj == nullptr) {
            continue;
        }
        if (resourceObj
                ->getMatchingUniques(models::ruleset::unique::UniqueType::NotShownOnWorldScreen,
                                     cityState)
                .empty()) {
            addResourceCount(resourceObj, amount);
        }
    }

    for (const auto& [resource, amount] : resourceCounter) {
        if (!resource->isCityWide()) {
            continue;
        }
        auto resourceIcon = std::make_shared<gdx::Table>();
        components::addTooltip(*resourceIcon, resource->name, 26.0f, false, gdx::Align::bottom);
        const std::string link = resource->makeLink();
        components::input::onClick(*resourceIcon, [this, link]() {
            const RuntimeHooks hooks = getRuntimeHooks();
            if (hooks.openCivilopedia && cityScreen_ != nullptr) {
                hooks.openCivilopedia(*cityScreen_, link);
            } else {
                GUI::openCivilopedia(link);
            }
        });
        resourceIcon->add(images::ImageGetter::getResourcePortrait(resource->name, 20.0f))
            .padRight(5.0f);
        resourceIcon->add(components::extensions::toLabel(amount));
        gdx::Cell& cell = resourceTable->add(std::move(resourceIcon));
        // Only add right padding if it is not the last key in the counter
        if (resourceCounter.back().first->name != resource->name) {
            cell.padRight(10.0f);
        }
    }

    if (!resourceTable->getCells().empty()) {
        tableWithIcons->add(std::move(resourceTable)).row();
    }

    std::shared_ptr<gdx::Actor> wltkIcon;
    std::shared_ptr<gdx::Label> wltkLabel;
    if (cityView->isWeLoveTheKingDayActive()) {
        wltkIcon = images::ImageGetter::getStatIcon("Food");
        wltkLabel = components::extensions::toLabel(
            "We Love The King Day for another [" +
                std::to_string(cityView->getFlag(logic::city::CityFlags::WeLoveTheKing)) +
                "] turns",
            gdx::Color::LIME);
    } else if (!cityView->demandedResource().empty()) {
        wltkIcon = images::ImageGetter::getResourcePortrait(cityView->demandedResource(), 20.0f);
        wltkLabel = components::extensions::toLabel(
            "Demanding [" + cityView->demandedResource() + "]",
            gdx::Color::CORAL,
            Constants::defaultFontSize,
            gdx::Align::left,
            /*hideIcons=*/true);
    }

    if (wltkLabel) {
        auto wltkRow = std::make_shared<gdx::Table>();
        wltkRow->add(std::move(wltkIcon)).size(20.0f).padRight(5.0f);
        wltkRow->add(wltkLabel).row();
        tableWithIcons->add(std::move(wltkRow));
        components::input::onClick(*wltkLabel, [this]() {
            const RuntimeHooks hooks = getRuntimeHooks();
            if (hooks.openCivilopedia && cityScreen_ != nullptr) {
                hooks.openCivilopedia(*cityScreen_, "Tutorial/We Love The King Day");
            } else {
                GUI::openCivilopedia("Tutorial/We Love The King Day");
            }
        });
    }

    lowerTable_->add(std::move(tableWithIcons)).row();
}

void CityStatsTable::addCitizenManagement() {
    const RuntimeHooks hooks = getRuntimeHooks();
    auto onChange = [this]() { onContentResize(); };
    auto expanderTab =
        (hooks.createCitizenManagementExpander && cityScreen_ != nullptr)
            ? hooks.createCitizenManagementExpander(*cityScreen_, onChange)
            : createFallbackCitizenManagementExpander(onChange);
    lowerTable_->add(std::move(expanderTab)).growX().row();
}

void CityStatsTable::addSpecialistInfo() {
    if (cityScreen_ == nullptr) {
        return;
    }
    auto specialistTable = std::make_shared<SpecialistAllocationTable>(*cityScreen_);
    auto expanderTab = specialistTable->asExpander([this]() { onContentResize(); });
    lowerTable_->add(std::move(expanderTab)).growX().row();
}

void CityStatsTable::addReligionInfo() {
    const view::CityView* cityView = resolveCityView();
    if (cityView == nullptr) {
        return;
    }
    const RuntimeHooks hooks = getRuntimeHooks();
    auto onChange = [this]() { onContentResize(); };
    auto expanderTab =
        hooks.createReligionInfoExpander
            ? hooks.createReligionInfoExpander(*cityView, onChange)
            : createFallbackReligionInfoExpander(*cityView, onChange);
    lowerTable_->add(std::move(expanderTab)).growX().row();
}

void CityStatsTable::addBuildingsInfo() {
    const view::CityView* cityView = resolveCityView();
    if (cityView == nullptr) {
        return;
    }

    std::vector<const models::ruleset::Building*> wonders;
    std::vector<const models::ruleset::Building*> specialistBuildings;
    std::vector<const models::ruleset::Building*> otherBuildings;

    for (const models::ruleset::Building* building : cityView->getBuiltBuildings()) {
        if (building == nullptr) {
            continue;
        }
        if (building->type() != models::ruleset::Building::BuildingType::Building) {
            wonders.push_back(building);
        } else if (!building->newSpecialists().isEmpty()) {
            specialistBuildings.push_back(building);
        } else {
            otherBuildings.push_back(building);
        }
    }

    auto byName = [](const models::ruleset::Building* lhs, const models::ruleset::Building* rhs) {
        return lhs->name < rhs->name;
    };
    std::sort(wonders.begin(), wonders.end(), byName);
    std::sort(specialistBuildings.begin(), specialistBuildings.end(), byName);
    std::sort(otherBuildings.begin(), otherBuildings.end(), byName);

    auto totalTable = std::make_shared<gdx::Table>();
    addCategory(*lowerTable_, "Buildings", totalTable,
                components::input::KeyboardBinding::BuildingsDetail, /*startsOpened=*/false);

    auto makeSectionTitle = [](const std::string& title) {
        auto lbl = components::extensions::toLabel(title);
        lbl->setAlignment(gdx::Align::center);
        return lbl;
    };

    if (!specialistBuildings.empty()) {
        auto specialistBuildingsTable = std::make_shared<gdx::Table>();
        totalTable->add().row();
        components::extensions::addSeparator(*totalTable, gdx::Color::LIGHT_GRAY);
        totalTable->add(makeSectionTitle("Specialist Buildings")).growX();
        components::extensions::addSeparator(*totalTable, gdx::Color::LIGHT_GRAY);
        for (const auto* building : specialistBuildings) {
            addBuildingButton(*building, *specialistBuildingsTable);
        }
        totalTable->add(std::move(specialistBuildingsTable)).growX().right().row();
    }

    if (!wonders.empty()) {
        auto wondersTable = std::make_shared<gdx::Table>();
        components::extensions::addSeparator(*totalTable, gdx::Color::LIGHT_GRAY);
        totalTable->add(makeSectionTitle("Wonders")).growX();
        components::extensions::addSeparator(*totalTable, gdx::Color::LIGHT_GRAY);
        for (const auto* building : wonders) {
            addBuildingButton(*building, *wondersTable);
        }
        totalTable->add(std::move(wondersTable)).growX().right().row();
    }

    if (!otherBuildings.empty()) {
        auto regularBuildingsTable = std::make_shared<gdx::Table>();
        components::extensions::addSeparator(*totalTable, gdx::Color::LIGHT_GRAY);
        totalTable->add(makeSectionTitle("Other")).growX();
        components::extensions::addSeparator(*totalTable, gdx::Color::LIGHT_GRAY);
        for (const auto* building : otherBuildings) {
            addBuildingButton(*building, *regularBuildingsTable);
        }
        totalTable->add(std::move(regularBuildingsTable)).growX().right().row();
    }
}

void CityStatsTable::addBuildingButton(const models::ruleset::Building& building,
                                       gdx::Table& destinationTable) {
    const view::CityView* cityView = resolveCityView();
    if (cityView == nullptr) {
        return;
    }

    auto button = std::make_shared<gdx::Table>();
    auto info = std::make_shared<gdx::Table>();
    auto statsAndSpecialists = std::make_shared<gdx::Table>();

    auto icon = images::ImageGetter::getConstructionPortrait(building.name, 50.0f);
    const RuntimeHooks hooks = getRuntimeHooks();
    const bool isFree = (hooks.hasFreeBuilding && cityScreen_ != nullptr)
                            ? hooks.hasFreeBuilding(*cityScreen_, building)
                            : cityView->hasFreeBuilding(building);
    const std::string displayName = isFree ? ("{" + building.name + "} ({Free})") : building.name;

    info->add(components::extensions::toLabel(
                  displayName, gdx::Color::WHITE, Constants::defaultFontSize, gdx::Align::left,
                  /*hideIcons=*/true))
        .padBottom(5.0f)
        .right()
        .row();

    std::string statsText;
    const models::stats::Stats buildingStats = cityView->getBuildingStats(building);
    for (const auto& [stat, val] : buildingStats) {
        if (!statsText.empty()) {
            statsText += " ";
        }
        statsText += std::to_string(static_cast<int>(val));
        statsText += models::stats::StatUtil::character(stat);
    }
    statsAndSpecialists
        ->add(components::extensions::toLabel(statsText, gdx::Color::WHITE,
                                              Constants::defaultFontSize))
        .right();

    if (!building.newSpecialists().isEmpty()) {
        auto specialistIcons = std::make_shared<gdx::Table>();
        for (const auto& [specialistName, amount] : building.newSpecialists()) {
            const auto* specialist = cityView->getRuleset().specialists.getPtr(specialistName);
            if (specialist == nullptr) {
                continue; // Mod may not define this specialist
            }
            for (int i = 0; i < amount; ++i) {
                specialistIcons
                    ->add(images::ImageGetter::getSpecialistIcon(specialist->colorObject()))
                    .size(20.0f);
            }
        }
        statsAndSpecialists->add(std::move(specialistIcons)).right();
    }

    info->add(std::move(statsAndSpecialists)).right();

    button->add(std::move(info)).right().top().padRight(10.0f).padTop(5.0f);
    button->add(std::move(icon)).right();

    const models::ruleset::Building* buildingPtr = &building;
    components::input::onClick(*button, [this, buildingPtr]() {
        const RuntimeHooks currentHooks = getRuntimeHooks();
        if (cityScreen_ == nullptr) {
            return;
        }
        if (currentHooks.selectConstruction) {
            currentHooks.selectConstruction(*cityScreen_, *buildingPtr);
        }
        if (currentHooks.updateAsync) {
            currentHooks.updateAsync(*cityScreen_);
        }
    });

    destinationTable.add(std::move(button))
        .pad(1.0f)
        .padBottom(2.0f)
        .padTop(2.0f)
        .expandX()
        .right()
        .row();
}

std::shared_ptr<components::widgets::ExpanderTab> CityStatsTable::addCategory(
    gdx::Table& targetTable,
    const std::string& category,
    std::shared_ptr<gdx::Table> showHideTable,
    components::input::KeyboardBinding toggleKey,
    bool startsOpened) {
    components::widgets::ExpanderTab::Config config;
    config.title = category;
    config.fontSize = Constants::defaultFontSize;
    config.persistenceID = "CityInfo." + category;
    config.startsOutOpened = startsOpened;
    config.toggleKeyName = components::input::KeyboardBindingUtil::name(toggleKey);
    config.onChange = [this]() { onContentResize(); };
    config.initContent = [showHideTable = std::move(showHideTable)](gdx::Table& inner) {
        inner.add(showHideTable).fillX().right();
    };

    auto expanderTab = std::make_shared<components::widgets::ExpanderTab>(std::move(config));
    targetTable.add(expanderTab).growX().row();
    return expanderTab;
}

void CityStatsTable::addGreatPersonPointInfo() {
    const view::CityView* cityView = resolveCityView();
    if (cityView == nullptr) {
        return;
    }

    auto greatPeopleTable = std::make_shared<gdx::Table>();
    const logic::city::GreatPersonPointsBreakdown gppBreakdown =
        cityView->getGreatPersonPointsBreakdown();
    if (gppBreakdown.allNames.empty()) {
        return;
    }
    const models::Counter<std::string> greatPersonPoints = gppBreakdown.sum();

    // Iterating allNames includes Great People whose aggregate summed to zero
    for (const std::string& greatPersonName : gppBreakdown.allNames) {
        const int gppPerTurn = greatPersonPoints.get(greatPersonName);
        const auto* greatPerson = cityView->getRuleset().units.getPtr(greatPersonName);
        if (greatPerson == nullptr) {
            continue;
        }

        auto info = std::make_shared<gdx::Table>();
        info->add(components::extensions::toGroup(
                      images::ImageGetter::getUnitIcon(*greatPerson, gdx::Color::GOLD), 20.0f))
            .left()
            .padBottom(4.0f)
            .padRight(5.0f);
        info->add(components::extensions::toLabel(
                      "{" + greatPersonName + "} (+" + std::to_string(gppPerTurn) + ")",
                      gdx::Color::WHITE,
                      Constants::defaultFontSize,
                      gdx::Align::left,
                      /*hideIcons=*/true))
            .left()
            .padBottom(4.0f)
            .expandX()
            .row();

        const int gppCurrent = cityView->viewingCiv().getGreatPersonPoints(greatPersonName);
        const int gppNeeded = cityView->viewingCiv().getPointsRequiredForGreatPerson(greatPersonName);
        const float percent =
            (gppNeeded != 0) ? (static_cast<float>(gppCurrent) / static_cast<float>(gppNeeded))
                             : 0.0f;

        auto progressBar = std::make_shared<images::ImageGetter::ProgressBar>(300.0f, 25.0f, false);
        gdx::Color barBg = images::ImageGetter::charcoal().cpy();
        barBg.a = 0.8f;
        progressBar->setBackground(barBg);
        progressBar->setProgress(gdx::Color::ORANGE, percent);
        {
            auto bar = images::ImageGetter::getWhiteDot();
            bar->setColor(gdx::Color::GRAY);
            bar->setSize(progressBar->getWidth() + 5.0f, progressBar->getHeight() + 5.0f);
            components::extensions::center(*bar, *progressBar);
            progressBar->addActor(bar);
            bar->toBack();
        }
        progressBar->setLabel(gdx::Color::WHITE,
                              std::to_string(gppCurrent) + "/" + std::to_string(gppNeeded),
                              /*fontSize=*/14);

        info->add(std::move(progressBar)).colspan(2).left().expandX().row();
        components::input::onClick(*info, [this, gppBreakdown, greatPersonName]() {
            if (cityScreen_ != nullptr) {
                GreatPersonPointsBreakdownPopup::createAndOpen(
                    *cityScreen_, gppBreakdown, std::optional<std::string>(greatPersonName));
            }
        });
        greatPeopleTable->add(std::move(info)).growX().top().padBottom(10.0f);

        auto icon = images::ImageGetter::getConstructionPortrait(greatPersonName, 50.0f);
        components::input::onClick(*icon, [this, gppBreakdown]() {
            if (cityScreen_ != nullptr) {
                GreatPersonPointsBreakdownPopup::createAndOpen(
                    *cityScreen_, gppBreakdown, std::nullopt);
            }
        });
        greatPeopleTable->add(std::move(icon)).row();
    }

    addCategory(*lowerTable_, "Great People", std::move(greatPeopleTable),
                components::input::KeyboardBinding::GreatPeopleDetail);
}

} // namespace unciv::ui::screens::cityscreen
