#include "unciv/ui/popups/CityScreenConstructionMenu.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/PerpetualConstruction.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"
#include "unciv/view/CityConstructionsView.hpp"
#include "unciv/view/CivView.hpp"

#include <cstddef>
#include <utility>

namespace unciv::ui::popups {

namespace {

int indexOfInQueue(const std::vector<std::string>& queue, const std::string& target) {
    for (std::size_t i = 0; i < queue.size(); ++i) {
        if (queue[i] == target) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

} // namespace

CityScreenConstructionMenu::CityScreenConstructionMenu(
    gdx::Stage& stage,
    const gdx::Actor& positionNextTo,
    view::CityView cityView,
    const models::ruleset::IConstruction& construction,
    std::function<void()> onButtonClicked)
    : AnimatedMenuPopup(stage, positionNextTo),
      cityView_(std::move(cityView)),
      construction_(&construction),
      onButtonClicked_(std::move(onButtonClicked)),
      constructionName_(construction.name),
      myIndex_(indexOfInQueue(cityView_.constructions().constructionQueue(), constructionName_)) {
    initializeMenu();
}

CityScreenConstructionMenu::CityScreenConstructionMenu(
    DeferShowTag tag,
    gdx::Stage& stage,
    const gdx::Actor& positionNextTo,
    view::CityView cityView,
    const models::ruleset::IConstruction& construction,
    std::function<void()> onButtonClicked)
    : AnimatedMenuPopup(tag, stage, positionNextTo),
      cityView_(std::move(cityView)),
      construction_(&construction),
      onButtonClicked_(std::move(onButtonClicked)),
      constructionName_(construction.name),
      myIndex_(indexOfInQueue(cityView_.constructions().constructionQueue(), constructionName_)) {
    initializeMenu();
}

std::shared_ptr<CityScreenConstructionMenu> CityScreenConstructionMenu::create(
    gdx::Stage& stage,
    const gdx::Actor& positionNextTo,
    view::CityView cityView,
    const models::ruleset::IConstruction& construction,
    std::function<void()> onButtonClicked) {
    std::shared_ptr<CityScreenConstructionMenu> menu(new CityScreenConstructionMenu(
        DeferShowTag{},
        stage,
        positionNextTo,
        std::move(cityView),
        construction,
        std::move(onButtonClicked)));
    menu->scheduleCreateAndShow();
    return menu;
}

void CityScreenConstructionMenu::initializeMenu() {
    setName("CityScreenConstructionMenu");
    closeListeners.push_back([this]() {
        if (anyButtonWasClicked() && onButtonClicked_) {
            onButtonClicked_();
        }
    });
}

int CityScreenConstructionMenu::queueSizeWithoutPerpetual() const {
    const std::vector<std::string> queue = cityView_.constructions().constructionQueue();
    const auto& perpetualMap = models::ruleset::PerpetualConstruction::perpetualConstructionsMap();
    int count = 0;
    for (const std::string& entry : queue) {
        if (!perpetualMap.contains(entry)) {
            ++count;
        }
    }
    return count;
}

bool CityScreenConstructionMenu::isPerpetual() const {
    return dynamic_cast<const models::ruleset::PerpetualConstruction*>(construction_) != nullptr;
}

bool CityScreenConstructionMenu::isIdleConstruction() const {
    return construction_ == &models::ruleset::PerpetualConstruction::idle() ||
           dynamic_cast<const models::ruleset::PerpetualConstruction::IdleType*>(construction_) !=
               nullptr;
}

std::vector<view::CityView> CityScreenConstructionMenu::candidateCities() const {
    std::vector<view::CityView> result;
    for (const view::CityView& city : cityView_.viewingCiv().cityViews()) {
        if (!city.isPuppet() && !city.isInResistance() && !city.isBeingRazed()) {
            result.push_back(city);
        }
    }
    return result;
}

bool CityScreenConstructionMenu::allCitiesEntryValid(
    const std::function<bool(const view::CityView&)>& predicate) const {
    if (cityView_.viewingCiv().cityViews().size() <= 1) {
        return false;
    }
    if (const auto* building = dynamic_cast<const models::ruleset::Building*>(construction_)) {
        if (building->type() != models::ruleset::Building::BuildingType::Building) {
            return false;
        }
    }
    for (const view::CityView& city : candidateCities()) {
        if (predicate(city)) {
            return true;
        }
    }
    return false;
}

void CityScreenConstructionMenu::forAllCities(const std::function<void(view::CityView&)>& action) {
    std::vector<view::CityView> cities = candidateCities();
    for (view::CityView& city : cities) {
        action(city);
    }
}

std::shared_ptr<gdx::Table> CityScreenConstructionMenu::createContentTable() {
    using components::input::KeyboardBinding;

    std::shared_ptr<gdx::Table> table = AnimatedMenuPopup::createContentTable();
    if (!table) {
        return nullptr;
    }

    if (canMoveQueueTop()) {
        table->add(getButton("Move to the top of the queue",
                             KeyboardBinding::RaisePriority,
                             [this]() { moveQueueTop(); }))
            .row();
    }
    if (canMoveQueueEnd()) {
        table->add(getButton("Move to the end of the queue",
                             KeyboardBinding::LowerPriority,
                             [this]() { moveQueueEnd(); }))
            .row();
    }
    if (canAddQueueTop()) {
        table->add(getButton("Add to the top of the queue",
                             KeyboardBinding::AddConstructionTop,
                             [this]() { addQueueTop(); }))
            .row();
    }
    if (canAddAllQueues()) {
        table->add(getButton("Add to the queue in all cities",
                             KeyboardBinding::AddConstructionAll,
                             [this]() { addAllQueues(); }))
            .row();
    }
    if (canAddAllQueuesTop()) {
        table->add(getButton("Add or move to the top in all cities",
                             KeyboardBinding::AddConstructionAllTop,
                             [this]() { addAllQueuesTop(); }))
            .row();
    }
    if (canRemoveAllQueues()) {
        table->add(getButton("Remove from the queue in all cities",
                             KeyboardBinding::RemoveConstructionAll,
                             [this]() { removeAllQueues(); }))
            .row();
    }
    if (canDisable()) {
        table->add(getButton("Disable in this city",
                             KeyboardBinding::BuildDisabled,
                             [this]() { disableEntry(); }))
            .row();
    }
    if (canDisableAll()) {
        table->add(getButton("Disable in all cities",
                             KeyboardBinding::None,
                             [this]() { disableEntryInAllCities(); }))
            .row();
    }
    if (canEnable()) {
        table->add(getButton("Enable in this city",
                             KeyboardBinding::BuildDisabled,
                             [this]() { enableEntry(); }))
            .row();
    }
    if (canEnableAll()) {
        table->add(getButton("Enable in all cities",
                             KeyboardBinding::None,
                             [this]() { enableEntryInAllCities(); }))
            .row();
    }

    return table->getCells().empty() ? nullptr : table;
}

bool CityScreenConstructionMenu::canMoveQueueTop() const {
    if (isPerpetual()) {
        return false;
    }
    return myIndex_ > 0;
}

void CityScreenConstructionMenu::moveQueueTop() {
    cityView_.tryMoveEntryToTop(myIndex_);
}

bool CityScreenConstructionMenu::canMoveQueueEnd() const {
    if (isPerpetual()) {
        return false;
    }
    return myIndex_ >= 0 && myIndex_ < (queueSizeWithoutPerpetual() - 1);
}

void CityScreenConstructionMenu::moveQueueEnd() {
    cityView_.tryMoveEntryToEnd(myIndex_);
}

bool CityScreenConstructionMenu::isConstructionImprovementCreationBuilding() const {
    const auto* building = dynamic_cast<const models::ruleset::Building*>(construction_);
    return building != nullptr && building->hasCreateOneImprovementUnique();
}

bool CityScreenConstructionMenu::canAddQueueTop() const {
    return !isPerpetual() &&
           cityView_.constructions().canAddToQueue(*construction_) &&
           !isConstructionImprovementCreationBuilding();
}

void CityScreenConstructionMenu::addQueueTop() {
    cityView_.tryAddToQueueConstruction(*construction_, /*addToTop=*/true);
}

bool CityScreenConstructionMenu::canAddAllQueues() const {
    return allCitiesEntryValid([this](const view::CityView& city) {
        const view::CityConstructionsView constructions = city.constructions();
        const std::vector<std::string> queue = constructions.constructionQueue();
        return constructions.canAddToQueue(*construction_, queue) &&
               !isConstructionImprovementCreationBuilding() &&
               // A Perpetual that is already queued can still be added according to canAddToQueue,
               // but here we do not want to count that.
               !(isPerpetual() && gdx::contains(queue, constructionName_));
    });
}

void CityScreenConstructionMenu::addAllQueues() {
    forAllCities([this](view::CityView& city) {
        city.tryAddToQueueConstruction(*construction_);
    });
}

bool CityScreenConstructionMenu::canAddAllQueuesTop() const {
    return !isPerpetual() && allCitiesEntryValid([this](const view::CityView& city) {
               const view::CityConstructionsView constructions = city.constructions();
               const std::vector<std::string> queue = constructions.constructionQueue();
               return (constructions.canAddToQueue(*construction_, queue) &&
                       !isConstructionImprovementCreationBuilding()) ||
                      indexOfInQueue(queue, constructionName_) > 0;
           });
}

void CityScreenConstructionMenu::addAllQueuesTop() {
    forAllCities([this](view::CityView& city) {
        const std::vector<std::string> queue = city.constructions().constructionQueue();
        const int index = indexOfInQueue(queue, constructionName_);
        if (index > 0) {
            city.tryMoveEntryToTop(index);
        } else {
            city.tryAddToQueueConstruction(*construction_, /*addToTop=*/true);
        }
    });
}

bool CityScreenConstructionMenu::canRemoveAllQueues() const {
    return allCitiesEntryValid([this](const view::CityView& city) {
        return view::isBeingConstructedOrEnqueued(city.constructions(), constructionName_);
    });
}

void CityScreenConstructionMenu::removeAllQueues() {
    forAllCities([this](view::CityView& city) {
        city.tryRemoveAllByName(constructionName_);
    });
}

bool CityScreenConstructionMenu::canDisable() const {
    return !cityView_.getDisabledConstructions().contains(constructionName_) &&
           !isIdleConstruction();
}

bool CityScreenConstructionMenu::canDisableAll() const {
    return !cityView_.viewingCiv().isCivConstructionDisabled(constructionName_) &&
           !isIdleConstruction();
}

void CityScreenConstructionMenu::disableEntry() {
    cityView_.tryDisableConstruction(constructionName_);
}

void CityScreenConstructionMenu::disableEntryInAllCities() {
    cityView_.viewingCiv().tryDisableCivConstruction(constructionName_);
}

bool CityScreenConstructionMenu::canEnable() const {
    return cityView_.getDisabledConstructions().contains(constructionName_);
}

bool CityScreenConstructionMenu::canEnableAll() const {
    return cityView_.viewingCiv().isCivConstructionDisabled(constructionName_);
}

void CityScreenConstructionMenu::enableEntry() {
    cityView_.tryEnableConstruction(constructionName_);
}

void CityScreenConstructionMenu::enableEntryInAllCities() {
    cityView_.viewingCiv().tryEnableCivConstruction(constructionName_);
}

} // namespace unciv::ui::popups
