#include "unciv/ui/screens/overviewscreen/NotificationsOverviewTable.hpp"

#include "unciv/logic/GameInfo.hpp"
#include "unciv/ui/components/YearTextUtil.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/fonts/Fonts.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/widgets/ColorMarkupLabel.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/overviewscreen/EmpireOverviewScreen.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <chrono>
#include <thread>
#include <utility>

namespace unciv::ui::screens::overviewscreen {

// ============================================================================
// NotificationsOverviewTable::NotificationsTabPersistableData
// ============================================================================

NotificationsOverviewTable::NotificationsTabPersistableData::NotificationsTabPersistableData(
    std::optional<float> scrollYVal,
    std::optional<int> lastCountVal,
    std::optional<int> lastTurnVal,
    gdx::OrderedSet<int> closedTurnsVal)
    : scrollY(scrollYVal),
      lastCount(lastCountVal),
      lastTurn(lastTurnVal),
      closedTurns(std::move(closedTurnsVal)) {}

std::shared_ptr<models::metadata::OverviewTabPersistableData>
NotificationsOverviewTable::NotificationsTabPersistableData::clone() const {
    return std::make_shared<NotificationsTabPersistableData>(
        scrollY, lastCount, lastTurn, closedTurns);
}

// ============================================================================
// NotificationsOverviewTable
// ============================================================================

NotificationsOverviewTable::NotificationsOverviewTable(
    view::CivView viewingPlayerArg,
    EmpireOverviewScreen& overviewScreenRef,
    std::shared_ptr<EmpireOverviewTabPersistableData> persistedData)
    : EmpireOverviewTab(std::move(viewingPlayerArg), overviewScreenRef),
      notificationLog_(viewingPlayer.getCiv().notificationsLog),
      stageWidth_(overviewScreen.stage ? overviewScreen.stage->getWidth() : 0.0f),
      notificationWidth_(stageWidth_ / 2.0f),
      highlightColor1_(basescreen::BaseScreen::skinStrings.getUIColor(
          "OverviewScreen/NotificationLog/HighlightColor1", gdx::Color::valueOf("#f0ead6"))),
      highlightColor2_(basescreen::BaseScreen::skinStrings.getUIColor(
          "OverviewScreen/NotificationLog/HighlightColor2", gdx::Color::valueOf("#f5c993"))),
      aliveToken_(std::make_shared<std::atomic<bool>>(true)) {
    if (auto typed = std::dynamic_pointer_cast<NotificationsTabPersistableData>(persistedData)) {
        notificationsPersistableData = std::move(typed);
    } else {
        notificationsPersistableData = std::make_shared<NotificationsTabPersistableData>();
    }
    persistableData = notificationsPersistableData;

    defaults().space(tablePadding).top();
    add().row();

    const auto& currentNotifications = viewingPlayer.getCiv().notifications;
    const int currentNotificationCount = static_cast<int>(currentNotifications.size());
    highlightCount1_ =
        viewingPlayer.getCiv().notificationCountAtStartTurn.value_or(currentNotificationCount);
    if (notificationsPersistableData->lastTurn.has_value() &&
        *notificationsPersistableData->lastTurn == getGameInfo().turns &&
        notificationsPersistableData->lastCount.has_value()) {
        highlightCount2_ = *notificationsPersistableData->lastCount;
    } else {
        highlightCount2_ = highlightCount1_;
    }

    generateNotificationTable();
    notificationsPersistableData->lastCount = currentNotificationCount;
    notificationsPersistableData->lastTurn = getGameInfo().turns;

    selectBox_ = getSelectBox();

    add().row();

    addNotificationLogTurnsAsync(0);
}

NotificationsOverviewTable::~NotificationsOverviewTable() {
    if (aliveToken_) {
        aliveToken_->store(false);
    }
}

void NotificationsOverviewTable::activated(int index,
                                           const std::string& caption,
                                           components::widgets::TabbedPager& pager) {
    if (notificationsPersistableData->scrollY.has_value()) {
        pager.setPageScrollY(index, *notificationsPersistableData->scrollY);
    }
    EmpireOverviewTab::activated(index, caption, pager);
    if (!selectBox_) {
        return;
    }
    selectBox_->remove();
    selectBox_->setPosition(stageWidth_ - 10.0f, overviewScreen.centerAreaHeight, gdx::Align::topRight);
    selectBox_->getColor().a = 0.0f;
    if (overviewScreen.stage) {
        overviewScreen.stage->addActor(selectBox_);
    }

    // `activated` can be called too soon so `selectBox` ends up at the bottom of z-order.
    auto alive = aliveToken_;
    auto box = selectBox_;
    utils::Concurrency::run([alive = std::move(alive), box = std::move(box)]() {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        utils::Concurrency::runOnGLThread([alive, box]() {
            if (!alive || !alive->load() || !box) {
                return;
            }
            box->toFront();
            box->addAction(gdx::Actions::fadeIn(0.2f));
        });
    });
}

void NotificationsOverviewTable::deactivated(int index,
                                             const std::string& caption,
                                             components::widgets::TabbedPager& pager) {
    (void)caption;
    notificationsPersistableData->scrollY = pager.getPageScrollY(index);
    notificationsPersistableData->closedTurns.clear();
    for (const auto& [turn, expander] : expanders_) {
        if (expander && !expander->isOpen()) {
            notificationsPersistableData->closedTurns.insert(turn);
        }
    }
    if (selectBox_) {
        selectBox_->remove();
    }
}

void NotificationsOverviewTable::generateNotificationTable() {
    const auto& notifications = viewingPlayer.getCiv().notifications;
    if (!notifications.empty()) {
        add(oneTurnTable(getGameInfo().turns, notifications, true)).row();
    }
}

void NotificationsOverviewTable::addNotificationLogTurnsAsync(std::size_t nextReverseIndex) {
    if (nextReverseIndex >= notificationLog_.size()) {
        return;
    }
    const std::size_t forwardIndex = notificationLog_.size() - 1 - nextReverseIndex;
    const auto turnNotifications = notificationLog_[forwardIndex];
    auto alive = aliveToken_;
    utils::Concurrency::runOnGLThread([this, alive, turnNotifications, nextReverseIndex]() {
        if (!alive || !alive->load()) {
            return;
        }
        add(oneTurnTable(turnNotifications.turn, turnNotifications.notifications, false)).row();
        refreshSelectBoxItems();
        addNotificationLogTurnsAsync(nextReverseIndex + 1);
    });
}

float NotificationsOverviewTable::resolveSelectBoxBackgroundWidth() const {
    if (basescreen::BaseScreen::isSkinInitialized()) {
        const auto& drawables = basescreen::BaseScreen::getSkin().drawables;
        const auto it = drawables.find("Select-box");
        if (it != drawables.end() && it->second) {
            return it->second->getLeftWidth() + it->second->getRightWidth();
        }
    }
    return 0.0f;
}

void NotificationsOverviewTable::refreshSelectBoxItems() {
    if (!selectBox_) {
        return;
    }
    selectBox_->setItems(selectItems_);
    const float bgWidth = resolveSelectBoxBackgroundWidth();
    selectBox_->setWidth(selectWidth_ + bgWidth + 10.0f);
}

std::shared_ptr<gdx::Table> NotificationsOverviewTable::oneTurnTable(
    int turn,
    const std::vector<logic::civilization::Notification>& notifications,
    bool doHighlight) {
    const int currentCount = static_cast<int>(viewingPlayer.getCiv().notifications.size());
    const bool open =
        (doHighlight && highlightCount2_ < currentCount) ||
        !notificationsPersistableData->closedTurns.contains(turn);

    components::widgets::ExpanderTab::Config cfg;
    cfg.title = "";
    cfg.startsOutOpened = open;
    cfg.initContent = [this, &notifications, doHighlight](gdx::Table& turnTable) {
        for (logic::civilization::NotificationCategory category :
             logic::civilization::NotificationCategoryUtil::entries()) {
            std::vector<std::pair<int, const logic::civilization::Notification*>>
                categoryNotifications;
            for (std::size_t idx = 0; idx < notifications.size(); ++idx) {
                if (notifications[idx].category() == category) {
                    categoryNotifications.emplace_back(static_cast<int>(idx), &notifications[idx]);
                }
            }
            if (categoryNotifications.empty()) {
                continue;
            }

            if (category != logic::civilization::NotificationCategory::General) {
                turnTable.add(getCategoryTable(category)).center().padTop(10.0f).row();
            }

            for (const auto& [index, notification] : categoryNotifications) {
                auto notificationTable = getNotificationTable(index, *notification, doHighlight);
                turnTable.add(std::move(notificationTable)).padTop(5.0f).row();
            }
        }
    };

    auto expander = std::make_shared<components::widgets::ExpanderTab>(std::move(cfg));
    auto turnLabel = getTurnLabel(turn);
    expander->headerContent->add(turnLabel).center();
    expanders_.insertOrAssign(turn, expander);

    auto selectLabel =
        (turn != getGameInfo().turns) ? turnLabel : components::extensions::toLabel(currentTurn);
    selectItems_.emplace_back(turn, selectLabel->getText());
    const float prefW = selectLabel->getPrefWidth();
    if (prefW > selectWidth_) {
        selectWidth_ = prefW;
    }

    return expander;
}

std::shared_ptr<gdx::Label> NotificationsOverviewTable::getTurnLabel(int turn) const {
    const int turnOffset = turn - getGameInfo().turns; // 0 or negative
    const std::string yearText = components::YearTextUtil::toYearText(
        getGameInfo().getYear(turnOffset),
        viewingPlayer.getCiv().isLongCountDisplay());
    // U+2004 Three-Per-Em Space in UTF-8: \xE2\x80\x84
    constexpr const char* kSpace = "\xE2\x80\x84";
    std::string text;
    if (turnOffset == 0) {
        text += "{";
        text += currentTurn;
        text += "}";
        text += kSpace;
        text += "|";
        text += kSpace;
    }
    text += components::fonts::Fonts::turnStr;
    text += kSpace;
    text += "{" + std::to_string(turn) + "}";
    text += kSpace;
    text += "|";
    text += kSpace;
    text += yearText;
    return components::extensions::toLabel(text);
}

std::shared_ptr<gdx::Table> NotificationsOverviewTable::getCategoryTable(
    logic::civilization::NotificationCategory category) const {
    auto table = std::make_shared<gdx::Table>();
    auto categoryLabel =
        components::extensions::toLabel(logic::civilization::NotificationCategoryUtil::name(category));
    const float lineLength = (notificationWidth_ - 6.0f - categoryLabel->getPrefWidth()) / 2.0f;
    table->add(images::ImageGetter::getWhiteDot()).minHeight(2.0f).width(lineLength);
    table->add(std::move(categoryLabel)).pad(3.0f);
    table->add(images::ImageGetter::getWhiteDot()).minHeight(2.0f).width(lineLength);
    return table;
}

std::shared_ptr<gdx::Table> NotificationsOverviewTable::getNotificationTable(
    int index,
    const logic::civilization::Notification& notification,
    bool doHighlight) {
    auto table = std::make_shared<gdx::Table>();
    auto label = std::make_shared<components::widgets::ColorMarkupLabel>(
        notification.text(), images::ImageGetter::charcoal(), gdx::Color::WHITE, 20);
    label->setWrap(true);
    table->add(std::move(label))
        .width(notificationWidth_ - iconSize * static_cast<float>(notification.icons().size()));

    std::optional<gdx::Color> tintColor;
    if (doHighlight) {
        if (index >= highlightCount2_) {
            tintColor = highlightColor2_;
        } else if (index >= highlightCount1_) {
            tintColor = highlightColor1_;
        }
    }
    table->setBackground(basescreen::BaseScreen::skinStrings.getUiBackground(
        "OverviewScreen/NotificationOverviewTable/Notification",
        std::string(models::skins::SkinStrings::roundedEdgeRectangleShape),
        tintColor));

    table->setTouchable(gdx::Touchable::enabled);
    if (!notification.actions().empty()) {
        logic::civilization::Notification notificationCopy = notification;
        components::input::onClick(*table, [this, notificationCopy]() {
            overviewScreen.showOneTimeNotification(notificationCopy);
        });
    }

    notification.addNotificationIconsTo(*table, getGameInfo().ruleset, iconSize);
    return table;
}

std::shared_ptr<gdx::SelectBox<NotificationsOverviewTable::SelectItem>>
NotificationsOverviewTable::getSelectBox() {
    auto box = std::make_shared<gdx::SelectBox<SelectItem>>();
    box->setItems(selectItems_);
    gdx::SelectBox<SelectItem>* boxRaw = box.get();
    components::input::onChange(*box, [this, boxRaw](gdx::ChangeEvent*) {
        const std::optional<SelectItem> selected = boxRaw->getSelected();
        if (!selected.has_value()) {
            return;
        }
        const int selectTurn = selected->turn;
        auto* selectedExpanderPtr = expanders_.getPtr(selectTurn);
        if (selectedExpanderPtr == nullptr || !(*selectedExpanderPtr)) {
            return;
        }
        for (auto& [turn, expander] : expanders_) {
            if (expander) {
                expander->setOpen(turn == selectTurn);
            }
        }
        scrollTo(selectTurn, **selectedExpanderPtr);
    });

    const float bgWidth = resolveSelectBoxBackgroundWidth();
    box->setWidth(selectWidth_ + bgWidth + 10.0f);
    return box;
}

void NotificationsOverviewTable::scrollTo(int turn,
                                          const components::widgets::ExpanderTab& expander) {
    auto* scroll = dynamic_cast<gdx::ScrollPane*>(getParent());
    if (scroll == nullptr) {
        return;
    }
    // Use the fact that all expanders above the target are closed and share header height.
    const float headerH = expander.header ? expander.header->getHeight() : 0.0f;
    const float itemHeight = headerH + tablePadding;
    int turnIndex = -1;
    int idx = 0;
    for (const auto& [keyTurn, exp] : expanders_) {
        (void)exp;
        if (keyTurn == turn) {
            turnIndex = idx;
            break;
        }
        ++idx;
    }
    if (turnIndex >= 0) {
        scroll->setScrollY(static_cast<float>(turnIndex) * itemHeight);
    }
}

} // namespace unciv::ui::screens::overviewscreen
