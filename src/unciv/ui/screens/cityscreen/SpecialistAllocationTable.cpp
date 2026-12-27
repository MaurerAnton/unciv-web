#include "unciv/ui/screens/cityscreen/SpecialistAllocationTable.hpp"

#include "gdx/Graphics.hpp"
#include "unciv/Constants.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/Specialist.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/models/stats/Stats.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/UncivTooltip.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"
#include "unciv/ui/components/widgets/IconCircleGroup.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/view/CityView.hpp"

#include <algorithm>
#include <mutex>
#include <optional>
#include <utility>
#include <vector>

namespace unciv::ui::screens::cityscreen {

namespace {

std::mutex& specialistHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

SpecialistAllocationTable::RuntimeHooks& specialistHooksSlot() {
    static SpecialistAllocationTable::RuntimeHooks hooks;
    return hooks;
}

} // namespace

void SpecialistAllocationTable::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(specialistHooksMutex());
    specialistHooksSlot() = std::move(hooks);
}

SpecialistAllocationTable::RuntimeHooks SpecialistAllocationTable::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(specialistHooksMutex());
    return specialistHooksSlot();
}

void SpecialistAllocationTable::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(specialistHooksMutex());
    specialistHooksSlot() = RuntimeHooks{};
}

SpecialistAllocationTable::SpecialistAllocationTable(CityScreen& cityScreen)
    : gdx::Table(), cityScreen_(&cityScreen), smallButtonStyle_() {}

view::CityView* SpecialistAllocationTable::resolveCityView() const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getCityView && cityScreen_ != nullptr) {
        return hooks.getCityView(*cityScreen_);
    }
    return nullptr;
}

bool SpecialistAllocationTable::canChangeState() const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.canChangeState && cityScreen_ != nullptr) {
        return hooks.canChangeState(*cityScreen_);
    }
    return false;
}

bool SpecialistAllocationTable::canCityBeChanged() const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.canCityBeChanged && cityScreen_ != nullptr) {
        return hooks.canCityBeChanged(*cityScreen_);
    }
    const view::CityView* cityView = resolveCityView();
    return canChangeState() && cityView != nullptr && !cityView->isPuppet();
}

void SpecialistAllocationTable::update() {
    // 5 columns: "-" unassignButton, AllocationTable, "+" assignButton, SeparatorVertical, SpecialistsStatsTable
    clearChildren();
    clearListeners();

    view::CityView* cityView = resolveCityView();
    if (cityView == nullptr) {
        pack();
        return;
    }

    // Auto/Manual Specialists Toggle
    if (canCityBeChanged()) {
        const gdx::TextButton::TextButtonStyle styleCopy =
            static_cast<const gdx::TextButton::TextButtonStyle&>(smallButtonStyle_);
        std::shared_ptr<gdx::TextButton> toggleButton;
        if (cityView->manualSpecialists()) {
            toggleButton = components::extensions::toTextButton(
                "Manual Specialists",
                std::optional<gdx::TextButton::TextButtonStyle>(styleCopy));
            components::input::onActivation(*toggleButton, [this]() {
                if (view::CityView* cv = resolveCityView()) {
                    cv->tryDisableManualSpecialists();
                }
                const RuntimeHooks hooks = getRuntimeHooks();
                if (hooks.updateAsync && cityScreen_ != nullptr) {
                    hooks.updateAsync(*cityScreen_);
                }
            });
        } else {
            toggleButton = components::extensions::toTextButton(
                "Auto Specialists",
                std::optional<gdx::TextButton::TextButtonStyle>(styleCopy));
            components::input::onActivation(*toggleButton, [this]() {
                if (view::CityView* cv = resolveCityView()) {
                    cv->tryEnableManualSpecialists();
                }
                update();
            });
        }
        add(std::move(toggleButton)).colspan(5).row();
    }

    // Since getMaxSpecialists is a Counter, sort alphabetically (without collator) for consistency
    const auto maxSpecialistsCounter = cityView->getMaxSpecialists();
    std::vector<std::pair<std::string, int>> sortedSpecialists;
    sortedSpecialists.reserve(maxSpecialistsCounter.size());
    for (const auto& [specialistName, maxCount] : maxSpecialistsCounter.entries()) {
        sortedSpecialists.emplace_back(specialistName, maxCount);
    }
    std::sort(sortedSpecialists.begin(), sortedSpecialists.end(),
              [](const auto& lhs, const auto& rhs) { return lhs.first < rhs.first; });

    const auto& rulesetSpecialists = cityView->getRuleset().specialists;
    const auto& newSpecialists = cityView->getNewSpecialists();
    const bool editable = canChangeState();

    for (const auto& [specialistName, maxSpecialists] : sortedSpecialists) {
        if (!rulesetSpecialists.contains(specialistName)) {
            // Specialist does not exist in this ruleset (probably a mod)
            continue;
        }
        const int assignedSpecialists = newSpecialists.get(specialistName);

        if (editable) {
            add(getUnassignButton(assignedSpecialists, specialistName));
        }
        add(getAllocationTable(assignedSpecialists, maxSpecialists, specialistName)).pad(10.0f);
        if (editable) {
            add(getAssignButton(assignedSpecialists, maxSpecialists, specialistName));
        }

        components::extensions::addSeparatorVertical(*this).pad(10.0f);
        add(getSpecialistStatsTable(specialistName)).row();
    }

    pack();
}

std::shared_ptr<gdx::Table> SpecialistAllocationTable::getAllocationTable(
    int assignedSpecialists,
    int maxSpecialists,
    const std::string& specialistName) const {
    auto specialistIconTable = std::make_shared<gdx::Table>();
    const view::CityView* cityView = resolveCityView();
    if (cityView == nullptr) {
        return specialistIconTable;
    }
    const auto* specialistObject = cityView->getRuleset().specialists.getPtr(specialistName);
    if (specialistObject == nullptr) {
        return specialistIconTable;
    }

    for (int i = 1; i <= maxSpecialists; ++i) {
        const gdx::Color color =
            (i <= assignedSpecialists) ? specialistObject->colorObject() : gdx::Color::GRAY;
        auto icon = images::ImageGetter::getSpecialistIcon(color);
        specialistIconTable->add(std::move(icon)).size(30.0f);
        if (i % 5 == 0) {
            specialistIconTable->row();
        }
    }
    components::addTooltip(*specialistIconTable, specialistName, 24.0f);
    return specialistIconTable;
}

std::shared_ptr<gdx::Actor> SpecialistAllocationTable::getAssignButton(
    int assignedSpecialists,
    int maxSpecialists,
    const std::string& specialistName) {
    const view::CityView* cityView = resolveCityView();
    if (cityView == nullptr || assignedSpecialists >= maxSpecialists || cityView->isPuppet()) {
        return std::make_shared<gdx::Table>();
    }

    auto plusLabel = components::extensions::toLabel(
        "+", images::ImageGetter::charcoal(), Constants::headingFontSize);
    plusLabel->setAlignment(gdx::Align::center);

    auto assignButton = std::make_shared<components::widgets::IconCircleGroup<gdx::Label>>(
        30.0f, std::move(plusLabel), true, gdx::Color::WHITE);
    if (assignButton->circle) {
        assignButton->circle->setColor(components::extensions::darken(gdx::Color::GREEN, 0.2f));
    }

    components::input::onClick(*assignButton, [this, specialistName]() {
        if (view::CityView* cv = resolveCityView()) {
            cv->tryAssignSpecialist(specialistName);
        }
        const RuntimeHooks hooks = getRuntimeHooks();
        if (hooks.updateAsync && cityScreen_ != nullptr) {
            hooks.updateAsync(*cityScreen_);
        }
    });

    if (cityView->getFreePopulation() == 0 || !canChangeState()) {
        assignButton->clearChildren();
        assignButton->clearListeners();
    }
    return assignButton;
}

std::shared_ptr<gdx::Actor> SpecialistAllocationTable::getUnassignButton(
    int assignedSpecialists,
    const std::string& specialistName) {
    const view::CityView* cityView = resolveCityView();

    auto minusLabel = components::extensions::toLabel(
        "-", images::ImageGetter::charcoal(), Constants::headingFontSize);
    minusLabel->setAlignment(gdx::Align::center);

    auto unassignButton = std::make_shared<components::widgets::IconCircleGroup<gdx::Label>>(
        30.0f, std::move(minusLabel), true, gdx::Color::WHITE);
    if (unassignButton->circle) {
        unassignButton->circle->setColor(components::extensions::darken(gdx::Color::RED, 0.1f));
    }

    components::input::onClick(*unassignButton, [this, specialistName]() {
        if (view::CityView* cv = resolveCityView()) {
            cv->tryUnassignSpecialist(specialistName);
        }
        const RuntimeHooks hooks = getRuntimeHooks();
        if (hooks.updateAsync && cityScreen_ != nullptr) {
            hooks.updateAsync(*cityScreen_);
        }
    });

    if (assignedSpecialists <= 0 || (cityView != nullptr && cityView->isPuppet())) {
        unassignButton->setVisible(false);
    }
    if (!canChangeState()) {
        unassignButton->clearChildren();
        unassignButton->clearListeners();
    }
    return unassignButton;
}

std::shared_ptr<gdx::Table> SpecialistAllocationTable::getSpecialistStatsTable(
    const std::string& specialistName) const {
    auto specialistStatTable = std::make_shared<gdx::Table>();
    specialistStatTable->defaults().padBottom(5.0f).padTop(5.0f);

    const view::CityView* cityView = resolveCityView();
    if (cityView == nullptr) {
        return specialistStatTable;
    }

    const models::stats::Stats specialistStats = cityView->getStatsOfSpecialist(specialistName);
    const auto* specialist = cityView->getRuleset().specialists.getPtr(specialistName);
    if (specialist == nullptr) {
        return specialistStatTable;
    }

    float maxStat = 0.0f;
    bool hasAnyStat = false;
    for (const auto& entry : specialistStats) {
        if (!hasAnyStat || entry.value > maxStat) {
            maxStat = entry.value;
            hasAnyStat = true;
        }
    }

    const gdx::Color lightGreen(0x7fff7fffu);
    int itemsInRow = 0;

    auto addWrapping = [&](int value, const gdx::Color& labelColor,
                           std::shared_ptr<gdx::Actor> icon) {
        specialistStatTable->add(
            components::extensions::toLabel(models::translations::tr(value), labelColor));
        specialistStatTable->add(std::move(icon)).size(20.0f).padRight(10.0f);

        ++itemsInRow;
        if (itemsInRow % 3 == 0) {
            itemsInRow = 0;
            specialistStatTable->row();
        }
    };

    // Show GPP points first, sorted by unit name without collator for deterministic ordering
    std::vector<std::pair<std::string, int>> sortedGpp;
    sortedGpp.reserve(specialist->greatPersonPoints.size());
    for (const auto& [gpName, gpPoints] : specialist->greatPersonPoints.entries()) {
        sortedGpp.emplace_back(gpName, gpPoints);
    }
    std::sort(sortedGpp.begin(), sortedGpp.end(),
              [](const auto& lhs, const auto& rhs) { return lhs.first < rhs.first; });

    for (const auto& [gpName, gpPoints] : sortedGpp) {
        const auto* greatPerson = cityView->getRuleset().units.getPtr(gpName);
        if (greatPerson == nullptr) {
            continue;
        }
        addWrapping(gpPoints, gdx::Color::GOLD,
                    images::ImageGetter::getUnitIcon(*greatPerson, gdx::Color::GOLD));
    }

    // Iterate Stats in canonical Stat order (skipping zeroes); highlight max yield values in green
    for (const auto& [stat, value] : specialistStats) {
        const gdx::Color& color = (hasAnyStat && value == maxStat) ? lightGreen : gdx::Color::WHITE;
        addWrapping(static_cast<int>(value), color,
                    images::ImageGetter::getStatIcon(models::stats::StatUtil::name(stat)));
    }

    return specialistStatTable;
}

std::shared_ptr<components::widgets::ExpanderTab> SpecialistAllocationTable::asExpander(
    std::function<void()> onChange) {
    std::shared_ptr<SpecialistAllocationTable> self =
        std::dynamic_pointer_cast<SpecialistAllocationTable>(weak_from_this().lock());
    if (!self) {
        self = std::shared_ptr<SpecialistAllocationTable>(std::shared_ptr<void>{}, this);
    }

    components::widgets::ExpanderTab::Config config;
    config.title = "{Specialists}:";
    config.fontSize = Constants::defaultFontSize;
    config.persistenceID = std::string("CityStatsTable.Specialists");
    config.startsOutOpened = true;
    config.toggleKeyName =
        components::input::KeyboardBindingUtil::name(
            components::input::KeyboardBinding::SpecialistDetail);
    config.onChange = std::move(onChange);
    config.initContent = [self](gdx::Table& inner) {
        inner.add(self);
        self->update();
    };
    return std::make_shared<components::widgets::ExpanderTab>(std::move(config));
}

} // namespace unciv::ui::screens::cityscreen
