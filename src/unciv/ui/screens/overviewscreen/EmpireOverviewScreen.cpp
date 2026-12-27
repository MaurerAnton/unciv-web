#include "unciv/ui/screens/overviewscreen/EmpireOverviewScreen.hpp"

#include "gdx/Graphics.hpp"
#include "unciv/Constants.hpp"
#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"
#include "unciv/ui/images/ImageGetter.hpp"

#include <mutex>
#include <utility>

namespace unciv::ui::screens::overviewscreen {

namespace {

std::mutex& overviewScreenHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

EmpireOverviewScreen::RuntimeHooks& overviewScreenHooksStorage() {
    static EmpireOverviewScreen::RuntimeHooks hooks;
    return hooks;
}

} // namespace

EmpireOverviewScreen::EmpireOverviewScreen(
    view::CivView viewingPlayerArg,
    std::optional<EmpireOverviewCategories> defaultCategory,
    const std::string& selection)
    : basescreen::BaseScreen(),
      centerAreaHeight(stage ? stage->getHeight() - 82.0f : 0.0f),
      viewingPlayer_(std::move(viewingPlayerArg)) {
    EmpireOverviewCategoriesUtil::ensurePersistableDeserializersRegistered();

    auto& persistState = getPersistState();
    const EmpireOverviewCategories selectCategory =
        defaultCategory.value_or(
            EmpireOverviewCategoriesUtil::fromOverviewCategory(persistState.last));
    const float iconSize = static_cast<float>(Constants::defaultFontSize);

    const float stageW = stage ? stage->getWidth() : 0.0f;
    tabbedPager_ = std::make_shared<components::widgets::TabbedPager>(
        stageW,
        stageW,
        centerAreaHeight,
        centerAreaHeight,
        Constants::defaultFontSize,
        gdx::Color::WHITE,
        gdx::Color::BLUE,
        std::nullopt,
        10.0f,
        gdx::Color::WHITE,
        nullptr,
        static_cast<int>(EmpireOverviewCategoriesUtil::entries().size()));

    for (EmpireOverviewCategories category : EmpireOverviewCategoriesUtil::entries()) {
        const EmpireOverviewTabState tabState =
            EmpireOverviewCategoriesUtil::testState(category, viewingPlayer_);
        if (tabState == EmpireOverviewTabState::Hidden) {
            continue;
        }
        const std::string& catIconName = EmpireOverviewCategoriesUtil::iconName(category);
        std::shared_ptr<gdx::Actor> icon;
        if (!catIconName.empty()) {
            icon = images::ImageGetter::getImage(catIconName);
        }
        const auto persisted =
            persistState.get(EmpireOverviewCategoriesUtil::toOverviewCategory(category));
        auto pageObject = EmpireOverviewCategoriesUtil::createTab(
            category, viewingPlayer_, *this, persisted);
        if (!pageObject) {
            continue;
        }
        pageObject->pad(10.0f, 0.0f, 10.0f, 0.0f);
        pageObjects_.insertOrAssign(category, pageObject);

        const int index = tabbedPager_->addPage(
            EmpireOverviewCategoriesUtil::name(category),
            pageObject,
            std::move(icon),
            iconSize,
            -1,
            false,
            tabState != EmpireOverviewTabState::Normal,
            EmpireOverviewCategoriesUtil::shortcutKey(category),
            EmpireOverviewCategoriesUtil::scrollAlign(category));
        if (category == selectCategory) {
            tabbedPager_->selectPage(index);
            selectTab(pageObject.get(), selection);
        }
    }

    models::metadata::OverviewPersistableData::MapType pageData;
    for (const auto& [category, page] : pageObjects_) {
        if (page) {
            pageData.insertOrAssign(
                EmpireOverviewCategoriesUtil::toOverviewCategory(category),
                page->persistableData);
        }
    }
    persistState.update(pageData);

    auto closeButton = components::extensions::getCloseButton(
        50.0f,
        std::nullopt,
        std::nullopt,
        gdx::Color::RED,
        [this]() { getGame().popScreen(); });
    tabbedPager_->decorateHeader(std::move(closeButton));

    tabbedPager_->setFillParent(true);
    if (stage) {
        stage->addActor(tabbedPager_);
    }

    globalShortcuts.add(components::input::KeyboardBinding::Civilopedia,
                        [this]() { openCivilopedia(); });
}

void EmpireOverviewScreen::dispose() {
    if (tabbedPager_) {
        tabbedPager_->selectPage(-1);
    }
    basescreen::BaseScreen::dispose();
}

models::ruleset::Ruleset EmpireOverviewScreen::getCivilopediaRuleset() {
    return viewingPlayer_.ruleset();
}

std::shared_ptr<basescreen::BaseScreen> EmpireOverviewScreen::recreate() {
    if (tabbedPager_) {
        // Trigger deselect on the old instance so tabs can persist their state.
        tabbedPager_->selectPage(-1);
    }
    return std::make_shared<EmpireOverviewScreen>(
        viewingPlayer_,
        EmpireOverviewCategoriesUtil::fromOverviewCategory(getPersistState().last));
}

void EmpireOverviewScreen::resizePage(EmpireOverviewTab& tab) {
    if (!tabbedPager_) {
        return;
    }
    for (const auto& [category, page] : pageObjects_) {
        if (page.get() == &tab) {
            tabbedPager_->replacePage(EmpireOverviewCategoriesUtil::name(category), page);
            return;
        }
    }
}

void EmpireOverviewScreen::select(EmpireOverviewCategories category,
                                  const std::string& selection) {
    if (!tabbedPager_) {
        return;
    }
    tabbedPager_->selectPage(EmpireOverviewCategoriesUtil::name(category));
    if (auto* pagePtr = pageObjects_.getPtr(category); pagePtr != nullptr && *pagePtr) {
        selectTab(pagePtr->get(), selection);
    }
}

void EmpireOverviewScreen::selectTab(EmpireOverviewTab* tab, const std::string& selection) {
    if (tab == nullptr || !tabbedPager_) {
        return;
    }
    const std::optional<float> scrollY = tab->select(selection);
    if (!scrollY.has_value()) {
        return;
    }
    tabbedPager_->setPageScrollY(tabbedPager_->getActivePage(), *scrollY);
}

void EmpireOverviewScreen::showOneTimeNotification(
    const std::optional<logic::civilization::Notification>& notification) {
    if (!notification.has_value()) {
        return;
    }
    showOneTimeNotification(*notification);
}

void EmpireOverviewScreen::showOneTimeNotification(
    const logic::civilization::Notification& notification) {
    logic::civilization::Notification oneTime = notification;
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.setNotificationsScrollOneTimeNotification) {
        hooks.setNotificationsScrollOneTimeNotification(oneTime);
    }
    GUI::resetToWorldScreen();
    oneTime.resetExecuteRoundRobin();
    if (GUI::isWorldLoaded()) {
        oneTime.execute(GUI::getWorldScreen());
    }
}

void EmpireOverviewScreen::resume() {
    // Called by UncivGame::popScreen - e.g. after City Tab opened a City and the user closes it.
    // Notify the current tab via its IPageExtensions::activated entry point so it can refresh.
    if (!tabbedPager_) {
        return;
    }
    const int index = tabbedPager_->getActivePage();
    const auto& entries = EmpireOverviewCategoriesUtil::entries();
    if (index < 0 || static_cast<std::size_t>(index) >= entries.size()) {
        return;
    }
    const EmpireOverviewCategories category = entries[static_cast<std::size_t>(index)];
    if (auto* pagePtr = pageObjects_.getPtr(category); pagePtr != nullptr && *pagePtr) {
        // Fake empty caption marks this as popScreen-triggered.
        (*pagePtr)->activated(index, "", *tabbedPager_);
    }
}

models::metadata::OverviewPersistableData& EmpireOverviewScreen::getPersistState() {
    return getGame().settings.overview;
}

const models::metadata::OverviewPersistableData& EmpireOverviewScreen::getPersistState() const {
    return getGame().settings.overview;
}

void EmpireOverviewScreen::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(overviewScreenHooksMutex());
    overviewScreenHooksStorage() = std::move(hooks);
}

EmpireOverviewScreen::RuntimeHooks EmpireOverviewScreen::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(overviewScreenHooksMutex());
    return overviewScreenHooksStorage();
}

void EmpireOverviewScreen::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(overviewScreenHooksMutex());
    overviewScreenHooksStorage() = RuntimeHooks{};
}

} // namespace unciv::ui::screens::overviewscreen
