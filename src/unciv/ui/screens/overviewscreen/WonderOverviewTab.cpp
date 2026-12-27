#include "unciv/ui/screens/overviewscreen/WonderOverviewTab.hpp"

#include "unciv/Constants.hpp"
#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/managers/quests/AssignedQuest.hpp"
#include "unciv/logic/civilization/managers/quests/QuestManager.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Quest.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tech/Era.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/tile/TerrainType.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/tilegroups/TileGroup.hpp"
#include "unciv/ui/components/tilegroups/TileSetStrings.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/utils/DebugUtils.hpp"
#include "unciv/view/TileView.hpp"

#include <algorithm>
#include <cstddef>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace unciv::ui::screens::overviewscreen {

namespace {

std::mutex& wonderInfoHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

WonderInfo::RuntimeHooks& wonderInfoHooksSlot() {
    static WonderInfo::RuntimeHooks hooks;
    return hooks;
}

std::mutex& wonderTabHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

WonderOverviewTab::RuntimeHooks& wonderTabHooksSlot() {
    static WonderOverviewTab::RuntimeHooks hooks;
    return hooks;
}

std::shared_ptr<gdx::Group> createTerrainPreviewImage(
    const models::ruleset::tile::Terrain& terrain,
    const models::ruleset::Ruleset& ruleset,
    float imageSize) {
    using models::ruleset::tile::TerrainType;
    using models::ruleset::tile::TerrainTypeUtil;

    logic::map::tile::Tile tile;
    tile.ruleset = &ruleset;

    std::string baseTerrainFromOccursOn;
    for (const std::string& occursOnName : terrain.occursOn) {
        const auto* candidate = ruleset.terrains.getPtr(occursOnName);
        if (candidate != nullptr && TerrainTypeUtil::isBaseTerrain(candidate->type)) {
            baseTerrainFromOccursOn = candidate->name;
        }
    }
    if (baseTerrainFromOccursOn.empty()) {
        for (const auto& [name, candidate] : ruleset.terrains) {
            (void)name;
            if (candidate.type == TerrainType::Land) {
                baseTerrainFromOccursOn = candidate.name;
                break;
            }
        }
    }
    if (baseTerrainFromOccursOn.empty() && !ruleset.terrains.empty()) {
        baseTerrainFromOccursOn = ruleset.terrains.begin()->first;
    }

    switch (terrain.type) {
        case TerrainType::NaturalWonder:
            tile.naturalWonder = terrain.name;
            if (terrain.turnsInto.has_value() && ruleset.terrains.contains(*terrain.turnsInto)) {
                tile.baseTerrain = *terrain.turnsInto;
            } else {
                tile.baseTerrain = baseTerrainFromOccursOn;
            }
            break;
        case TerrainType::TerrainFeature:
            tile.baseTerrain = baseTerrainFromOccursOn;
            tile.setTerrainTransients();
            tile.addTerrainFeature(terrain.name);
            break;
        default:
            tile.baseTerrain = terrain.name;
            break;
    }
    tile.setTerrainTransients();

    const float groupSize = imageSize * 36.0f / 54.0f;
    const models::metadata::GameSettings settings =
        UncivGame::isCurrentInitialized() ? UncivGame::current().settings
                                          : models::metadata::GameSettings();
    auto tileSetStrings = std::make_shared<components::tilegroups::TileSetStrings>(ruleset, settings);
    auto tileView = std::make_shared<view::TileView>(view::TileView::forSingleTile(tile));
    auto group = std::make_shared<components::tilegroups::TileGroup>(
        tileView.get(), std::move(tileSetStrings), groupSize);
    group->setUserObject(tileView);
    group->isForMapEditorIcon = true;
    group->update();
    return group;
}

} // namespace

// ============================================================================
// WonderInfo Hooks & Static Metadata
// ============================================================================

void WonderInfo::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(wonderInfoHooksMutex());
    wonderInfoHooksSlot() = std::move(hooks);
}

WonderInfo::RuntimeHooks WonderInfo::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(wonderInfoHooksMutex());
    return wonderInfoHooksSlot();
}

void WonderInfo::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(wonderInfoHooksMutex());
    wonderInfoHooksSlot() = RuntimeHooks{};
}

const std::string& WonderInfo::statusLabel(WonderStatus status) {
    static const std::string kHidden = "";
    static const std::string kUnknown = "Unknown";
    static const std::string kUnbuilt = "Not built";
    static const std::string kNotFound = "Not found";
    static const std::string kKnown = "Known";
    static const std::string kOwned = "Owned";
    switch (status) {
        case WonderStatus::Hidden: return kHidden;
        case WonderStatus::Unknown: return kUnknown;
        case WonderStatus::Unbuilt: return kUnbuilt;
        case WonderStatus::NotFound: return kNotFound;
        case WonderStatus::Known: return kKnown;
        case WonderStatus::Owned: return kOwned;
    }
    return kHidden;
}

const std::string& WonderInfo::categoryName(Category category) {
    static const std::string kWonder = "Wonder";
    static const std::string kTerrain = "Terrain";
    return category == Category::Terrain ? kTerrain : kWonder;
}

// ============================================================================
// WonderInfo::Entry
// ============================================================================

WonderInfo::Entry::Entry(std::string nameValue,
                         Category categoryValue,
                         std::string groupNameValue,
                         gdx::Color groupColorValue,
                         WonderStatus statusValue,
                         logic::civilization::Civilization* civPtr,
                         logic::city::City* cityPtr,
                         logic::map::tile::Tile* locationPtr,
                         const models::ruleset::Ruleset* rulesetPtr)
    : name(std::move(nameValue)),
      category(categoryValue),
      groupName(std::move(groupNameValue)),
      groupColor(std::move(groupColorValue)),
      status(statusValue),
      civ(civPtr),
      city(cityPtr),
      location(locationPtr),
      viewEntireMapForDebug_(utils::DebugUtils::VISIBLE_MAP),
      ruleset_(rulesetPtr) {}

std::shared_ptr<gdx::Actor> WonderInfo::Entry::getImage() const {
    if (status == WonderStatus::Unknown && !viewEntireMapForDebug_) {
        return nullptr;
    }
    const float size = (category == Category::Terrain) ? 50.0f : 45.0f;
    const RuntimeHooks hooks = WonderInfo::getRuntimeHooks();
    if (hooks.getCategoryImage) {
        return hooks.getCategoryImage(category, name, size);
    }

    if (category == Category::Wonder) {
        return images::ImageGetter::getConstructionPortrait(name, size);
    }

    const models::ruleset::Ruleset& effectiveRuleset =
        ruleset_ != nullptr ? *ruleset_ : images::ImageGetter::ruleset();
    const auto* terrain = effectiveRuleset.terrains.getPtr(name);
    if (terrain == nullptr) {
        return nullptr;
    }
    return createTerrainPreviewImage(*terrain, effectiveRuleset, size);
}

std::string WonderInfo::Entry::getNameColumn() const {
    if (viewEntireMapForDebug_) {
        return name;
    }
    if (status == WonderStatus::Unknown) {
        return statusLabel(status);
    }
    return name;
}

std::string WonderInfo::Entry::getStatusColumn() const {
    if (status != WonderStatus::Known || civ == nullptr) {
        return statusLabel(status);
    }
    return civ->civID;
}

std::string WonderInfo::Entry::getLocationColumn() const {
    if (static_cast<int>(status) <= static_cast<int>(WonderStatus::NotFound)) {
        return "";
    }
    if (location == nullptr) {
        return "";
    }
    if (location->isCityCenter() && location->getCity() != nullptr) {
        return location->getCity()->name;
    }
    if (location->getCity() != nullptr) {
        return "Near [" + location->getCity()->name + "]";
    }
    if (city != nullptr) {
        return "Somewhere around [" + city->name + "]";
    }
    if (viewEntireMapForDebug_) {
        return location->position.toPrettyString();
    }
    return "Far away";
}

std::string WonderInfo::Entry::makeLink() const {
    return categoryName(category) + "/" + name;
}

// ============================================================================
// WonderInfo::collectInfo
// ============================================================================

bool WonderInfo::shouldBeDisplayed(const logic::civilization::Civilization& viewingPlayer,
                                   const models::ruleset::Building& wonder,
                                   std::optional<int> wonderEra) {
    return !wonder.isHiddenFromCivilopedia(viewingPlayer.gameInfo) &&
           (!wonderEra.has_value() || *wonderEra <= viewingPlayer.getEraNumber());
}

bool WonderInfo::knownFromQuest(const logic::civilization::Civilization& viewingPlayer,
                                const std::string& name) {
    if (viewingPlayer.gameInfo == nullptr) {
        return false;
    }
    const std::string& findNaturalWonderName =
        models::ruleset::QuestNameUtil::value(models::ruleset::QuestName::FindNaturalWonder);
    // Your own civ's QuestManager does not track quests assigned to you by city-states
    for (const auto& civPtr : viewingPlayer.gameInfo->civilizations) {
        if (!civPtr) {
            continue;
        }
        for (const auto* quest : civPtr->questManager.getAssignedQuestsFor(viewingPlayer)) {
            if (quest != nullptr && quest->questName == findNaturalWonderName &&
                quest->data1 == name) {
                return true;
            }
        }
    }
    return false;
}

std::vector<WonderInfo::Entry> WonderInfo::collectInfo(
    logic::civilization::Civilization& viewingPlayer) const {
    std::vector<Entry> wonders;
    if (viewingPlayer.gameInfo == nullptr) {
        return wonders;
    }

    const RuntimeHooks hooks = getRuntimeHooks();
    models::metadata::LocaleCollator collator;
    if (hooks.getCollator) {
        collator = hooks.getCollator();
    } else if (UncivGame::isCurrentInitialized()) {
        collator = UncivGame::current().settings.getCollatorFromLocale();
    }

    logic::GameInfo& gameInfo = *viewingPlayer.gameInfo;
    const models::ruleset::Ruleset& ruleset = gameInfo.ruleset;

    // Maps all World Wonders by name to their era for grouping
    std::unordered_map<std::string, const models::ruleset::tech::Era*> wonderEraMap;
    std::vector<const models::ruleset::Building*> allWorldWonders;
    for (const auto& [bName, building] : ruleset.buildings) {
        (void)bName;
        if (building.type() == models::ruleset::Building::BuildingType::Wonder) {
            wonderEraMap.emplace(building.name, building.era(ruleset));
            allWorldWonders.push_back(&building);
        }
    }

    // 100 ensures wonders with no era are displayed after all eras, not before
    std::stable_sort(
        allWorldWonders.begin(),
        allWorldWonders.end(),
        [&wonderEraMap, &collator](const models::ruleset::Building* lhs,
                                   const models::ruleset::Building* rhs) {
            const auto* lhsEra = wonderEraMap[lhs->name];
            const auto* rhsEra = wonderEraMap[rhs->name];
            const int lhsEraNum = lhsEra != nullptr ? lhsEra->eraNumber : 100;
            const int rhsEraNum = rhsEra != nullptr ? rhsEra->eraNumber : 100;
            if (lhsEraNum != rhsEraNum) {
                return lhsEraNum < rhsEraNum;
            }
            return collator.compare(models::translations::tr(lhs->name, /*hideIcons=*/true),
                                    models::translations::tr(rhs->name, /*hideIcons=*/true)) < 0;
        });

    const std::size_t wonderCount = allWorldWonders.size();
    std::unordered_map<std::string, std::size_t> wonderIndexMap;
    wonderIndexMap.reserve(wonderCount);
    for (std::size_t i = 0; i < wonderCount; ++i) {
        wonderIndexMap.emplace(allWorldWonders[i]->name, i);
    }

    // Maps all Natural Wonders on the map by name to their tile
    std::unordered_map<std::string, logic::map::tile::Tile*> allNaturalsMap;
    std::vector<std::string> naturalNames;
    for (const auto& tilePtr : gameInfo.tileMap.values()) {
        if (!tilePtr || !tilePtr->isNaturalWonder() || !tilePtr->naturalWonder.has_value()) {
            continue;
        }
        const std::string& nwName = *tilePtr->naturalWonder;
        if (allNaturalsMap.find(nwName) == allNaturalsMap.end()) {
            naturalNames.push_back(nwName);
        }
        allNaturalsMap[nwName] = tilePtr.get();
    }

    std::stable_sort(
        naturalNames.begin(),
        naturalNames.end(),
        [&collator](const std::string& lhs, const std::string& rhs) {
            return collator.compare(models::translations::tr(lhs),
                                    models::translations::tr(rhs)) < 0;
        });

    const std::size_t naturalsCount = naturalNames.size();

    // Pre-populate result with Unbuilt/Hidden world wonders and Unknown natural wonders
    wonders.reserve(wonderCount + naturalsCount);
    for (std::size_t i = 0; i < wonderCount; ++i) {
        const models::ruleset::Building& wonder = *allWorldWonders[i];
        const auto* era = wonderEraMap[wonder.name];
        const std::optional<int> eraNum =
            era != nullptr ? std::optional<int>(era->eraNumber) : std::nullopt;
        const WonderStatus status =
            shouldBeDisplayed(viewingPlayer, wonder, eraNum) ? WonderStatus::Unbuilt
                                                             : WonderStatus::Hidden;
        wonders.emplace_back(
            wonder.name,
            Category::Wonder,
            era != nullptr ? era->name : std::string("Other"),
            era != nullptr ? era->getColor() : gdx::Color::WHITE,
            status,
            nullptr,
            nullptr,
            nullptr,
            &ruleset);
    }

    for (std::size_t i = 0; i < naturalsCount; ++i) {
        wonders.emplace_back(
            naturalNames[i],
            Category::Terrain,
            "Natural Wonders",
            gdx::Color::FOREST,
            WonderStatus::Unknown,
            nullptr,
            nullptr,
            nullptr,
            &ruleset);
    }

    // Populate built World Wonders across all cities
    const auto allCities = gameInfo.getCities();
    for (logic::city::City* city : allCities) {
        if (city == nullptr) {
            continue;
        }
        std::unordered_set<std::string> seenInCity;
        for (const auto* building : city->cityConstructions.getBuiltBuildings()) {
            if (building == nullptr) {
                continue;
            }
            const auto idxIt = wonderIndexMap.find(building->name);
            if (idxIt == wonderIndexMap.end() || !seenInCity.insert(building->name).second) {
                continue;
            }
            const std::size_t idx = idxIt->second;
            WonderStatus status = WonderStatus::NotFound;
            if (&viewingPlayer == city->civ) {
                status = WonderStatus::Owned;
            } else if (viewingPlayer.hasExplored(city->getCenterTile())) {
                status = WonderStatus::Known;
            }
            wonders[idx] = Entry(
                building->name,
                Category::Wonder,
                wonders[idx].groupName,
                wonders[idx].groupColor,
                status,
                city->civ,
                city,
                &city->getCenterTile(),
                &ruleset);
        }
    }

    // Populate discovered / quest-known Natural Wonders
    for (std::size_t i = 0; i < naturalsCount; ++i) {
        const std::string& name = naturalNames[i];
        logic::map::tile::Tile* tile = allNaturalsMap[name];
        if (tile == nullptr) {
            continue;
        }
        logic::civilization::Civilization* ownerCiv = tile->getOwner();
        WonderStatus status = WonderStatus::NotFound;
        if (ownerCiv == &viewingPlayer) {
            status = WonderStatus::Owned;
        } else if (std::find(viewingPlayer.naturalWonders.begin(),
                             viewingPlayer.naturalWonders.end(),
                             name) != viewingPlayer.naturalWonders.end()) {
            status = WonderStatus::Known;
        }
        if (status == WonderStatus::NotFound && !knownFromQuest(viewingPlayer, name)) {
            continue;
        }

        logic::city::City* nearestCity = nullptr;
        if (status != WonderStatus::NotFound) {
            int bestDist = 6;
            for (logic::city::City* candidate : allCities) {
                if (candidate == nullptr || candidate->civ == nullptr) {
                    continue;
                }
                const int dist = candidate->getCenterTile().aerialDistanceTo(*tile);
                if (dist <= 5 && viewingPlayer.knows(*candidate->civ) &&
                    viewingPlayer.hasExplored(candidate->getCenterTile())) {
                    if (nearestCity == nullptr || dist < bestDist) {
                        nearestCity = candidate;
                        bestDist = dist;
                    }
                }
            }
        }

        wonders[i + wonderCount] = Entry(
            name,
            Category::Terrain,
            "Natural Wonders",
            gdx::Color::FOREST,
            status,
            ownerCiv,
            nearestCity,
            tile,
            &ruleset);
    }

    return wonders;
}

// ============================================================================
// WonderOverviewTab
// ============================================================================

void WonderOverviewTab::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(wonderTabHooksMutex());
    wonderTabHooksSlot() = std::move(hooks);
}

WonderOverviewTab::RuntimeHooks WonderOverviewTab::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(wonderTabHooksMutex());
    return wonderTabHooksSlot();
}

void WonderOverviewTab::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(wonderTabHooksMutex());
    wonderTabHooksSlot() = RuntimeHooks{};
}

WonderOverviewTab::WonderOverviewTab(view::CivView viewingPlayerView, EmpireOverviewScreen* screen)
    : gdx::Table(),
      viewingPlayer(std::move(viewingPlayerView)),
      overviewScreen(screen),
      gameInfo(viewingPlayer.getCiv().gameInfo),
      persistableData(std::make_shared<models::metadata::OverviewTabPersistableData>()),
      wonders_(wonderInfo_.collectInfo(viewingPlayer.getCiv())),
      fixedContent_(std::make_shared<gdx::Table>()) {
    fixedContent_->defaults().pad(10.0f).align(gdx::Align::center);
    fixedContent_->add();
    fixedContent_->add(components::extensions::toLabel("Name"));
    fixedContent_->add(components::extensions::toLabel("Status"));
    fixedContent_->add(components::extensions::toLabel("Location"));
    fixedContent_->add().minWidth(30.0f);
    fixedContent_->row();

    top();
    defaults().pad(10.0f).align(gdx::Align::center);
    for (int i = 0; i < 5; ++i) {
        add(); // Dummies so equalizeColumns works even when the first grid row has colspan(5)
    }
    row();

    createGrid();

    components::extensions::equalizeColumns({fixedContent_.get(), this});
}

void WonderOverviewTab::activated(int index,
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
    } else if (UncivGame::isCurrentInitialized()) {
        UncivGame::current().settings.overview.last = category;
    }
}

std::shared_ptr<gdx::Actor> WonderOverviewTab::getFixedContent() {
    return fixedContent_;
}

std::optional<float> WonderOverviewTab::select(const std::string& /*selection*/) {
    return std::nullopt;
}

void WonderOverviewTab::createGrid() {
    std::string lastGroup;

    for (const auto& wonder : wonders_) {
        if (wonder.status == WonderInfo::WonderStatus::Hidden) {
            continue;
        }
        if (wonder.groupName != lastGroup) {
            lastGroup = wonder.groupName;
            auto groupRow = std::make_shared<gdx::Table>();
            groupRow->add(images::ImageGetter::getDot(wonder.groupColor)).minHeight(2.0f).growX();
            auto groupLabel = components::extensions::toLabel(lastGroup, wonder.groupColor);
            groupLabel->setAlignment(gdx::Align::right);
            groupRow->add(std::move(groupLabel)).padLeft(1.0f).right();
            add(std::move(groupRow)).fillX().colspan(5).padBottom(0.0f).row();
        }

        std::shared_ptr<gdx::Actor> image = wonder.getImage();
        if (image) {
            const std::string link = wonder.makeLink();
            components::input::onClick(*image, [this, link]() {
                const RuntimeHooks hooks = getRuntimeHooks();
                if (hooks.openCivilopedia && overviewScreen != nullptr) {
                    hooks.openCivilopedia(*overviewScreen, link);
                } else {
                    GUI::openCivilopedia(link);
                }
            });
        }
        // Terrain image padding varies slightly; enforce equal row spacing via the name cell
        add(std::move(image)).pad(0.0f, 10.0f, 0.0f, 10.0f);

        add(components::extensions::toLabel(wonder.getNameColumn(), gdx::Color::WHITE,
                                            Constants::defaultFontSize, gdx::Align::left,
                                            /*hideIcons=*/true))
            .pad(15.0f, 10.0f, 15.0f, 10.0f);
        add(components::extensions::toLabel(wonder.getStatusColumn()));

        const std::string locationText = wonder.getLocationColumn();
        if (!locationText.empty()) {
            auto locationLabel = components::extensions::toLabel(
                locationText, gdx::Color::WHITE, Constants::defaultFontSize, gdx::Align::left,
                /*hideIcons=*/true);
            if (wonder.location != nullptr) {
                const logic::map::HexCoord pos = wonder.location->position;
                components::input::onClick(*locationLabel, [pos]() {
                    const RuntimeHooks hooks = getRuntimeHooks();
                    if (hooks.centerWorldMapOn) {
                        hooks.centerWorldMapOn(pos);
                    } else if (UncivGame::isCurrentInitialized()) {
                        UncivGame::current().resetToWorldScreen();
                    }
                });
            }
            add(std::move(locationLabel)).fillY();
        }
        row();
    }
}

} // namespace unciv::ui::screens::overviewscreen
