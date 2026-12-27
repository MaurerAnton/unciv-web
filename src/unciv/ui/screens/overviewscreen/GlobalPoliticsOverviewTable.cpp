#include "unciv/ui/screens/overviewscreen/GlobalPoliticsOverviewTable.hpp"

#include "gdx/Graphics.hpp"
#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/city/CityConstructions.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyFunctions.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"
#include "unciv/logic/civilization/managers/PolicyManager.hpp"
#include "unciv/logic/civilization/managers/TechManager.hpp"
#include "unciv/logic/civilization/managers/quests/AssignedQuest.hpp"
#include "unciv/logic/civilization/managers/quests/QuestManager.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/metadata/GameParameters.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/Policy.hpp"
#include "unciv/models/ruleset/PolicyBranch.hpp"
#include "unciv/models/ruleset/Quest.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/ruleset/tech/Era.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/ISortableGridContentProvider.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/fonts/Fonts.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"
#include "unciv/ui/components/widgets/ColorMarkupLabel.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/images/Portrait.hpp"
#include "unciv/ui/popups/Popup.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/diplomacyscreen/DiplomacyScreen.hpp"
#include "unciv/ui/screens/overviewscreen/EmpireOverviewScreen.hpp"
#include "unciv/ui/screens/overviewscreen/GlobalPoliticsDiagramGroup.hpp"
#include "unciv/view/GameView.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <limits>
#include <mutex>
#include <unordered_map>
#include <utility>

namespace unciv::ui::screens::overviewscreen {

namespace {

std::mutex& politicsHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

GlobalPoliticsOverviewTable::RuntimeHooks& politicsHooksStorage() {
    static GlobalPoliticsOverviewTable::RuntimeHooks hooks;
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
// GlobalPoliticsOverviewTable::DiplomacyTabPersistableData
// ============================================================================

GlobalPoliticsOverviewTable::DiplomacyTabPersistableData::DiplomacyTabPersistableData(
    bool showDiagramVal,
    bool includeCityStatesVal)
    : showDiagram(showDiagramVal), includeCityStates(includeCityStatesVal) {}

bool GlobalPoliticsOverviewTable::DiplomacyTabPersistableData::isEmpty() const {
    return !showDiagram && !includeCityStates;
}

nlohmann::json GlobalPoliticsOverviewTable::DiplomacyTabPersistableData::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    j["showDiagram"] = showDiagram;
    j["includeCityStates"] = includeCityStates;
    return j;
}

void GlobalPoliticsOverviewTable::DiplomacyTabPersistableData::readFromJson(
    const nlohmann::json& j) {
    showDiagram = false;
    includeCityStates = false;
    if (!j.is_object()) {
        return;
    }
    if (j.contains("showDiagram") && j.at("showDiagram").is_boolean()) {
        showDiagram = j.at("showDiagram").get<bool>();
    }
    if (j.contains("includeCityStates") && j.at("includeCityStates").is_boolean()) {
        includeCityStates = j.at("includeCityStates").get<bool>();
    }
}

std::shared_ptr<models::metadata::OverviewTabPersistableData>
GlobalPoliticsOverviewTable::DiplomacyTabPersistableData::clone() const {
    return std::make_shared<DiplomacyTabPersistableData>(showDiagram, includeCityStates);
}

bool GlobalPoliticsOverviewTable::DiplomacyTabPersistableData::equals(
    const models::metadata::OverviewTabPersistableData& other) const {
    const auto* rhs = dynamic_cast<const DiplomacyTabPersistableData*>(&other);
    return rhs != nullptr && showDiagram == rhs->showDiagram &&
           includeCityStates == rhs->includeCityStates;
}

std::shared_ptr<GlobalPoliticsOverviewTable::DiplomacyTabPersistableData>
GlobalPoliticsOverviewTable::DiplomacyTabPersistableData::fromJson(const nlohmann::json& j) {
    auto result = std::make_shared<DiplomacyTabPersistableData>();
    result->readFromJson(j);
    return result;
}

// ============================================================================
// GlobalPoliticsOverviewTable
// ============================================================================

GlobalPoliticsOverviewTable::GlobalPoliticsOverviewTable(
    view::CivView viewingPlayerArg,
    EmpireOverviewScreen& overviewScreenRef,
    std::shared_ptr<EmpireOverviewTabPersistableData> persistedData)
    : EmpireOverviewTab(std::move(viewingPlayerArg), overviewScreenRef),
      fixedContent_(std::make_shared<gdx::Table>()),
      civTable_(std::make_shared<gdx::Table>()) {
    if (auto typed = std::dynamic_pointer_cast<DiplomacyTabPersistableData>(persistedData)) {
        diplomacyPersistableData = std::move(typed);
    } else {
        diplomacyPersistableData = std::make_shared<DiplomacyTabPersistableData>();
        if (persistedData) {
            try {
                diplomacyPersistableData->readFromJson(persistedData->toJson());
            } catch (const std::exception&) {
                diplomacyPersistableData = std::make_shared<DiplomacyTabPersistableData>();
            }
        }
    }
    persistableData = diplomacyPersistableData;

    civTable_->defaults().pad(5.0f);
    civTable_->setBackground(basescreen::BaseScreen::skinStrings.getUiBackground(
        "OverviewScreen/DiplomacyOverviewTab/CivTable",
        std::nullopt,
        images::ImageGetter::charcoal()));

    top();
    if (diplomacyPersistableData->showDiagram) {
        updateDiagram();
    } else {
        updatePoliticsTable();
    }
}

std::shared_ptr<gdx::Actor> GlobalPoliticsOverviewTable::getFixedContent() {
    return fixedContent_;
}

// ============================================================================
// Politics Table View
// ============================================================================

void GlobalPoliticsOverviewTable::updatePoliticsTable() {
    diplomacyPersistableData->showDiagram = false;
    createGlobalPoliticsHeader();
    createGlobalPoliticsTable();
    components::extensions::equalizeColumns({fixedContent_.get(), this});
}

void GlobalPoliticsOverviewTable::createGlobalPoliticsHeader() {
    // 9 Columns: 5 info, 4 separators. First column is empty above the civ portrait.
    auto diagramButton = components::extensions::toTextButton("Show diagram");
    components::input::onClick(*diagramButton, [this]() { updateDiagram(); });

    fixedContent_->clearChildren();
    fixedContent_->add();
    components::extensions::addSeparatorVertical(*fixedContent_, gdx::Color::GRAY);
    fixedContent_->add(components::extensions::toLabel("Civilization Info"));
    components::extensions::addSeparatorVertical(*fixedContent_, gdx::Color::GRAY);
    fixedContent_->add(components::extensions::toLabel("Social policies"));
    components::extensions::addSeparatorVertical(*fixedContent_, gdx::Color::GRAY);
    fixedContent_->add(components::extensions::toLabel("Wonders"));
    components::extensions::addSeparatorVertical(*fixedContent_, gdx::Color::GRAY);

    auto relationsHeader = std::make_shared<gdx::Table>();
    relationsHeader->add(components::extensions::toLabel("Relations")).padTop(10.0f).row();
    relationsHeader->add(std::move(diagramButton)).pad(10.0f);
    fixedContent_->add(std::move(relationsHeader));
    components::extensions::addSeparator(*fixedContent_, gdx::Color::GRAY);
}

void GlobalPoliticsOverviewTable::createGlobalPoliticsTable() {
    clearChildren();

    std::vector<logic::civilization::Civilization*> civsToShow;
    if (!viewingPlayer.isSpectator()) {
        civsToShow.push_back(&viewingPlayer.getCiv());
    }
    const auto knownCivs = viewingPlayer.getCiv().diplomacyFunctions.getKnownCivsSorted(false);
    civsToShow.insert(civsToShow.end(), knownCivs.begin(), knownCivs.end());

    for (logic::civilization::Civilization* civ : civsToShow) {
        if (civ == nullptr) {
            continue;
        }
        // A separator already sits under the fixed header; add separators only between rows.
        if (!getCells().empty()) {
            components::extensions::addSeparator(*this, gdx::Color::GRAY);
        }

        // Civ image
        add(images::ImageGetter::getNationPortrait(civ->nation(), 100.0f)).pad(20.0f);

        components::extensions::addSeparatorVertical(*this, gdx::Color::GRAY);

        // Info about civ
        add(getCivInfoTable(*civ)).pad(20.0f);

        components::extensions::addSeparatorVertical(*this, gdx::Color::GRAY);

        // Policies
        add(getPoliciesTable(*civ)).pad(20.0f);

        components::extensions::addSeparatorVertical(*this, gdx::Color::GRAY);

        // Wonders
        add(getWondersOfCivTable(*civ)).pad(20.0f);

        components::extensions::addSeparatorVertical(*this, gdx::Color::GRAY);

        // Politics
        add(getPoliticsOfCivTable(*civ)).pad(20.0f);
    }
}

std::shared_ptr<gdx::Table> GlobalPoliticsOverviewTable::getCivInfoTable(
    logic::civilization::Civilization& civ) {
    auto civInfoTable = std::make_shared<gdx::Table>();
    const std::string& leaderName = civ.nation().leaderName;
    civInfoTable->add(components::extensions::toLabel(leaderName, gdx::Color::WHITE, 30)).row();
    civInfoTable->add(components::extensions::toLabel(
                          civ.civName, gdx::Color::WHITE, Constants::defaultFontSize, gdx::Align::left, true))
        .row();
    civInfoTable->add(components::extensions::toLabel(civ.tech.era.name)).row();
    return civInfoTable;
}

std::shared_ptr<gdx::Table> GlobalPoliticsOverviewTable::getPoliciesTable(
    logic::civilization::Civilization& civ) {
    auto policiesTable = std::make_shared<gdx::Table>();
    for (const models::ruleset::PolicyBranch* branch : civ.policies.branches()) {
        if (branch == nullptr || !civ.policies.isAdopted(branch->name)) {
            continue;
        }
        int count = 1;
        for (const models::ruleset::Policy& policy : branch->policies) {
            if (policy.policyBranchType() != models::ruleset::Policy::PolicyBranchType::BranchComplete &&
                civ.policies.isAdopted(policy.name)) {
                ++count;
            }
        }
        policiesTable->add(
                         components::extensions::toLabel("[" + branch->name + "]: " + std::to_string(count)))
            .row();
    }
    return policiesTable;
}

bool GlobalPoliticsOverviewTable::isNaturalWonderKnownFromQuest(
    const logic::civilization::Civilization& viewer,
    const std::string& wonderName) const {
    if (viewer.gameInfo == nullptr) {
        return false;
    }
    const std::string& findNaturalWonderQuest =
        models::ruleset::QuestNameUtil::value(models::ruleset::QuestName::FindNaturalWonder);
    for (const auto& civPtr : viewer.gameInfo->civilizations) {
        if (!civPtr) {
            continue;
        }
        for (const auto* quest : civPtr->questManager.getAssignedQuestsFor(viewer)) {
            if (quest != nullptr && quest->questName == findNaturalWonderQuest &&
                quest->data1 == wonderName) {
                return true;
            }
        }
    }
    return false;
}

std::vector<GlobalPoliticsOverviewTable::WonderSummaryEntry>
GlobalPoliticsOverviewTable::collectWonderInfo(
    const logic::civilization::Civilization& viewer) const {
    std::vector<WonderSummaryEntry> entries;
    if (viewer.gameInfo == nullptr) {
        return entries;
    }

    const auto& collator = components::ISortableGridContentProviderCompanion::collator();
    const models::ruleset::Ruleset& ruleset = viewer.gameInfo->ruleset;

    // Collect and sort all World Wonders by era number (100 fallback) then localized name.
    struct WorldWonderSortKey {
        const models::ruleset::Building* building = nullptr;
        int eraOrder = 100;
        std::string translatedName;
    };
    std::vector<WorldWonderSortKey> worldWonders;
    for (const auto& [buildingName, building] : ruleset.buildings) {
        (void)buildingName;
        if (building.type() != models::ruleset::Building::BuildingType::Wonder) {
            continue;
        }
        const models::ruleset::tech::Era* era = building.era(ruleset);
        worldWonders.push_back(WorldWonderSortKey{
            &building,
            era != nullptr ? era->eraNumber : 100,
            models::translations::tr(building.name, true)
        });
    }
    std::stable_sort(worldWonders.begin(), worldWonders.end(),
                     [&collator](const WorldWonderSortKey& lhs, const WorldWonderSortKey& rhs) {
                         if (lhs.eraOrder != rhs.eraOrder) {
                             return lhs.eraOrder < rhs.eraOrder;
                         }
                         return collator.compare(lhs.translatedName, rhs.translatedName) < 0;
                     });

    std::unordered_map<std::string, std::size_t> wonderIndexMap;
    wonderIndexMap.reserve(worldWonders.size());
    entries.reserve(worldWonders.size() + 16);
    for (std::size_t i = 0; i < worldWonders.size(); ++i) {
        const std::string& name = worldWonders[i].building->name;
        wonderIndexMap[name] = i;
        entries.push_back(WonderSummaryEntry{name, nullptr, nullptr});
    }

    // Collect Natural Wonders on the map (first tile per wonder name, matching associateBy).
    gdx::OrderedMap<std::string, const logic::map::tile::Tile*> allNaturalsMap;
    for (const auto& tilePtr : viewer.gameInfo->tileMap.values()) {
        if (!tilePtr || !tilePtr->isNaturalWonder() || !tilePtr->naturalWonder.has_value()) {
            continue;
        }
        allNaturalsMap.insertOrAssign(*tilePtr->naturalWonder, tilePtr.get());
    }
    std::vector<std::string> sortedNaturalNames = allNaturalsMap.keys();
    std::stable_sort(sortedNaturalNames.begin(), sortedNaturalNames.end(),
                     [&collator](const std::string& lhs, const std::string& rhs) {
                         return collator.compare(models::translations::tr(lhs),
                                                 models::translations::tr(rhs)) < 0;
                     });

    const std::size_t wonderCount = entries.size();
    for (const std::string& name : sortedNaturalNames) {
        entries.push_back(WonderSummaryEntry{name, nullptr, nullptr});
    }

    // Populate built World Wonders from cities.
    for (logic::city::City* city : viewer.gameInfo->getCities()) {
        if (city == nullptr) {
            continue;
        }
        for (const models::ruleset::Building* built : city->cityConstructions.getBuiltBuildings()) {
            if (built == nullptr) {
                continue;
            }
            const auto it = wonderIndexMap.find(built->name);
            if (it == wonderIndexMap.end()) {
                continue;
            }
            WonderSummaryEntry& slot = entries[it->second];
            slot.civ = city->civ;
            slot.location = city->getCenterTileOrNull();
            if (slot.location == nullptr) {
                slot.location = &city->getCenterTile();
            }
        }
    }

    // Populate Natural Wonders known or owned by the viewer (or known via quest).
    for (std::size_t i = 0; i < sortedNaturalNames.size(); ++i) {
        const std::string& name = sortedNaturalNames[i];
        const auto* tilePtrPtr = allNaturalsMap.getPtr(name);
        if (tilePtrPtr == nullptr || *tilePtrPtr == nullptr) {
            continue;
        }
        const logic::map::tile::Tile* tile = *tilePtrPtr;
        logic::civilization::Civilization* owner = tile->getOwner();
        const bool isOwned = (owner == &viewer);
        const bool isKnown =
            std::find(viewer.naturalWonders.begin(), viewer.naturalWonders.end(), name) !=
            viewer.naturalWonders.end();
        if (!isOwned && !isKnown && !isNaturalWonderKnownFromQuest(viewer, name)) {
            continue;
        }
        WonderSummaryEntry& slot = entries[wonderCount + i];
        slot.civ = owner;
        slot.location = tile;
    }

    return entries;
}

std::shared_ptr<gdx::Table> GlobalPoliticsOverviewTable::getWondersOfCivTable(
    logic::civilization::Civilization& civ) {
    auto wonderTable = std::make_shared<gdx::Table>();
    const auto allWorldWonders = collectWonderInfo(viewingPlayer.getCiv());

    for (const WonderSummaryEntry& wonder : allWorldWonders) {
        if (wonder.civ != &civ) {
            continue;
        }
        auto wonderName = components::extensions::toLabel(wonder.name);
        if (wonder.location != nullptr && wonder.location->isVisible(viewingPlayer.getCiv())) {
            const logic::map::HexCoord targetPos = wonder.location->position;
            components::input::onClick(*wonderName, [targetPos]() {
                const RuntimeHooks hooks = GlobalPoliticsOverviewTable::getRuntimeHooks();
                if (hooks.focusMapOnTile) {
                    hooks.focusMapOnTile(targetPos);
                    return;
                }
                if (UncivGame::isCurrentInitialized()) {
                    (void)UncivGame::current().resetToWorldScreen();
                }
            });
        }
        wonderTable->add(std::move(wonderName)).left().row();
    }

    return wonderTable;
}

std::string GlobalPoliticsOverviewTable::getCivName(
    const logic::civilization::Civilization& otherCiv) const {
    if (viewingPlayer.getCiv().knows(otherCiv) || &otherCiv == &viewingPlayer.getCiv()) {
        return otherCiv.civName;
    }
    return "an unknown civilization";
}

std::shared_ptr<gdx::Table> GlobalPoliticsOverviewTable::getPoliticsOfCivTable(
    logic::civilization::Civilization& civ) {
    using logic::civilization::diplomacy::DiplomacyFlags;
    using logic::civilization::diplomacy::RelationshipLevel;

    auto politicsTable = std::make_shared<gdx::Table>();

    if (!viewingPlayer.getCiv().knows(civ) && &civ != &viewingPlayer.getCiv()) {
        return politicsTable;
    }

    if (civ.isDefeated()) {
        politicsTable->add(components::extensions::toLabel(
            std::string("{Defeated} ") + components::fonts::Fonts::deathStr));
        return politicsTable;
    }

    const auto knownCivs = civ.getKnownCivs();

    // Wars
    for (logic::civilization::Civilization* otherCiv : knownCivs) {
        if (otherCiv != nullptr && civ.isAtWarWith(*otherCiv)) {
            auto warText = std::make_shared<components::widgets::ColorMarkupLabel>(
                "At war with [" + getCivName(*otherCiv) + "]", gdx::Color::RED);
            politicsTable->add(std::move(warText)).row();
        }
    }
    politicsTable->row();

    // Defensive pacts and declarations of friendship
    for (logic::civilization::Civilization* otherCiv : knownCivs) {
        if (otherCiv == nullptr) {
            continue;
        }
        const auto* dm = civ.getDiplomacyManager(*otherCiv);
        if (dm == nullptr) {
            continue;
        }
        if (dm->hasFlag(DiplomacyFlags::DefensivePact)) {
            auto friendText = std::make_shared<components::widgets::ColorMarkupLabel>(
                "Defensive pact with [" + getCivName(*otherCiv) + "]", gdx::Color::CYAN);
            auto turnsLeftText = components::extensions::toLabel(
                " (" + std::to_string(dm->getFlag(DiplomacyFlags::DefensivePact)) + " " +
                components::fonts::Fonts::turnStr + ")");
            politicsTable->add(std::move(friendText));
            politicsTable->add(std::move(turnsLeftText)).row();
        } else if (dm->hasFlag(DiplomacyFlags::DeclarationOfFriendship)) {
            auto friendText = std::make_shared<components::widgets::ColorMarkupLabel>(
                "Friends with [" + getCivName(*otherCiv) + "]", gdx::Color::GREEN);
            auto turnsLeftText = components::extensions::toLabel(
                " (" + std::to_string(dm->getFlag(DiplomacyFlags::DeclarationOfFriendship)) + " " +
                components::fonts::Fonts::turnStr + ")");
            politicsTable->add(std::move(friendText));
            politicsTable->add(std::move(turnsLeftText)).row();
        }
    }
    politicsTable->row();

    // Denounced civs
    for (logic::civilization::Civilization* otherCiv : knownCivs) {
        if (otherCiv == nullptr) {
            continue;
        }
        const auto* dm = civ.getDiplomacyManager(*otherCiv);
        if (dm != nullptr && dm->hasFlag(DiplomacyFlags::Denunciation)) {
            auto denouncedText = std::make_shared<components::widgets::ColorMarkupLabel>(
                "Denounced [" + getCivName(*otherCiv) + "]", gdx::Color::RED);
            auto turnsLeftText = components::extensions::toLabel(
                "(" + std::to_string(dm->getFlag(DiplomacyFlags::Denunciation)) + " " +
                components::fonts::Fonts::turnStr + ")");
            politicsTable->add(std::move(denouncedText));
            politicsTable->add(std::move(turnsLeftText)).row();
        }
    }
    politicsTable->row();

    // Allied city-states
    for (logic::civilization::Civilization* cityState : getGameInfo().getAliveCityStates()) {
        if (cityState == nullptr) {
            continue;
        }
        const auto* dm = cityState->getDiplomacyManager(civ);
        if (dm != nullptr && dm->isRelationshipLevelEQ(RelationshipLevel::Ally)) {
            auto alliedText = std::make_shared<components::widgets::ColorMarkupLabel>(
                "Allied with [" + getCivName(*cityState) + "]", gdx::Color::CYAN);
            politicsTable->add(std::move(alliedText)).row();
        }
    }

    return politicsTable;
}

// ============================================================================
// Diagram View ("Ball of Yarn")
// ============================================================================

void GlobalPoliticsOverviewTable::updateDiagram() {
    diplomacyPersistableData->showDiagram = true;

    auto politicsButton = components::extensions::toTextButton("Show global politics");
    components::input::onClick(*politicsButton, [this]() {
        updatePoliticsTable();
        // Resize page so fixed header shrinks back instead of retaining full diagram height.
        overviewScreen.resizePage(*this);
    });

    const bool includeCS = diplomacyPersistableData->includeCityStates;
    const gdx::TextButton::TextButtonStyle toggleStyle =
        popups::Popup::getNamedTextButtonStyle(includeCS ? "negative" : "positive");
    auto toggleCityStatesButton =
        components::extensions::toTextButton(Constants::cityStates, toggleStyle);
    components::input::onClick(*toggleCityStatesButton, [this]() {
        diplomacyPersistableData->includeCityStates = !diplomacyPersistableData->includeCityStates;
        updateDiagram();
    });

    auto civTableScroll = std::make_shared<components::widgets::AutoScrollPane>(civTable_);
    civTableScroll->setOverscroll(false, false);

    auto floatingTable = std::make_shared<gdx::Table>();
    floatingTable->add(std::move(toggleCityStatesButton)).pad(10.0f).row();
    floatingTable->add(std::move(politicsButton)).row();
    floatingTable->add(components::extensions::addBorder(civTableScroll, 2.0f, gdx::Color::WHITE))
        .pad(10.0f);

    logic::civilization::Civilization& viewerCiv = viewingPlayer.getCiv();
    const bool hideCivsCount =
        viewerCiv.shouldHideCivCount() || (includeCS && hideCityStateCount(viewerCiv));
    if (hideCivsCount) {
        relevantCivsCount_ = "?";
    } else {
        int count = 0;
        for (const auto& civPtr : getGameInfo().civilizations) {
            if (!civPtr) {
                continue;
            }
            if (!civPtr->isSpectator && !civPtr->isBarbarian && (includeCS || !civPtr->isCityState)) {
                ++count;
            }
        }
        relevantCivsCount_ = models::translations::tr(count);
    }

    undefeatedCivs_.clear();
    if (!viewingPlayer.isSpectator()) {
        undefeatedCivs_.push_back(&viewerCiv);
    }
    const auto knownAlive = viewerCiv.diplomacyFunctions.getKnownCivsSorted(includeCS);
    undefeatedCivs_.insert(undefeatedCivs_.end(), knownAlive.begin(), knownAlive.end());

    defeatedCivs_.clear();
    const auto knownAll = viewerCiv.diplomacyFunctions.getKnownCivsSorted(includeCS, true);
    for (logic::civilization::Civilization* c : knownAll) {
        if (c != nullptr && c->isDefeated()) {
            defeatedCivs_.push_back(c);
        }
    }

    clearChildren();
    fixedContent_->clearChildren();

    showDiplomacyGroup_ = false;
    for (logic::civilization::Civilization* c : undefeatedCivs_) {
        if (c != nullptr && c != &viewerCiv) {
            showDiplomacyGroup_ = true;
            break;
        }
    }

    updateCivTable(2);

    const float stageWidth = overviewScreen.stage ? overviewScreen.stage->getWidth() : 0.0f;
    portraitMode_ = !showDiplomacyGroup_ || civTableMinWidth() > stageWidth / 2.0f ||
                    overviewScreen.isPortrait();
    gdx::Table* targetTable = portraitMode_ ? static_cast<gdx::Table*>(this) : fixedContent_.get();

    if (showDiplomacyGroup_) {
        const float availableW = stageWidth - (portraitMode_ ? 0.0f : civTableMinWidth());
        const float diplomacySize =
            (availableW < overviewScreen.centerAreaHeight) ? availableW
                                                           : overviewScreen.centerAreaHeight;
        auto diplomacyGroup =
            std::make_shared<GlobalPoliticsDiagramGroup>(undefeatedCivs_, diplomacySize);
        targetTable->add(std::move(diplomacyGroup)).top();
    }

    if (portraitMode_) {
        if (showDiplomacyGroup_) {
            targetTable->row();
        }
        const float minW = civTableMinWidth();
        const int columns =
            minW > 0.0f ? 2 * kotlinRoundToInt(stageWidth / minW) : 2;
        if (columns > 2) {
            updateCivTable(columns);
            if (civTableMinWidth() > stageWidth) {
                updateCivTable(columns - 2);
            }
        }
    }

    targetTable->add(std::move(floatingTable));
    civTableScroll->setScrollingDisabled(portraitMode_, portraitMode_);
}

bool GlobalPoliticsOverviewTable::hideCityStateCount(
    const logic::civilization::Civilization& civ) const {
    const auto& params = getGameInfo().gameParameters;
    if (!params.randomNumberOfCityStates) {
        return false;
    }
    int knownCivs = 1;
    for (const logic::civilization::Civilization* other : civ.getKnownCivs()) {
        if (other != nullptr && other->isCityState) {
            ++knownCivs;
        }
    }
    if (knownCivs >= params.maxNumberOfCityStates) {
        return false;
    }
    if (civ.hasUnique(models::ruleset::unique::UniqueType::OneTimeRevealEntireMap)) {
        return false;
    }
    return true;
}

void GlobalPoliticsOverviewTable::updateCivTable(int columns) {
    civTable_->clearChildren();
    addTitleInfo(*civTable_, columns);

    std::vector<logic::civilization::Civilization*> aliveOthers;
    for (logic::civilization::Civilization* c : undefeatedCivs_) {
        if (c != nullptr && c != &viewingPlayer.getCiv()) {
            aliveOthers.push_back(c);
        }
    }
    addCivsCategory(*civTable_, columns, "alive", aliveOthers);
    addCivsCategory(*civTable_, columns, "defeated", defeatedCivs_);
    civTable_->layout();
}

std::shared_ptr<gdx::Table> GlobalPoliticsOverviewTable::getCivMiniTable(
    logic::civilization::Civilization& civInfo) {
    auto table = std::make_shared<gdx::Table>();
    table->add(images::ImageGetter::getNationPortrait(civInfo.nation(), 25.0f)).pad(5.0f);
    table->add(components::extensions::toLabel(
                   civInfo.civName, gdx::Color::WHITE, Constants::defaultFontSize, gdx::Align::left, true))
        .left()
        .padRight(10.0f);
    table->setTouchable(gdx::Touchable::enabled);

    logic::civilization::Civilization* civPtr = &civInfo;
    components::input::onClick(*table, [this, civPtr]() {
        if (civPtr == nullptr || civPtr->isDefeated() || viewingPlayer.isSpectator() ||
            civPtr == &viewingPlayer.getCiv()) {
            return;
        }
        view::ForeignCivView foreignView = viewingPlayer.gameView().getForeignCivView(*civPtr);
        const RuntimeHooks hooks = GlobalPoliticsOverviewTable::getRuntimeHooks();
        if (hooks.openDiplomacyScreen) {
            hooks.openDiplomacyScreen(viewingPlayer, foreignView);
            return;
        }
        if (UncivGame::isCurrentInitialized()) {
            view::CivView playerCopy = viewingPlayer;
            UncivGame::current().pushScreen([playerCopy, foreignView]() {
                return std::make_shared<diplomacyscreen::DiplomacyScreen>(playerCopy, foreignView);
            });
        }
    });
    return table;
}

void GlobalPoliticsOverviewTable::addTitleInfo(gdx::Table& table, int columns) {
    table.add(components::extensions::toLabel(
                  "[" + relevantCivsCount_ + "] Civilizations in the game"))
        .colspan(columns)
        .row();
    if (!viewingPlayer.isSpectator()) {
        table.add(components::extensions::toLabel("Our Civilization:"))
            .colspan(columns)
            .left()
            .padLeft(10.0f)
            .padTop(10.0f)
            .row();
        logic::civilization::Civilization& viewerCiv = viewingPlayer.getCiv();
        table.add(getCivMiniTable(viewerCiv)).left();
        const std::string scoreText =
            viewerCiv.isDefeated()
                ? std::string(components::fonts::Fonts::deathStr)
                : models::translations::tr(static_cast<int>(viewerCiv.calculateTotalScore()));
        table.add(components::extensions::toLabel(scoreText)).left().row();
    }
    const std::optional<int> turnsTillVote =
        viewingPlayer.getCiv().getTurnsTillNextDiplomaticVote();
    if (!turnsTillVote.has_value()) {
        return;
    }
    table.add(components::extensions::toLabel(
                  "Turns until the next\ndiplomacy victory vote: [" +
                  std::to_string(*turnsTillVote) + "]"))
        .colspan(columns)
        .row();
}

void GlobalPoliticsOverviewTable::addCivsCategory(
    gdx::Table& table,
    int columns,
    const std::string& aliveOrDefeated,
    const std::vector<logic::civilization::Civilization*>& civs) {
    components::extensions::addSeparator(table);
    const int count = static_cast<int>(civs.size());
    table.add(components::extensions::toLabel(
                  "Known and " + aliveOrDefeated + " ([" + std::to_string(count) + "])"))
        .pad(5.0f)
        .colspan(columns)
        .row();
    if (count == 0) {
        return;
    }
    components::extensions::addSeparator(table);

    int currentColumn = 0;
    bool lastCivWasMajor = false;
    auto advanceCols = [&](int delta) {
        currentColumn += delta;
        if (currentColumn >= columns) {
            table.row();
            currentColumn = 0;
        }
        lastCivWasMajor = (delta == 2);
    };

    for (logic::civilization::Civilization* civ : civs) {
        if (civ == nullptr) {
            continue;
        }
        if (lastCivWasMajor && civ->isCityState) {
            advanceCols(columns);
        }
        table.add(getCivMiniTable(*civ)).left();
        if (civ->isCityState) {
            advanceCols(1);
        } else {
            table.add(components::extensions::toLabel(
                          static_cast<int>(civ->calculateTotalScore())))
                .left();
            advanceCols(2);
        }
    }
}

float GlobalPoliticsOverviewTable::civTableMinWidth() const {
    return civTable_ ? civTable_->getPrefWidth() : 0.0f;
}

void GlobalPoliticsOverviewTable::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(politicsHooksMutex());
    politicsHooksStorage() = std::move(hooks);
}

GlobalPoliticsOverviewTable::RuntimeHooks GlobalPoliticsOverviewTable::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(politicsHooksMutex());
    return politicsHooksStorage();
}

void GlobalPoliticsOverviewTable::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(politicsHooksMutex());
    politicsHooksStorage() = RuntimeHooks{};
}

} // namespace unciv::ui::screens::overviewscreen
