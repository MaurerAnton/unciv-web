#include "unciv/ui/screens/cityscreen/CityConstructionsTable.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/PerpetualConstruction.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/audio/SoundPlayer.hpp"
#include "unciv/ui/components/UncivTooltip.hpp"
#include "unciv/ui/components/extensions/FormattingExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/extensions/ViewExtensions.hpp"
#include "unciv/ui/components/fonts/Fonts.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/ActorKeyShortcutDispatcher.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"
#include "unciv/ui/components/widgets/ColorMarkupLabel.hpp"
#include "unciv/ui/components/widgets/ExpanderTab.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/popups/AnimatedMenuPopup.hpp"
#include "unciv/ui/popups/CityScreenConstructionMenu.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/cityscreen/BuyButtonFactory.hpp"
#include "unciv/ui/screens/cityscreen/CityScreen.hpp"
#include "unciv/utils/Concurrency.hpp"
#include "unciv/view/CityConstructionsView.hpp"
#include "unciv/view/CityView.hpp"

#include <algorithm>
#include <cstddef>
#include <string_view>
#include <type_traits>
#include <typeinfo>
#include <utility>

namespace unciv::ui::screens::cityscreen {

namespace {

int tableRowCount(const gdx::Table& table) {
    const auto& cells = table.getCells();
    if (cells.empty()) {
        return 0;
    }
    int rows = 1;
    for (std::size_t i = 0; i + 1 < cells.size(); ++i) {
        if (cells[i] && cells[i]->endRow_) {
            ++rows;
        }
    }
    return rows;
}

int tableColumnCount(const gdx::Table& table) {
    int maxCols = 0;
    int currentCols = 0;
    for (const auto& cell : table.getCells()) {
        if (!cell) {
            continue;
        }
        currentCols += std::max(1, cell->colspan_);
        maxCols = std::max(maxCols, currentCols);
        if (cell->endRow_) {
            currentCols = 0;
        }
    }
    return std::max(1, maxCols);
}

bool sameConstruction(const models::ruleset::IConstruction* lhs,
                      const models::ruleset::IConstruction* rhs) {
    if (lhs == rhs) {
        return true;
    }
    if (lhs == nullptr || rhs == nullptr) {
        return false;
    }
    return lhs->name == rhs->name && typeid(*lhs) == typeid(*rhs);
}

} // namespace

/**
 * ClickListener stopping event propagation so clicking queue preview portraits inside the
 * collapsed `ExpanderTab` header selects the queue entry without toggling the expander.
 */
class CityConstructionsTable::QueuePreviewClickListener : public gdx::ClickListener {
public:
    QueuePreviewClickListener(CityConstructionsTable& owner,
                              std::string constructionName,
                              int queueIndex)
        : owner_(owner),
          constructionName_(std::move(constructionName)),
          queueIndex_(queueIndex) {}

    bool touchDown(gdx::InputEvent& event, float x, float y, int pointer, int button) override {
        event.stop();
        return gdx::ClickListener::touchDown(event, x, y, pointer, button);
    }

    void touchUp(gdx::InputEvent& event, float x, float y, int pointer, int button) override {
        owner_.cityScreen_.selectConstruction(constructionName_);
        owner_.selectedQueueEntry = queueIndex_;
        owner_.cityScreen_.updateAsync();
        event.stop();
        gdx::ClickListener::touchUp(event, x, y, pointer, button);
    }

private:
    CityConstructionsTable& owner_;
    std::string constructionName_;
    int queueIndex_ = -1;
};

CityConstructionsTable::CityConstructionsTable(CityScreen& cityScreenRef)
    : cityScreen_(cityScreenRef),
      upperTable_(std::make_shared<gdx::Table>()),
      constructionsQueueTable_(std::make_shared<gdx::Table>()),
      buttonsTable_(std::make_shared<gdx::Table>()),
      buyButtonFactory_(std::make_unique<BuyButtonFactory>(cityScreenRef)),
      lowerTable_(std::make_shared<gdx::Table>()),
      availableConstructionsTable_(std::make_shared<gdx::Table>()),
      posFromEdge_(CityScreen::posFromEdge),
      stageHeight_(cityScreenRef.getStage().getHeight()),
      highlightColor_(components::extensions::darken(gdx::Color::GREEN, 0.4f)),
      aliveToken_(std::make_shared<std::atomic<bool>>(true)) {
    constructionsQueueScrollPane_ = std::make_shared<components::widgets::AutoScrollPane>(
        components::extensions::addBorder(constructionsQueueTable_, 2.0f, gdx::Color::WHITE));
    constructionsQueueScrollPane_->setOverscroll(false, false);
    constructionsQueueTable_->setBackground(basescreen::BaseScreen::skinStrings.getUiBackground(
        "CityScreen/CityConstructionTable/ConstructionsQueueTable",
        std::nullopt,
        images::ImageGetter::charcoal()));

    components::widgets::ExpanderTab::Config queueExpanderConfig;
    queueExpanderConfig.title = "Construction queue";
    queueExpanderConfig.onChange = [this]() { cityScreen_.updateAsync(); };
    queueExpanderConfig.defaultPad = 0.0f;
    // keep lowerTable at fixed position
    queueExpanderConfig.startsOutOpened = false;
    queueExpanderConfig.expanderHeight = miniQueueHeight_;
    queueExpander_ = std::make_shared<components::widgets::ExpanderTab>(
        std::move(queueExpanderConfig));

    upperTable_->defaults().left().top();

    // The construction queue is collapsed by default, so there's more vertical space for the
    // available-constructions-table. When the user decides to expand the
    // queue, we can use the majority of available vertical space (3/4 of stage height)!
    // Landscape on Android benefits most from this UX/UI optimization.
    // Effectively, the available-construction-table takes almost all available vertical space
    // by default, and by expanding the construction queue, the user changes precedence to the
    // construction queue.
    upperTable_->add(constructionsQueueScrollPane_)
        .padBottom(pad_)
        .maxHeight(stageHeight_ * 3.0f / 4.0f)
        .row();

    auto sampleButton = components::extensions::toTextButton("");
    sampleButton->pack();
    upperTable_->add(buttonsTable_)
        .height(sampleButton->getHeight()) // constant height in order to not let the lowerTable jump
        .padBottom(pad_)
        .row();

    availableConstructionsScrollPane_ = std::make_shared<components::widgets::AutoScrollPane>(
        components::extensions::addBorder(availableConstructionsTable_, 2.0f, gdx::Color::WHITE));
    availableConstructionsScrollPane_->setOverscroll(false, false);
    availableConstructionsTable_->setBackground(
        basescreen::BaseScreen::skinStrings.getUiBackground(
            "CityScreen/CityConstructionTable/AvailableConstructionsTable",
            std::nullopt,
            images::ImageGetter::charcoal()));
    lowerTableScrollCell_ = &lowerTable_->add(availableConstructionsScrollPane_).bottom();
    lowerTable_->row();
}

CityConstructionsTable::~CityConstructionsTable() {
    if (aliveToken_) {
        aliveToken_->store(false);
    }
}

view::CityView& CityConstructionsTable::cityView() {
    return cityScreen_.cityView;
}

const view::CityView& CityConstructionsTable::cityView() const {
    return cityScreen_.cityView;
}

bool CityConstructionsTable::isVisible() const {
    return upperTable_->isVisible();
}

void CityConstructionsTable::setVisible(bool value) {
    upperTable_->setVisible(value);
    lowerTable_->setVisible(value);
}

float CityConstructionsTable::getUpperWidth() {
    return components::extensions::packIfNeeded(*upperTable_).getWidth();
}

float CityConstructionsTable::getLowerWidth() {
    return std::max(components::extensions::packIfNeeded(*lowerTable_).getWidth(), getUpperWidth());
}

void CityConstructionsTable::addActorsToStage() {
    cityScreen_.getStage().addActor(upperTable_);
    cityScreen_.getStage().addActor(lowerTable_);
    lowerTable_->setPosition(posFromEdge_, posFromEdge_, gdx::Align::bottomLeft);
}

void CityConstructionsTable::update(const models::ruleset::IConstruction* selectedConstruction) {
    updateQueueAndButtons(selectedConstruction);
    updateAvailableConstructions();
}

void CityConstructionsTable::updateQueueAndButtons(
    const models::ruleset::IConstruction* construction) {
    updateButtons(construction);
    updateConstructionQueue();
    upperTable_->pack();
    // Need to reposition when height changes as setPosition's alignment does not persist,
    // it's just a readability shortcut to calculate bottomLeft
    upperTable_->setPosition(posFromEdge_, stageHeight_ - posFromEdge_, gdx::Align::topLeft);
    if (lowerTableScrollCell_ != nullptr) {
        lowerTableScrollCell_->maxHeight(
            std::max(stageHeight_ - upperTable_->getHeight() - 2.0f * posFromEdge_, 20.0f));
    }
    popups::AnimatedMenuPopup::adjustContextMenuIndicators(*constructionsQueueTable_);
}

void CityConstructionsTable::updateButtons(const models::ruleset::IConstruction* construction) {
    if (!cityScreen_.canChangeState) {
        return;
    }
    // UniqueType::MayBuyConstructionsInPuppets support - we need a buy button for civs that could buy items in puppets
    if (cityView().isPuppet() &&
        !cityView().hasMatchingUnique(
            models::ruleset::unique::UniqueType::MayBuyConstructionsInPuppets)) {
        return;
    }
    buttonsTable_->clearChildren();

    for (const auto& button : buyButtonFactory_->getBuyButtons(construction)) {
        buttonsTable_->add(button).width(120.0f).padRight(10.0f);
    }

    // priority buttons and remove button
    const std::vector<std::string> queue = cityView().constructions().constructionQueue();
    if (selectedQueueEntry >= 0 && selectedQueueEntry < static_cast<int>(queue.size()) &&
        queue.size() > 1) {
        const std::string& constructionName = queue[static_cast<std::size_t>(selectedQueueEntry)];

        auto raiseButton = getRaisePriorityButton(selectedQueueEntry, constructionName);
        components::extensions::setEnabled(
            *raiseButton, cityScreen_.canCityBeChanged() && selectedQueueEntry > 0);
        buttonsTable_->add(raiseButton).padRight(5.0f);

        auto lowerButton = getLowerPriorityButton(selectedQueueEntry, constructionName);
        components::extensions::setEnabled(
            *lowerButton,
            selectedQueueEntry != static_cast<int>(queue.size()) - 1 &&
                cityScreen_.canCityBeChanged());
        buttonsTable_->add(lowerButton).padRight(5.0f);

        if (cityScreen_.canCityBeChanged() && !queueExpander_->isOpen() &&
            selectedQueueEntry >= 1 && selectedQueueEntry <= 4) {
            buttonsTable_->add(getRemoveFromQueueButton(selectedQueueEntry)).padLeft(10.0f);
        }
    }
}

void CityConstructionsTable::updateConstructionQueue() {
    const float queueScrollY = constructionsQueueScrollPane_->getScrollY();
    constructionsQueueTable_->clearChildren();

    const view::CityConstructionsView cityConstructions = cityView().constructions();
    const std::vector<std::string> queue =
        cityConstructions.constructionQueue(); // Read once: the whole refresh, entries included, works on this snapshot
    const std::string currentConstruction = queue.empty() ? std::string() : queue.front();

    constructionsQueueTable_->defaults().pad(0.0f);
    constructionsQueueTable_->add(getHeader("Current construction")).fillX();

    components::extensions::addSeparator(*constructionsQueueTable_);

    if (!currentConstruction.empty()) {
        constructionsQueueTable_->add(getQueueEntry(queue, 0, currentConstruction))
            .expandX()
            .fillX()
            .row();
    } else {
        constructionsQueueTable_->add(components::extensions::toLabel("Pick a construction"))
            .height(50.0f)
            .pad(2.0f)
            .row();
    }

    // always show queue expander, even when empty, in order to keep lowerTable at constant position
    queueExpander_->innerTable->clearChildren();
    queueExpander_->headerContent->clearChildren();
    queueExpander_->setHeaderIconVisible(queue.size() >= 2);
    queueExpander_->header->pad(0.0f);
    queueExpander_->setText(models::translations::tr("Construction queue"));
    for (int i = 0; i < static_cast<int>(queue.size()); ++i) {
        // The first entry is already displayed as "Current construction"
        if (i != 0) {
            const std::string& constructionName = queue[static_cast<std::size_t>(i)];
            queueExpander_->innerTable->add(getQueueEntry(queue, i, constructionName))
                .expandX()
                .fillX()
                .row();
            if (i != static_cast<int>(queue.size()) - 1) {
                components::extensions::addSeparator(*queueExpander_->innerTable);
            }
        }
    }
    if (!queueExpander_->isOpen()) {
        updateQueuePreview(queue);
    }
    constructionsQueueTable_->add(queueExpander_).fillX().pad(2.0f);

    constructionsQueueScrollPane_->layout();
    constructionsQueueScrollPane_->setScrollY(queueScrollY);
    constructionsQueueScrollPane_->updateVisualScroll();
}

void CityConstructionsTable::updateQueuePreview(const std::vector<std::string>& queue) {
    queueExpander_->header->pad(-5.0f, 0.0f, -5.0f, 0.0f);
    std::string title;
    if (queue.size() <= 1) {
        title = models::translations::tr("Queue empty");
    } else if (queue.size() <= 4) {
        title = models::translations::tr("Queue");
    }
    queueExpander_->setText(title);

    for (int i = 0; i < static_cast<int>(queue.size()); ++i) {
        const std::string& constructionName = queue[static_cast<std::size_t>(i)];
        if (i >= 1 && i <= 3) {
            const gdx::Color color =
                (selectedQueueEntry == i)
                    ? highlightColor_
                    : basescreen::BaseScreen::skinStrings.skinConfig.baseColor;
            auto image = components::extensions::surroundWithCircle(
                images::ImageGetter::getConstructionPortrait(constructionName, 40.0f),
                miniQueueHeight_,
                false,
                color);
            image->addListener(
                std::make_shared<QueuePreviewClickListener>(*this, constructionName, i));
            queueExpander_->headerContent->add(image);
        }
        if (i == 4) {
            queueExpander_->headerContent->add(components::extensions::toLabel(
                "(+{" + std::to_string(queue.size() - static_cast<std::size_t>(i)) + "})"));
        }
    }
}

std::vector<CityConstructionsTable::ConstructionButtonDTO>
CityConstructionsTable::getConstructionButtonDTOs() {
    std::vector<ConstructionButtonDTO> constructionButtonDTOList;

    const view::CityConstructionsView cityConstructions = cityView().constructions();
    // Read once: this list is built on a background thread while the queue can still be edited,
    // and every entry is checked against it
    const std::vector<std::string> queue = cityConstructions.constructionQueue();

    const models::ruleset::Ruleset& ruleset = cityView().getRuleset();
    std::vector<const models::ruleset::INonPerpetualConstruction*> candidates;
    candidates.reserve(ruleset.units.size() + ruleset.buildings.size());
    for (const auto& [unitKey, unit] : ruleset.units) {
        (void)unitKey;
        candidates.push_back(&unit);
    }
    for (const auto& [buildingKey, building] : ruleset.buildings) {
        (void)buildingKey;
        candidates.push_back(&building);
    }

    cityView().updateTileStats(); // only once
    for (const models::ruleset::INonPerpetualConstruction* entry : candidates) {
        if (entry == nullptr || !cityConstructions.shouldBeDisplayed(*entry, queue)) {
            continue;
        }

        const bool inQueue = std::find(queue.begin(), queue.end(), entry->name) != queue.end();
        const bool useStoredProduction =
            (dynamic_cast<const models::ruleset::Building*>(entry) != nullptr) || !inQueue;

        // This is susceptible to comodification since ANY change in unique sources - for example a new building -
        // can cause comodification change.
        // This is however rare enough and short enough in duration that a second run will work.
        std::string buttonText;
        try {
            buttonText = gdx::str::trim(components::extensions::getTurnsToConstructionString(
                cityView().unwrap().cityConstructions, *entry, useStoredProduction));
        } catch (...) {
            buttonText = gdx::str::trim(components::extensions::getTurnsToConstructionString(
                cityView().unwrap().cityConstructions, *entry, useStoredProduction));
        }

        models::Counter<std::string> resourcesRequired =
            cityView().getResourceRequirementsPerTurn(*entry);

        std::optional<models::ruleset::RejectionReason> mostImportantRejection;
        int bestPrecedence = 0;
        for (const auto& reason : cityConstructions.getRejectionReasons(*entry, queue)) {
            if (!reason.isImportantRejection()) {
                continue;
            }
            const int precedence = reason.getRejectionPrecedence();
            if (!mostImportantRejection.has_value() || precedence < bestPrecedence) {
                mostImportantRejection = reason;
                bestPrecedence = precedence;
            }
        }

        ConstructionButtonDTO dto;
        dto.construction = entry;
        dto.buttonText = std::move(buttonText);
        if (!resourcesRequired.isEmpty()) {
            dto.resourcesRequired = std::move(resourcesRequired);
        }
        dto.rejectionReason = std::move(mostImportantRejection);
        constructionButtonDTOList.push_back(std::move(dto));
    }

    for (const auto& [perpKey, specialConstruction] :
         models::ruleset::PerpetualConstruction::perpetualConstructionsMap()) {
        (void)perpKey;
        if (specialConstruction == nullptr ||
            !cityConstructions.shouldBeDisplayed(*specialConstruction)) {
            continue;
        }
        ConstructionButtonDTO dto;
        dto.construction = specialConstruction;
        dto.buttonText =
            models::translations::tr("Produce [" + specialConstruction->name + "]") + " " +
            gdx::str::trim(cityView().getProductionTooltip(*specialConstruction));
        constructionButtonDTOList.push_back(std::move(dto));
    }

    return constructionButtonDTOList;
}

void CityConstructionsTable::updateAvailableConstructions() {
    const float constructionsScrollY = availableConstructionsScrollPane_->getScrollY();

    if (!availableConstructionsTable_->hasChildren()) {
        availableConstructionsTable_->add(components::extensions::toLabel(Constants::loading))
            .pad(10.0f);
    }

    const std::string coroutineName = "Construction info gathering - " + cityView().name();
    const auto alive = aliveToken_;
    utils::Concurrency::run(
        std::optional<std::string_view>(coroutineName),
        [this, alive, constructionsScrollY](utils::CoroutineScope& scope) {
            if (!alive || !alive->load()) {
                return;
            }
            // Since this can be a heavy operation and leads to many ANRs on older phones
            // we put the metadata-gathering in another thread.
            auto constructionButtonDTOList = getConstructionButtonDTOs();
            scope.launchOnGLThread(
                [this,
                 alive,
                 constructionsScrollY,
                 dtoList = std::move(constructionButtonDTOList)]() {
                    if (!alive || !alive->load()) {
                        return;
                    }

                    std::vector<std::shared_ptr<gdx::Table>> units;
                    std::vector<std::shared_ptr<gdx::Table>> buildableWonders;
                    std::vector<std::shared_ptr<gdx::Table>> buildableNationalWonders;
                    std::vector<std::shared_ptr<gdx::Table>> buildableBuildings;
                    std::vector<std::shared_ptr<gdx::Table>> buildableInternationalProjects;
                    std::vector<std::shared_ptr<gdx::Table>> specialConstructions;
                    std::vector<std::shared_ptr<gdx::Table>> blacklisted;
                    const gdx::OrderedSet<std::string>& disabledAutoAssignConstructions =
                        cityView().getDisabledConstructions();

                    float maxButtonWidth = constructionsQueueTable_->getWidth();
                    for (const auto& dto : dtoList) {
                        if (dto.construction == nullptr) {
                            continue;
                        }

                        // Filter out showing buildings that have RequiresBuildingInThisCity
                        // rejection (eg requiredBuilding entry) which are buildable.
                        // The rejection for RequiresBuildingInThisCity isn't yielded if
                        // the prerequisite is in the queue.
                        const auto* dtoBuilding =
                            dynamic_cast<const models::ruleset::Building*>(dto.construction);
                        if (dtoBuilding != nullptr &&
                            dto.rejectionReason.has_value() &&
                            dto.rejectionReason->type ==
                                models::ruleset::RejectionReasonType::RequiresBuildingInThisCity &&
                            dtoBuilding->requiredBuilding.has_value()) {
                            const std::string& reqName = *dtoBuilding->requiredBuilding;
                            const bool prerequisiteShown = std::any_of(
                                dtoList.begin(),
                                dtoList.end(),
                                [&](const ConstructionButtonDTO& other) {
                                    const auto* otherBuilding =
                                        dynamic_cast<const models::ruleset::Building*>(
                                            other.construction);
                                    if (otherBuilding == nullptr) {
                                        return false;
                                    }
                                    return otherBuilding->name == reqName ||
                                           otherBuilding->replaces == dtoBuilding->requiredBuilding ||
                                           otherBuilding->hasTagUnique(
                                               reqName, cityView().getState());
                                });
                            if (prerequisiteShown) {
                                continue;
                            }
                        }

                        auto constructionButton = getConstructionButton(dto);
                        if (disabledAutoAssignConstructions.contains(dto.construction->name)) {
                            blacklisted.push_back(constructionButton);
                        } else if (dynamic_cast<const models::ruleset::unit::BaseUnit*>(
                                       dto.construction) != nullptr) {
                            units.push_back(constructionButton);
                        } else if (dtoBuilding != nullptr) {
                            switch (dtoBuilding->type()) {
                                case models::ruleset::Building::BuildingType::Wonder:
                                    buildableWonders.push_back(constructionButton);
                                    break;
                                case models::ruleset::Building::BuildingType::NationalWonder:
                                    buildableNationalWonders.push_back(constructionButton);
                                    break;
                                case models::ruleset::Building::BuildingType::InternationalProject:
                                    buildableInternationalProjects.push_back(constructionButton);
                                    break;
                                case models::ruleset::Building::BuildingType::Building:
                                default:
                                    buildableBuildings.push_back(constructionButton);
                                    break;
                            }
                        } else if (dynamic_cast<const models::ruleset::PerpetualConstruction*>(
                                       dto.construction) != nullptr) {
                            specialConstructions.push_back(constructionButton);
                        }
                        maxButtonWidth = std::max(
                            maxButtonWidth,
                            components::extensions::packIfNeeded(*constructionButton).getWidth());
                    }

                    availableConstructionsTable_->clearChildren();
                    availableConstructionsTable_->defaults().left().bottom();
                    addCategory(*availableConstructionsTable_,
                                "Units",
                                units,
                                maxButtonWidth,
                                components::input::KeyboardBinding::BuildUnits);
                    addCategory(*availableConstructionsTable_,
                                "Buildings",
                                buildableBuildings,
                                maxButtonWidth,
                                components::input::KeyboardBinding::BuildBuildings);
                    addCategory(*availableConstructionsTable_,
                                "Wonders",
                                buildableWonders,
                                maxButtonWidth,
                                components::input::KeyboardBinding::BuildWonders);
                    addCategory(*availableConstructionsTable_,
                                "National Wonders",
                                buildableNationalWonders,
                                maxButtonWidth,
                                components::input::KeyboardBinding::BuildNationalWonders);
                    addCategory(*availableConstructionsTable_,
                                "International Projects",
                                buildableInternationalProjects,
                                maxButtonWidth,
                                components::input::KeyboardBinding::BuildInternationalProjects);
                    addCategory(*availableConstructionsTable_,
                                "Other",
                                specialConstructions,
                                maxButtonWidth,
                                components::input::KeyboardBinding::BuildOther);
                    addCategory(*availableConstructionsTable_,
                                "Disabled",
                                blacklisted,
                                maxButtonWidth,
                                components::input::KeyboardBinding::BuildDisabled,
                                false);
                    availableConstructionsTable_->pack();

                    const float maxScrollHeight =
                        (lowerTableScrollCell_ != nullptr &&
                         lowerTableScrollCell_->maxHeight_.has_value())
                            ? *lowerTableScrollCell_->maxHeight_
                            : availableConstructionsTable_->getPrefHeight();
                    availableConstructionsScrollPane_->setSize(
                        maxButtonWidth,
                        std::min(availableConstructionsTable_->getPrefHeight(), maxScrollHeight));
                    availableConstructionsScrollPane_->layout();
                    availableConstructionsScrollPane_->setScrollY(constructionsScrollY);
                    availableConstructionsScrollPane_->updateVisualScroll();

                    lowerTable_->pack();
                    popups::AnimatedMenuPopup::adjustContextMenuIndicators(
                        *availableConstructionsTable_);
                });
        });
}

template <typename Fn>
decltype(auto) CityConstructionsTable::selectQueueEntry(int constructionQueueIndex,
                                                        Fn&& onBeforeUpdate) {
    const auto queueSize = static_cast<int>(cityView().constructions().constructionQueue().size());
    if (constructionQueueIndex >= 0 && constructionQueueIndex < queueSize) {
        cityScreen_.selectConstructionFromQueue(constructionQueueIndex);
        selectedQueueEntry = constructionQueueIndex;
    } else {
        cityScreen_.clearSelection();
        selectedQueueEntry = -1;
    }

    if constexpr (std::is_void_v<std::invoke_result_t<Fn>>) {
        std::forward<Fn>(onBeforeUpdate)();
        cityScreen_.updateAsync(); // Not before CityScreenConstructionMenu or table will have no parent to get stage coords
        ensureQueueEntryVisible();
    } else {
        auto result = std::forward<Fn>(onBeforeUpdate)();
        cityScreen_.updateAsync();
        ensureQueueEntryVisible();
        return result;
    }
}

void CityConstructionsTable::selectQueueEntry(int constructionQueueIndex) {
    selectQueueEntry(constructionQueueIndex, []() {});
}

std::shared_ptr<gdx::Table> CityConstructionsTable::getQueueEntry(
    const std::vector<std::string>& queue,
    int constructionQueueIndex,
    const std::string& constructionName) {
    const view::CityConstructionsView cityConstructions = cityView().constructions();

    auto table = std::make_shared<gdx::Table>();
    table->align(gdx::Align::left).pad(5.0f);
    highlightQueueEntry(*table, constructionQueueIndex == selectedQueueEntry);

    const models::ruleset::IConstruction& construction =
        cityConstructions.getConstruction(constructionName);
    const bool isFirstConstructionOfItsKind = cityConstructions.isFirstConstructionOfItsKind(
        queue, constructionQueueIndex, constructionName);

    std::string text = models::translations::tr(constructionName, true);
    if (models::ruleset::PerpetualConstruction::perpetualConstructionsMap().contains(
            constructionName)) {
        text += "\n";
        text += components::fonts::Fonts::infinityStr;
    } else {
        text += components::extensions::getTurnsToConstructionString(
            cityView().unwrap().cityConstructions, construction, isFirstConstructionOfItsKind);
    }

    const models::Counter<std::string> constructionResource =
        cityView().getResourceRequirementsPerTurn(construction);
    for (const auto& [resourceName, amount] : constructionResource) {
        const auto* resource = cityView().getRuleset().tileResources.getPtr(resourceName);
        if (resource == nullptr) {
            continue;
        }
        text += "\n" +
                models::translations::tr(components::extensions::getConsumesAmountString(
                    resourceName, amount, resource->isStockpiled()));
    }

    table->defaults().pad(2.0f).minWidth(40.0f);
    if (isFirstConstructionOfItsKind) {
        table->add(getProgressBar(constructionName)).minWidth(5.0f);
    } else {
        table->add().minWidth(5.0f);
    }
    table->add(images::ImageGetter::getConstructionPortrait(constructionName, 40.0f))
        .padRight(10.0f);
    table->add(components::extensions::toLabel(text)).expandX().fillX().left();

    if (queueExpander_->isOpen()) {
        if (constructionQueueIndex > 0 && cityScreen_.canCityBeChanged()) {
            table->add(getRaisePriorityButton(constructionQueueIndex, constructionName)).right();
        } else {
            table->add().right();
        }
        if (constructionQueueIndex != static_cast<int>(queue.size()) - 1 &&
            cityScreen_.canCityBeChanged()) {
            table->add(getLowerPriorityButton(constructionQueueIndex, constructionName)).right();
        } else {
            table->add().right();
        }
    }

    if (cityScreen_.canCityBeChanged()) {
        table->add(getRemoveFromQueueButton(constructionQueueIndex)).right();
    } else {
        table->add().right();
    }

    table->setTouchable(gdx::Touchable::enabled);

    components::input::onClick(*table, [this, constructionQueueIndex]() {
        selectQueueEntry(constructionQueueIndex);
    });
    if (cityScreen_.canCityBeChanged()) {
        popups::AnimatedMenuPopup::addContextMenu(
            *table,
            [this,
             table,
             constructionQueueIndex,
             constructionPtr = &construction]() -> std::shared_ptr<popups::AnimatedMenuPopup> {
                return selectQueueEntry(constructionQueueIndex, [&]() {
                    return popups::CityScreenConstructionMenu::create(
                        cityScreen_.getStage(),
                        *table,
                        cityView(),
                        *constructionPtr,
                        [this]() {
                            cityView().tryReassignPopulation();
                            cityScreen_.updateAsync();
                        });
                });
            });
    }

    return table;
}

void CityConstructionsTable::highlightQueueEntry(gdx::Table& queueEntry, bool highlight) {
    if (highlight) {
        queueEntry.setBackground(basescreen::BaseScreen::skinStrings.getUiBackground(
            "CityScreen/CityConstructionTable/QueueEntrySelected",
            std::nullopt,
            highlightColor_));
    } else {
        queueEntry.setBackground(basescreen::BaseScreen::skinStrings.getUiBackground(
            "CityScreen/CityConstructionTable/QueueEntry",
            std::nullopt,
            images::ImageGetter::charcoal()));
    }
}

std::shared_ptr<gdx::Group> CityConstructionsTable::getProgressBar(
    const std::string& constructionName) {
    const view::CityConstructionsView cityConstructions = cityView().constructions();
    const models::ruleset::IConstruction& construction =
        cityConstructions.getConstruction(constructionName);
    if (dynamic_cast<const models::ruleset::PerpetualConstruction*>(&construction) != nullptr) {
        return std::make_shared<gdx::Table>();
    }
    const int workDone = cityConstructions.getWorkDone(constructionName);
    if (workDone == 0) {
        return std::make_shared<gdx::Table>();
    }

    const auto* nonPerpetual =
        dynamic_cast<const models::ruleset::INonPerpetualConstruction*>(&construction);
    if (nonPerpetual == nullptr) {
        return std::make_shared<gdx::Table>();
    }
    const int prodCost = cityView().getConstructionProductionCost(*nonPerpetual);
    const float constructionPercentage =
        (prodCost > 0) ? (static_cast<float>(workDone) / static_cast<float>(prodCost)) : 0.0f;
    return images::ImageGetter::getProgressBarVertical(
        2.0f,
        30.0f,
        constructionPercentage,
        components::extensions::brighten(gdx::Color::BROWN, 0.5f),
        gdx::Color::WHITE);
}

std::shared_ptr<gdx::Table> CityConstructionsTable::getConstructionButton(
    const ConstructionButtonDTO& constructionButtonDTO) {
    const models::ruleset::IConstruction* construction = constructionButtonDTO.construction;
    auto pickConstructionButton = std::make_shared<gdx::Table>();
    pickConstructionButton->setTransform(false);
    pickConstructionButton->align(gdx::Align::left).pad(5.0f);
    pickConstructionButton->setTouchable(gdx::Touchable::enabled);

    highlightConstructionButton(
        *pickConstructionButton,
        !isSelectedQueueEntry() &&
            sameConstruction(cityScreen_.getSelectedConstruction(), construction));

    auto icon = images::ImageGetter::getConstructionPortrait(construction->name, 40.0f);
    pickConstructionButton->add(getProgressBar(construction->name)).padRight(5.0f);
    pickConstructionButton->add(icon).padRight(10.0f);

    auto constructionTable = std::make_shared<gdx::Table>();
    constructionTable->setTransform(false);
    auto resourceTable = std::make_shared<gdx::Table>();
    resourceTable->setTransform(false);

    const gdx::Color textColor =
        !constructionButtonDTO.rejectionReason.has_value() ? gdx::Color::WHITE : gdx::Color::RED;

    std::string statIcons;
    if (const auto* building = dynamic_cast<const models::ruleset::Building*>(construction)) {
        std::string icons;
        for (const models::stats::Stat stat : models::stats::StatUtil::entries()) {
            if (cityView().isStatRelated(stat, *building)) {
                icons += models::stats::StatUtil::character(stat);
            }
        }
        statIcons = " " + icons;
    }

    const std::string constructionNameText =
        models::translations::tr(construction->name, true) + statIcons;

    auto nameLabel = components::extensions::toLabel(
        constructionNameText, textColor, Constants::defaultFontSize, gdx::Align::left, true);
    nameLabel->setWrap(true);
    constructionTable->add(nameLabel)
        .width(cityScreen_.getStage().getWidth() / 5.0f)
        .expandX()
        .left()
        .row();

    resourceTable->add(components::extensions::toLabel(constructionButtonDTO.buttonText))
        .expandX()
        .left();
    if (constructionButtonDTO.resourcesRequired.has_value()) {
        for (const auto& [resource, amount] : *constructionButtonDTO.resourcesRequired) {
            const gdx::Color color =
                (constructionButtonDTO.rejectionReason.has_value() &&
                 constructionButtonDTO.rejectionReason->type ==
                     models::ruleset::RejectionReasonType::ConsumesResources)
                    ? gdx::Color::RED
                    : gdx::Color::WHITE;
            resourceTable->add(components::extensions::toLabel(
                                   models::translations::tr(amount), color))
                .expandX()
                .left()
                .padLeft(5.0f);
            resourceTable->add(images::ImageGetter::getResourcePortrait(resource, 15.0f))
                .padBottom(1.0f);
        }
    }
    for (const auto& [resourceName, amount] :
         cityView().getStockpiledResourceRequirements(*construction)) {
        const gdx::Color color =
            (constructionButtonDTO.rejectionReason.has_value() &&
             constructionButtonDTO.rejectionReason->type ==
                 models::ruleset::RejectionReasonType::ConsumesResources)
                ? gdx::Color::RED
                : gdx::Color::WHITE;
        resourceTable->add(std::make_shared<components::widgets::ColorMarkupLabel>(
                               std::to_string(amount), color))
            .expandX()
            .left()
            .padLeft(5.0f);
        resourceTable->add(images::ImageGetter::getResourcePortrait(resourceName, 15.0f))
            .padBottom(1.0f);
    }
    constructionTable->add(resourceTable).expandX().left();

    pickConstructionButton->add(constructionTable).expandX().left();

    if (!cannotAddConstructionToQueue(*construction)) {
        auto addIcon = images::ImageGetter::getImage("OtherIcons/New");
        addIcon->setColor(images::ImageGetter::charcoal());
        auto addToQueueButton = components::extensions::surroundWithCircle(addIcon, 40.0f);
        components::input::onClick(
            *addToQueueButton,
            models::UncivSound::Silent,
            [this, construction]() {
                // Since the pickConstructionButton.onClick adds the construction if it's selected,
                // this effectively adds the construction even if it's unselected
                cityScreen_.selectConstruction(*construction);
            });
        pickConstructionButton->add(addToQueueButton);
    }
    pickConstructionButton->row();

    // no rejection reason means we can build it!
    if (constructionButtonDTO.rejectionReason.has_value()) {
        pickConstructionButton->getColor().a = 0.9f;
        icon->getColor().a = 0.5f;
        if (constructionButtonDTO.rejectionReason->type !=
            models::ruleset::RejectionReasonType::ConsumesResources) {
            auto errorLabel = std::make_shared<components::widgets::ColorMarkupLabel>(
                constructionButtonDTO.rejectionReason->errorMessage, gdx::Color::RED);
            errorLabel->setWrap(true);
            pickConstructionButton->add(errorLabel)
                .colspan(tableColumnCount(*pickConstructionButton))
                .width(cityScreen_.getStage().getWidth() / 4.0f)
                .fillX()
                .left()
                .padTop(2.0f);
        }
    }

    components::input::onClick(*pickConstructionButton, [this, pickConstructionButton, construction]() {
        if (sameConstruction(cityScreen_.getSelectedConstruction(), construction)) {
            addConstructionToQueue(*construction);
        } else {
            cityScreen_.selectConstruction(*construction);
            highlightConstructionButton(
                *pickConstructionButton,
                true,
                true); // without, will highlight but with visible delay
        }
        selectedQueueEntry = -1;
        cityScreen_.updateAsync();
    });

    if (!cityScreen_.canCityBeChanged()) {
        return pickConstructionButton;
    }

    popups::AnimatedMenuPopup::addContextMenu(
        *pickConstructionButton,
        [this, pickConstructionButton, construction]() -> std::shared_ptr<popups::AnimatedMenuPopup> {
            if (!sameConstruction(cityScreen_.getSelectedConstruction(), construction)) {
                // Ensure context is visible
                cityScreen_.selectConstruction(*construction);
                highlightConstructionButton(*pickConstructionButton, true, true);
                cityScreen_.updateWithoutConstructionAndMap();
            }
            return popups::CityScreenConstructionMenu::create(
                cityScreen_.getStage(),
                *pickConstructionButton,
                cityView(),
                *construction,
                [this]() {
                    cityView().tryReassignPopulation();
                    cityScreen_.updateAsync();
                });
        });
    return pickConstructionButton;
}

void CityConstructionsTable::highlightConstructionButton(gdx::Table& pickConstructionButton,
                                                         bool highlight,
                                                         bool clearOthers) {
    // Lazy because possibly not needed (highlight true, clearOthers false) and slightly costly
    std::shared_ptr<gdx::NinePatchDrawable> unselectedCache;
    auto getUnselected = [&]() -> const std::shared_ptr<gdx::NinePatchDrawable>& {
        if (!unselectedCache) {
            unselectedCache = basescreen::BaseScreen::skinStrings.getUiBackground(
                "CityScreen/CityConstructionTable/PickConstructionButton",
                std::nullopt,
                images::ImageGetter::charcoal());
        }
        return unselectedCache;
    };

    if (highlight) {
        pickConstructionButton.setBackground(basescreen::BaseScreen::skinStrings.getUiBackground(
            "CityScreen/CityConstructionTable/PickConstructionButtonSelected",
            std::nullopt,
            highlightColor_));
    } else {
        pickConstructionButton.setBackground(getUnselected());
    }

    if (!clearOthers) {
        return;
    }

    // Using knowledge about Widget hierarchy - Making the Buttons their own class might be a better design.
    for (const auto& child : availableConstructionsTable_->getChildren()) {
        auto* categoryExpander =
            dynamic_cast<components::widgets::ExpanderTab*>(child.get());
        if (categoryExpander == nullptr || !categoryExpander->isOpen()) {
            continue;
        }
        if (!categoryExpander->innerTable) {
            continue;
        }
        for (const auto& innerChild : categoryExpander->innerTable->getChildren()) {
            auto* button = dynamic_cast<gdx::Table*>(innerChild.get());
            if (button == nullptr || button == &pickConstructionButton) {
                continue;
            }
            button->setBackground(getUnselected());
        }
    }

    if (!isSelectedQueueEntry()) {
        return;
    }

    // Same as above but worse - both buttons and headers are typed Table
    for (const auto& child : constructionsQueueTable_->getChildren()) {
        auto* button = dynamic_cast<gdx::Table*>(child.get());
        if (button == nullptr || button->getChildren().size() == 1) {
            continue; // Skip headers, they only have 1 Label
        }
        highlightQueueEntry(*button, false);
    }
    selectedQueueEntry = -1;
}

bool CityConstructionsTable::cannotAddConstructionToQueue(
    const models::ruleset::IConstruction& construction) const {
    const view::CityConstructionsView cityConstructions = cityView().constructions();
    const std::vector<std::string> queue =
        cityConstructions.constructionQueue(); // Read once for all the checks
    const bool isPerpetualInQueue =
        (dynamic_cast<const models::ruleset::PerpetualConstruction*>(&construction) != nullptr) &&
        (std::find(queue.begin(), queue.end(), construction.name) != queue.end());
    return !cityScreen_.canChangeState || cityView().isPuppet() ||
           !cityConstructions.canAddToQueue(construction, queue) || isPerpetualInQueue;
}

void CityConstructionsTable::addConstructionToQueue(
    const models::ruleset::IConstruction& construction) {
    // Some evil person decided to double tap real fast - #4977
    if (cannotAddConstructionToQueue(construction)) {
        return;
    }

    // UniqueType.CreatesOneImprovement support - don't add yet, postpone until target tile for the improvement is selected
    if (const auto* building = dynamic_cast<const models::ruleset::Building*>(&construction)) {
        if (building->hasCreateOneImprovementUnique()) {
            cityScreen_.startPickTileForCreatesOneImprovement(
                *building, models::stats::Stat::Gold, false);
            return;
        }
    }
    cityScreen_.stopPickTileForCreatesOneImprovement();

    audio::SoundPlayer::play(getConstructionSound(construction));

    cityView().tryAddToQueue(construction.name);
    if (!cityView().constructions().shouldBeDisplayed(
            construction)) { // For buildings - unlike units which can be queued multiple times
        cityScreen_.clearSelection();
    }
    const auto queue = cityView().constructions().constructionQueue();
    if (!queue.empty() && queue.front() == construction.name) {
        cityView().tryReassignPopulation();
    }
    cityScreen_.getGame().settings.addCompletedTutorialTask("Pick construction");
}

models::UncivSound CityConstructionsTable::getConstructionSound(
    const models::ruleset::IConstruction& construction) const {
    if (dynamic_cast<const models::ruleset::Building*>(&construction) != nullptr) {
        return models::UncivSound::Construction;
    }
    if (dynamic_cast<const models::ruleset::unit::BaseUnit*>(&construction) != nullptr) {
        return models::UncivSound::Promote;
    }
    if (&construction == &models::ruleset::PerpetualConstruction::gold()) {
        return models::UncivSound::Coin;
    }
    if (&construction == &models::ruleset::PerpetualConstruction::science()) {
        return models::UncivSound::Paper;
    }
    if (&construction == &models::ruleset::PerpetualConstruction::culture()) {
        return models::UncivSound::Policy;
    }
    if (&construction == &models::ruleset::PerpetualConstruction::faith()) {
        return models::UncivSound::Choir;
    }
    return models::UncivSound::Click;
}

std::shared_ptr<gdx::Table> CityConstructionsTable::getMovePriorityButton(
    int arrowDirection,
    components::input::KeyboardBinding binding,
    int constructionQueueIndex,
    const std::string& name,
    std::function<std::optional<int>(int)> movePriority) {
    auto button = std::make_shared<gdx::Table>();
    auto arrow = images::ImageGetter::getArrowImage(arrowDirection);
    arrow->setColor(images::ImageGetter::charcoal());
    button->add(components::extensions::surroundWithCircle(arrow, 40.0f));
    button->setTouchable(gdx::Touchable::enabled);

    // Don't bind the queue reordering keys here - those should affect only the selected entry, not all of them
    components::input::onActivation(
        *button,
        [this, button, constructionQueueIndex, name, movePriority = std::move(movePriority)]() {
            button->setTouchable(gdx::Touchable::disabled);
            const std::optional<int> newIndex = movePriority(constructionQueueIndex);
            if (!newIndex.has_value()) {
                return;
            }
            selectedQueueEntry = *newIndex;
            // Selection display may need to update as I can click the button of a non-selected entry.
            cityScreen_.selectConstruction(name);
            cityView().tryReassignPopulation();
            cityScreen_.updateAsync();
            updateQueueAndButtons(cityScreen_.getSelectedConstruction());
            // Not passing current button info - already outdated, our parent is already removed from the stage hierarchy and replaced
            ensureQueueEntryVisible();
        });
    if (selectedQueueEntry == constructionQueueIndex) {
        components::input::keyShortcuts(*button).add(binding); // This binds without automatic tooltip
        components::addTooltip(*button, binding);
    }
    return button;
}

std::shared_ptr<gdx::Table> CityConstructionsTable::getRaisePriorityButton(
    int constructionQueueIndex,
    const std::string& name) {
    return getMovePriorityButton(
        gdx::Align::top,
        components::input::KeyboardBinding::RaisePriority,
        constructionQueueIndex,
        name,
        [this](int idx) { return cityView().tryRaisePriority(idx); });
}

std::shared_ptr<gdx::Table> CityConstructionsTable::getLowerPriorityButton(
    int constructionQueueIndex,
    const std::string& name) {
    return getMovePriorityButton(
        gdx::Align::bottom,
        components::input::KeyboardBinding::LowerPriority,
        constructionQueueIndex,
        name,
        [this](int idx) { return cityView().tryLowerPriority(idx); });
}

std::shared_ptr<gdx::Table> CityConstructionsTable::getRemoveFromQueueButton(
    int constructionQueueIndex) {
    auto tab = std::make_shared<gdx::Table>();
    tab->add(components::extensions::surroundWithCircle(
        images::ImageGetter::getImage("OtherIcons/Stop"), 40.0f));
    tab->setTouchable(gdx::Touchable::enabled);
    const auto alive = aliveToken_;
    components::input::onClick(*tab, [this, alive, tab, constructionQueueIndex]() {
        tab->setTouchable(gdx::Touchable::disabled);
        utils::Concurrency::run([this, alive, constructionQueueIndex]() {
            if (!alive || !alive->load()) {
                return;
            }
            const bool success = cityView().tryRemoveFromQueue(constructionQueueIndex, false);
            if (!success) {
                utils::Concurrency::runOnGLThread([this, alive]() {
                    if (alive && alive->load()) {
                        cityScreen_.updateAsync();
                    }
                });
                return;
            }
            cityView().tryReassignPopulation();
            utils::Concurrency::runOnGLThread([this, alive, constructionQueueIndex]() {
                if (!alive || !alive->load()) {
                    return;
                }
                cityScreen_.clearSelection();
                // Select next entry in list if available.
                // If the last one was deleted, select the new last one.
                const int lastIndex =
                    static_cast<int>(cityView().constructions().constructionQueue().size()) - 1;
                selectQueueEntry(std::min(constructionQueueIndex, lastIndex), []() {});
            });
        });
    });
    return tab;
}

std::shared_ptr<gdx::Table> CityConstructionsTable::getHeader(const std::string& title) {
    auto table = std::make_shared<gdx::Table>();
    table->setBackground(basescreen::BaseScreen::skinStrings.getUiBackground(
        "CityScreen/CityConstructionTable/Header",
        std::nullopt,
        basescreen::BaseScreen::skinStrings.skinConfig.baseColor));
    components::extensions::addCell(
        *table,
        components::extensions::toLabel(title, gdx::Color::WHITE, Constants::headingFontSize));
    table->pad(4.0f);
    return table;
}

void CityConstructionsTable::ensureQueueEntryVisible() {
    if (gdx::Actor* selectedButton = getSelectedQueueButton()) {
        constructionsQueueScrollPane_->scrollTo(
            2.0f,
            selectedButton->getY(),
            selectedButton->getWidth(),
            selectedButton->getHeight(),
            true,
            true);
    }
}

gdx::Actor* CityConstructionsTable::getSelectedQueueButton() {
    if (selectedQueueEntry == 0) {
        const auto& cells = constructionsQueueTable_->getCells();
        if (cells.empty() || !cells[0]) {
            return nullptr;
        }
        return cells[0]->actor.get();
    }
    const int queueSize = static_cast<int>(cityView().constructions().constructionQueue().size());
    if (selectedQueueEntry > 0 && selectedQueueEntry < queueSize) {
        // *2 because it's always the entry and a separator
        const auto& cells = queueExpander_->innerTable->getCells();
        const int index = selectedQueueEntry * 2 - 2;
        if (index < 0 || index >= static_cast<int>(cells.size()) ||
            !cells[static_cast<std::size_t>(index)]) {
            return nullptr;
        }
        return cells[static_cast<std::size_t>(index)]->actor.get();
    }
    return nullptr;
}

void CityConstructionsTable::resizeAvailableConstructionsScrollPane() {
    const float maxScrollHeight =
        (lowerTableScrollCell_ != nullptr && lowerTableScrollCell_->maxHeight_.has_value())
            ? *lowerTableScrollCell_->maxHeight_
            : availableConstructionsTable_->getPrefHeight();
    availableConstructionsScrollPane_->setHeight(
        std::min(availableConstructionsTable_->getPrefHeight(), maxScrollHeight));
    lowerTable_->pack();
}

void CityConstructionsTable::addCategory(
    gdx::Table& targetTable,
    const std::string& title,
    const std::vector<std::shared_ptr<gdx::Table>>& list,
    float prefWidth,
    components::input::KeyboardBinding toggleKey) {
    addCategory(targetTable, title, list, prefWidth, toggleKey, !cityScreen_.isCrampedPortrait());
}

void CityConstructionsTable::addCategory(
    gdx::Table& targetTable,
    const std::string& title,
    const std::vector<std::shared_ptr<gdx::Table>>& list,
    float prefWidth,
    components::input::KeyboardBinding toggleKey,
    bool startsOutOpened) {
    if (list.empty()) {
        return;
    }

    if (tableRowCount(targetTable) > 0) {
        components::extensions::addSeparator(targetTable);
    }

    components::widgets::ExpanderTab::Config config;
    config.title = title;
    config.startsOutOpened = startsOutOpened;
    config.defaultPad = 0.0f;
    config.expanderWidth = prefWidth;
    config.persistenceID = "CityConstruction." + title;
    config.toggleKeyName = components::input::KeyboardBindingUtil::name(toggleKey);
    config.onChange = [this]() { resizeAvailableConstructionsScrollPane(); };
    config.initContent = [list](gdx::Table& inner) {
        for (const auto& table : list) {
            components::extensions::addSeparator(inner, std::nullopt, 1);
            inner.add(table).left().row();
        }
    };

    auto expander = std::make_shared<components::widgets::ExpanderTab>(std::move(config));
    targetTable.add(expander).width(prefWidth).growX().row();
}

} // namespace unciv::ui::screens::cityscreen
