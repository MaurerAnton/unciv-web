#include "unciv/ui/screens/worldscreen/NotificationsScroll.hpp"

#include "gdx/Math.hpp"
#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/skins/SkinStrings.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/MayaCalendar.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/widgets/ColorMarkupLabel.hpp"
#include "unciv/ui/components/widgets/WrappableLabel.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/cityscreen/CityScreen.hpp"
#include "unciv/utils/Randomness.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <utility>

namespace unciv::ui::screens::worldscreen {

namespace {

std::mutex& notificationsScrollHooksMutex() {
    static std::mutex m;
    return m;
}

NotificationsScroll::RuntimeHooks& notificationsScrollHooksStorage() {
    static NotificationsScroll::RuntimeHooks hooks;
    return hooks;
}

std::int32_t hashString32(std::string_view text) noexcept {
    std::int32_t h = 0;
    for (unsigned char ch : text) {
        h = utils::withHash(h, static_cast<std::int32_t>(ch));
    }
    return h;
}

} // namespace

void NotificationsScroll::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(notificationsScrollHooksMutex());
    notificationsScrollHooksStorage() = std::move(hooks);
}

NotificationsScroll::RuntimeHooks NotificationsScroll::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(notificationsScrollHooksMutex());
    return notificationsScrollHooksStorage();
}

void NotificationsScroll::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(notificationsScrollHooksMutex());
    notificationsScrollHooksStorage() = RuntimeHooks{};
}

const std::array<NotificationsScroll::UserSetting, NotificationsScroll::USER_SETTING_COUNT>&
NotificationsScroll::userSettingEntries() noexcept {
    static const std::array<UserSetting, USER_SETTING_COUNT> kEntries = {
        UserSetting::Disabled,
        UserSetting::Hidden,
        UserSetting::Visible,
        UserSetting::Permanent
    };
    return kEntries;
}

const std::string& NotificationsScroll::userSettingName(UserSetting setting) {
    static const std::string kDisabled = "Disabled";
    static const std::string kHidden = "Hidden";
    static const std::string kVisible = "Visible";
    static const std::string kPermanent = "Permanent";
    switch (setting) {
        case UserSetting::Disabled: return kDisabled;
        case UserSetting::Hidden: return kHidden;
        case UserSetting::Visible: return kVisible;
        case UserSetting::Permanent: return kPermanent;
    }
    return kVisible;
}

std::optional<NotificationsScroll::UserSetting> NotificationsScroll::userSettingFromName(
    std::string_view name) {
    for (UserSetting entry : userSettingEntries()) {
        if (userSettingName(entry) == name) {
            return entry;
        }
    }
    return std::nullopt;
}

gdx::Color NotificationsScroll::oneTimeNotificationColor() {
    return basescreen::BaseScreen::skinStrings.getUIColor(
        "NotificationScroll/OneTimeNotificationColor",
        gdx::Color::valueOf("#fceea8"));
}

NotificationsScroll::NotificationsScroll(WorldScreen& worldScreenRef)
    : components::widgets::AutoScrollPane(nullptr),
      worldScreen_(worldScreenRef),
      notificationsTable_(std::make_shared<gdx::Table>()) {
    const gdx::Stage* activeStage = resolveStage();
    const float stageWidth = activeStage != nullptr ? activeStage->getWidth() : 0.0f;
    const float stageHeight = activeStage != nullptr ? activeStage->getHeight() : 0.0f;

    maxEntryWidth_ = stageWidth * maxWidthOfStage * inverseScaleFactor;
    minCategoryLineWidth_ = stageWidth * 0.075f;
    // Include inverseScaleFactor so epsilon stays in NotificationsScroll local coordinates.
    scrolledAwayEpsilon_ = maxEntryWidth_ * 0.3f;

    restoreButton_ = std::make_shared<RestoreButton>(*this);

    notificationsTable_->right();
    setActor(notificationsTable_);
    setTouchable(gdx::Touchable::childrenOnly);
    setOverscroll(false, true);
    setScale(scaleFactor);
    setHeight(stageHeight * inverseScaleFactor);
}

bool NotificationsScroll::isHidden() const noexcept {
    return getScrollX() <= scrolledAwayEpsilon_;
}

void NotificationsScroll::setIsHidden(bool value) {
    restoreButton_->unblock();
    setScrollX(value ? 0.0f : getMaxX());
}

void NotificationsScroll::scrollX(float pixelsX) {
    gdx::ScrollPane::setScrollX(pixelsX);
    if (getMaxX() < 5.0f) {
        return;
    }
    restoreButton_->checkScrollX(pixelsX);
}

void NotificationsScroll::setScrollX(float pixelsX) {
    scrollX(gdx::MathUtils::clamp(pixelsX, 0.0f, getMaxX()));
}

void NotificationsScroll::setScrollY(float pixelsY) {
    gdx::ScrollPane::setScrollY(gdx::MathUtils::clamp(pixelsY, 0.0f, getMaxY()));
}

void NotificationsScroll::update(
    const std::vector<logic::civilization::Notification>& notifications,
    float coveredNotificationsTop,
    float coveredNotificationsBottom) {
    getUserSetting();
    if (userSetting_.has_value() && *userSetting_ == UserSetting::Disabled) {
        restoreButton_->setPosition(coveredNotificationsBottom);
        applyUserSettingChange();
        restoreButton_->updateCount(static_cast<int>(notifications.size()));
        return;
    }

    enlargeHighlight_ = GUI::getSettings().enlargeSelectedNotification;

    // Remember scroll position relative to topRight.
    float previousScrollXinv = 0.0f;
    if (isScrollingDisabledX()) {
        previousScrollXinv = 0.0f; // switching from Permanent - scrollX and maxX are 0
    } else if (userSetting_.has_value() && isUserSettingStatic(*userSetting_)) {
        previousScrollXinv = 0.0f; // Permanent: fully visible
    } else if (notificationsTable_->hasChildren()) {
        previousScrollXinv = getMaxX() - getScrollX(); // save current scroll
    } else {
        previousScrollXinv = getMaxX(); // Switching Hidden to Dynamic - animate "in" only
    }
    const float previousScrollY = getScrollY();

    restoreButton_->block(); // For the update, since ScrollPane may layout and change scrollX
    const bool contentChanged =
        updateContent(notifications, coveredNotificationsTop, coveredNotificationsBottom);
    if (contentChanged) {
        updateLayout();
    } else {
        updateSpacers(coveredNotificationsTop, coveredNotificationsBottom);
    }

    setScrollX(getMaxX() - previousScrollXinv);
    if (!selectedCell_.has_value() || selectedCell_->cell == nullptr ||
        selectedCell_->cell->actor == nullptr || selectedCell_->table == nullptr) {
        setScrollY(previousScrollY);
    } else {
        // Works for ListItems wrapped 0 or 1 times inside notificationsTable_.
        const float actorY = selectedCell_->cell->actor->getY();
        const float actorHeight = selectedCell_->cell->actor->getHeight();
        const float trueActorY =
            actorY +
            (selectedCell_->table == notificationsTable_.get() ? 0.0f
                                                               : selectedCell_->table->getY());
        const float actualBottom = (trueActorY + notificationsTable_->getY()) * scaleFactor;
        const float actualTop =
            (trueActorY + actorHeight + notificationsTable_->getY()) * scaleFactor;
        const gdx::Stage* activeStage = resolveStage();
        const float stageHeight =
            activeStage != nullptr ? activeStage->getHeight() : (getHeight() * scaleFactor);
        const bool fullyVisible = actualBottom >= coveredNotificationsBottom &&
                                  actualTop <= stageHeight - coveredNotificationsTop;
        const float centeredBottom =
            (stageHeight - coveredNotificationsTop + coveredNotificationsBottom -
             actorHeight * scaleFactor) /
            2.0f;
        const float centeredScrollY = centeredBottom * inverseScaleFactor - trueActorY + getMaxY();
        setScrollY(fullyVisible ? previousScrollY : centeredScrollY);
    }
    updateVisualScroll();

    applyUserSettingChange();

    if (userSetting_.has_value() && !isUserSettingStatic(*userSetting_)) {
        restoreButton_->unblock();
        if (contentChanged && !userSettingChanged_ && isHidden()) {
            setIsHidden(false);
        }
    }

    // Do the positioning here since WorldScreen may also call update when just its geometry changed.
    if (const gdx::Stage* activeStage = resolveStage()) {
        setPosition(activeStage->getWidth() - getWidth() * scaleFactor, 0.0f);
    }
    restoreButton_->setPosition(coveredNotificationsBottom);
}

bool NotificationsScroll::updateContent(
    const std::vector<logic::civilization::Notification>& notifications,
    float coveredNotificationsTop,
    float coveredNotificationsBottom) {
    selectedCell_.reset();

    // Detect what to draw and if there are any changes (part 1).
    if (!oneTimeNotification.has_value() && clickedNotification_.has_value()) {
        oneTimeNotification = clickedNotification_; // reselecting can keep a one-time in the list
    }
    const std::int32_t newHash = utils::withHash(
        hashNotifications(notifications),
        oneTimeNotification.has_value() ? hashNotification(*oneTimeNotification) : 0);

    // Determine highlight.
    coloredHighlight_ = false;
    std::optional<logic::civilization::Notification> additionalNotification;
    if (!oneTimeNotification.has_value()) {
        highlightNotification_ = clickedNotification_;
    } else {
        highlightNotification_ = oneTimeNotification;
        const bool alreadyInList =
            std::find(notifications.begin(), notifications.end(), *oneTimeNotification) !=
            notifications.end();
        if (!alreadyInList) {
            additionalNotification = oneTimeNotification;
            coloredHighlight_ = true;
        }
        oneTimeNotification.reset();
    }
    clickedNotification_.reset();

    // Detect change (part 2) - early exit if no re-render is needed.
    // If there is a selection we always need the redraw to determine selectedCell_ for scroll-into-view.
    if (notificationsHash_ == newHash && !highlightNotification_.has_value()) {
        return false;
    }
    notificationsHash_ = newHash;

    // Inform the Bell Button about the count - ignoring oneTimeNotification.
    restoreButton_->updateCount(static_cast<int>(notifications.size()));

    // Rebuild the notifications list.
    notificationsTable_->clearChildren();
    topSpacerCell_ = nullptr;
    bottomSpacerCell_ = nullptr;
    notificationsTable_->pack(); // forget last width
    if (notifications.empty() && !additionalNotification.has_value()) {
        highlightNotification_.reset();
        return true;
    }

    std::vector<std::shared_ptr<CategoryHeader>> categoryHeaders;
    std::vector<float> itemWidths;

    topSpacerCell_ =
        &notificationsTable_->add().height(coveredNotificationsTop * inverseScaleFactor);
    notificationsTable_->row();

    const std::shared_ptr<gdx::NinePatchDrawable> backgroundDrawable =
        basescreen::BaseScreen::skinStrings.getUiBackground(
            "WorldScreen/Notification",
            std::string(models::skins::SkinStrings::roundedEdgeRectangleShape));

    // Group by NotificationCategory, sorted by Category ordinal; list order within each group is preserved.
    std::map<logic::civilization::NotificationCategory,
             std::vector<logic::civilization::Notification>>
        orderedNotifications;
    if (additionalNotification.has_value()) {
        orderedNotifications[additionalNotification->category()].push_back(*additionalNotification);
    }
    for (const auto& notification : notifications) {
        orderedNotifications[notification.category()].push_back(notification);
    }

    for (const auto& [category, categoryNotifications] : orderedNotifications) {
        std::shared_ptr<CategoryHeader> header;
        if (category == logic::civilization::NotificationCategory::General) {
            // Make sure category without header gets the same top spacing.
            notificationsTable_->add().padTop(categoryTopPad).row();
        } else {
            header = std::make_shared<CategoryHeader>(*this, category, backgroundDrawable);
            categoryHeaders.push_back(header);
            notificationsTable_->add(header).right().row();
        }

        auto notificationCategoryTable = std::make_shared<gdx::Table>();

        auto fillNotificationCategoryTable =
            [this, backgroundDrawable, categoryNotifications](
                const std::shared_ptr<gdx::Table>& categoryTable,
                std::vector<float>* collectedWidths) {
                for (const auto& notification : categoryNotifications) {
                    auto item = std::make_shared<ListItem>(*this, notification, backgroundDrawable);
                    if (collectedWidths != nullptr) {
                        collectedWidths->push_back(item->itemWidth);
                    }
                    gdx::Cell& itemCell = categoryTable->add(item);
                    if (highlightNotification_.has_value() &&
                        notification == *highlightNotification_) {
                        selectedCell_ = SelectedCellInfo{&itemCell, categoryTable.get()};
                    }
                    itemCell.right().row();
                }
            };

        fillNotificationCategoryTable(notificationCategoryTable, &itemWidths);
        notificationsTable_->add(notificationCategoryTable).right().row();

        if (header != nullptr) {
            std::weak_ptr<gdx::Table> weakCategoryTable = notificationCategoryTable;
            components::input::onClick(
                *header,
                [this, weakCategoryTable, fillNotificationCategoryTable]() {
                    auto categoryTable = weakCategoryTable.lock();
                    if (!categoryTable) {
                        return;
                    }
                    if (categoryTable->hasChildren()) {
                        if (selectedCell_.has_value() &&
                            selectedCell_->table == categoryTable.get()) {
                            selectedCell_.reset();
                        }
                        categoryTable->clearChildren();
                        categoryTable->pack();
                    } else {
                        fillNotificationCategoryTable(categoryTable, nullptr);
                        categoryTable->pack();
                    }
                });
        }
    }

    // Average looks better than max or non-equalized; guard against empty itemWidths.
    if (!itemWidths.empty()) {
        double widthSum = 0.0;
        for (float widthVal : itemWidths) {
            widthSum += static_cast<double>(widthVal);
        }
        const float newHeaderWidth =
            static_cast<float>(widthSum / static_cast<double>(itemWidths.size()));
        for (const auto& header : categoryHeaders) {
            header->increaseWidthTo(newHeaderWidth);
        }
    }

    bottomSpacerCell_ = &notificationsTable_->add()
                             .height(coveredNotificationsBottom * inverseScaleFactor)
                             .expandY();
    notificationsTable_->row();
    highlightNotification_.reset(); // no longer needed
    return true;
}

NotificationsScroll::CategoryHeader::CategoryHeader(
    NotificationsScroll& owner,
    logic::civilization::NotificationCategory category,
    std::shared_ptr<gdx::NinePatchDrawable> backgroundDrawable)
    : owner_(owner) {
    setTouchable(gdx::Touchable::enabled); // stop clicks going through to map
    add().padTop(categoryTopPad).colspan(3).row();
    leftLineCell_ =
        &add(images::ImageGetter::getWhiteDot()).minHeight(2.0f).width(owner_.minCategoryLineWidth_);

    auto captionWrapper = std::make_shared<gdx::Table>();
    captionWrapper->setBackground(std::move(backgroundDrawable));
    auto label = std::make_shared<components::widgets::ColorMarkupLabel>(
        logic::civilization::NotificationCategoryUtil::name(category),
        images::ImageGetter::charcoal(),
        gdx::Color::WHITE,
        fontSize);
    captionWrapper->add(label);
    captionWidth_ = captionWrapper->getPrefWidth();
    add(captionWrapper).pad(listItemPad);

    const float rightPad =
        categoryHorizontalPad + rightPadToScreenEdge +
        ((!owner_.enlargeHighlight_ || !owner_.highlightNotification_.has_value())
             ? 0.0f
             : selectionExtraRightPad);
    rightLineCell_ = &add(images::ImageGetter::getWhiteDot())
                          .minHeight(2.0f)
                          .width(owner_.minCategoryLineWidth_)
                          .padRight(rightPad);
}

void NotificationsScroll::CategoryHeader::increaseWidthTo(float newWidth) {
    const float lineLength = (newWidth - captionWidth_ - 6.0f) * 0.5f - categoryHorizontalPad;
    if (lineLength <= owner_.minCategoryLineWidth_) {
        return;
    }
    if (leftLineCell_ != nullptr) {
        leftLineCell_->width(lineLength);
    }
    if (rightLineCell_ != nullptr) {
        rightLineCell_->width(lineLength);
    }
}

NotificationsScroll::ListItem::ListItem(
    NotificationsScroll& owner,
    const logic::civilization::Notification& notification,
    std::shared_ptr<gdx::NinePatchDrawable> backgroundDrawable)
    : owner_(owner),
      storedNotification_(std::make_shared<logic::civilization::Notification>(notification)) {
    const bool isSelected =
        owner_.highlightNotification_.has_value() &&
        (notification == *owner_.highlightNotification_);
    const bool isEnlarged = isSelected && owner_.enlargeHighlight_;
    const int labelFontSize = isEnlarged ? (fontSize + fontSize / 2) : fontSize;
    const float itemIconSize = isEnlarged ? (iconSize * 1.5f) : iconSize;
    const float topBottomPad = isEnlarged ? selectedListItemPad : listItemPad;

    auto listItem = std::make_shared<gdx::Table>();
    if (!isSelected || !owner_.coloredHighlight_) {
        listItem->setBackground(std::move(backgroundDrawable));
    } else {
        listItem->setBackground(basescreen::BaseScreen::skinStrings.getUiBackground(
            "WorldScreen/Notification",
            std::string(models::skins::SkinStrings::roundedEdgeRectangleShape),
            oneTimeNotificationColor()));
    }

    const float maxLabelWidth =
        owner_.maxEntryWidth_ -
        (itemIconSize + 5.0f) * static_cast<float>(notification.icons().size()) - 10.0f;
    auto label = std::make_shared<components::widgets::WrappableLabel>(
        notification.text(),
        maxLabelWidth,
        images::ImageGetter::charcoal(),
        labelFontSize,
        true);
    label->setAlignment(gdx::Align::center);
    components::extensions::removeFontColorFromStatIcons(*label);
    if (label->getPrefWidth() > maxLabelWidth * scaleFactor) {
        label->setWrap(true);
        listItem->add(label).maxWidth(label->optimizePrefWidth()).padRight(10.0f);
    } else {
        listItem->add(label).padRight(10.0f);
    }

    if (const auto gameInfo = owner_.resolveGameInfo()) {
        notification.addNotificationIconsTo(*listItem, gameInfo->ruleset, itemIconSize);
    }

    itemWidth = listItem->getPrefWidth(); // includes background padding

    // Large click area with no gap in between messages avoids accidental map clicks.
    add(listItem).pad(topBottomPad, listItemPad, topBottomPad, rightPadToScreenEdge);
    setTouchable(gdx::Touchable::enabled);

    std::shared_ptr<logic::civilization::Notification> notifPtr = storedNotification_;
    NotificationsScroll* ownerPtr = &owner_;
    components::input::onClick(*this, [ownerPtr, notifPtr]() {
        bool executedLive = false;
        if (auto* selectedCiv = ownerPtr->resolveSelectedCiv()) {
            for (auto& liveNotif : selectedCiv->notifications) {
                if (liveNotif == *notifPtr) {
                    liveNotif.execute(ownerPtr->worldScreen_);
                    ownerPtr->clickedNotification_ = liveNotif;
                    executedLive = true;
                    break;
                }
            }
        }
        if (!executedLive && notifPtr != nullptr) {
            notifPtr->execute(ownerPtr->worldScreen_);
            ownerPtr->clickedNotification_ = *notifPtr;
        }
        GUI::setUpdateWorldOnNextRender();
    });
}

void NotificationsScroll::updateLayout() {
    // Size this ScrollPane to content.
    setWidth(components::extensions::packIfNeeded(*notificationsTable_).getWidth());

    // Allow scrolling content out of the screen to the right.
    if (topSpacerCell_ != nullptr) {
        topSpacerCell_->width(2.0f * getWidth());
    }
    notificationsTable_->invalidate();
    notificationsTable_->pack(); // take new topSpacerCell size into account

    layout(); // calculate maxXY so setScrollXY clamps correctly
}

void NotificationsScroll::updateSpacers(float coveredNotificationsTop,
                                        float coveredNotificationsBottom) {
    const float topHeight = coveredNotificationsTop * inverseScaleFactor;
    const float bottomHeight = coveredNotificationsBottom * inverseScaleFactor;
    const bool topChanged =
        topSpacerCell_ != nullptr && topSpacerCell_->height_.value_or(0.0f) != topHeight;
    const bool bottomChanged =
        bottomSpacerCell_ != nullptr && bottomSpacerCell_->height_.value_or(0.0f) != bottomHeight;
    if (topChanged || bottomChanged) {
        if (topSpacerCell_ != nullptr) {
            topSpacerCell_->height(topHeight);
        }
        if (bottomSpacerCell_ != nullptr) {
            bottomSpacerCell_->height(bottomHeight);
        }
        // Changing a cell constraint does not invalidate Table's cached preferred size.
        notificationsTable_->invalidate();
    }
    layout();
}

NotificationsScroll::RestoreButton::RestoreButton(NotificationsScroll& owner)
    : owner_(owner),
      bellIcon_(images::ImageGetter::getImage("OtherIcons/Notifications")) {
    auto innerCircle = components::extensions::surroundWithCircle(
        bellIcon_,
        restoreButtonSize * 0.9f,
        true,
        basescreen::BaseScreen::skinStrings.skinConfig.baseColor);
    auto outerCircle = components::extensions::surroundWithCircle(
        innerCircle, restoreButtonSize, false);
    setActor(outerCircle);
    setSize(restoreButtonSize, restoreButtonSize);

    countLabel_ = components::extensions::toLabel(
        "",
        images::ImageGetter::charcoal(),
        restoreButtonNumberFontSize,
        gdx::Align::center);
    // Do not use surroundWithCircle for the count, since centering breaks inside IconCircleGroup.
    labelInnerCircle_ =
        images::ImageGetter::getCircle(gdx::Color::WHITE, restoreButtonNumbersSize * 0.9f);
    if (labelInnerCircle_ != nullptr) {
        centerAtNumberPosition(*labelInnerCircle_);
    }
    labelOuterCircle_ =
        images::ImageGetter::getCircle(images::ImageGetter::charcoal(), restoreButtonNumbersSize);
    if (labelOuterCircle_ != nullptr) {
        centerAtNumberPosition(*labelOuterCircle_);
    }
    if (outerCircle != nullptr) {
        if (labelOuterCircle_ != nullptr) {
            outerCircle->addActor(labelOuterCircle_);
        }
        if (labelInnerCircle_ != nullptr) {
            outerCircle->addActor(labelInnerCircle_);
        }
        if (countLabel_ != nullptr) {
            outerCircle->addActor(countLabel_);
        }
    }

    gdx::Color buttonColor = getColor().cpy(); // Do not mutate a shared skin color while fading.
    buttonColor.a = 0.0f;                      // Start transparent for first fade-in.
    setColor(buttonColor);
    components::input::onClick(*this, [this]() { clicked(); });
    pack(); // Adopt size of actor.
}

void NotificationsScroll::RestoreButton::setPosition(float coveredNotificationsBottom) {
    if (const gdx::Stage* activeStage = owner_.resolveStage()) {
        gdx::Actor::setPosition(
            activeStage->getWidth() - restoreButtonPad,
            coveredNotificationsBottom + restoreButtonPad,
            gdx::Align::bottomRight);
    }
}

void NotificationsScroll::RestoreButton::centerAtNumberPosition(gdx::Actor& actor) {
    actor.setPosition(restoreButtonNumbersCenter, restoreButtonNumbersCenter, gdx::Align::center);
}

void NotificationsScroll::RestoreButton::updateCount(int count) {
    if (count == shownCount_) {
        return;
    }
    shownCount_ = count;
    std::string countText;
    if (count >= 100) {
        countText = "+";
    } else if (const auto* selectedCiv = owner_.resolveSelectedCiv();
               selectedCiv != nullptr && selectedCiv->isLongCountDisplay()) {
        countText = components::MayaCalendar::toMayaNumerals(count);
    } else {
        countText = models::translations::tr(count);
    }
    if (countLabel_ != nullptr) {
        countLabel_->setText(countText);
        countLabel_->pack();
        centerAtNumberPosition(*countLabel_);
    }
    if (active_) {
        flash();
    }
}

void NotificationsScroll::RestoreButton::block() {
    blockCheck_ = true;
    blockAct_ = true;
}

void NotificationsScroll::RestoreButton::unblock() {
    blockCheck_ = false;
    blockAct_ = false;
}

void NotificationsScroll::RestoreButton::show() {
    active_ = true;
    clearActions();
    owner_.updateUserSetting(UserSetting::Hidden);
    if (getParent() == nullptr) {
        if (gdx::Stage* activeStage = owner_.resolveStage()) {
            if (auto root = activeStage->getRoot()) {
                // Insert right after NotificationsScroll to stay behind any popups.
                const auto& rootChildren = root->getChildren();
                int insertIndex = static_cast<int>(rootChildren.size());
                for (std::size_t i = 0; i < rootChildren.size(); ++i) {
                    if (rootChildren[i].get() == &owner_) {
                        insertIndex = static_cast<int>(i + 1);
                        break;
                    }
                }
                root->addActorAt(insertIndex, owner_.restoreButton_);
            }
        }
    }
    blockAct_ = false;
    addAction(gdx::Actions::fadeIn(1.0f));
    if (owner_.userSetting_.has_value() && *owner_.userSetting_ == UserSetting::Disabled) {
        flash();
    }
}

void NotificationsScroll::RestoreButton::hide() {
    active_ = false;
    clearActions();
    owner_.updateUserSetting(UserSetting::Visible);
    if (getParent() == nullptr) {
        return;
    }
    blockAct_ = false;
    std::weak_ptr<gdx::Actor> weakSelf = weak_from_this();
    addAction(gdx::Actions::sequence({
        gdx::Actions::fadeOut(0.333f),
        gdx::Actions::run([weakSelf]() {
            if (auto self = weakSelf.lock()) {
                self->remove();
            }
        })
    }));
}

void NotificationsScroll::RestoreButton::checkScrollX(float scrollXVal) {
    if (blockCheck_) {
        return;
    }
    if (active_ && scrollXVal >= owner_.scrolledAwayEpsilon_ * 1.2f) {
        hide();
    }
    if (!active_ && scrollXVal <= owner_.scrolledAwayEpsilon_) {
        show();
    }
}

void NotificationsScroll::RestoreButton::clicked() {
    if (owner_.userSetting_.has_value() && *owner_.userSetting_ == UserSetting::Disabled) {
        owner_.openEmpireOverview(overviewscreen::EmpireOverviewCategories::Notifications);
    } else {
        owner_.setScrollX(owner_.getMaxX());
        hide();
    }
}

void NotificationsScroll::RestoreButton::flash() {
    addAction(std::make_shared<ButtonFlashAction>(bellIcon_));
}

void NotificationsScroll::RestoreButton::act(float delta) {
    // Actions are blocked while update() is rebuilding the UI elements to avoid unexpected state changes.
    if (!blockAct_) {
        gdx::Container::act(delta);
    }
}

NotificationsScroll::ButtonFlashAction::ButtonFlashAction(std::shared_ptr<gdx::Actor> icon)
    : components::TemporalAction(4.0f),
      icon_(std::move(icon)) {}

void NotificationsScroll::ButtonFlashAction::update(float percent) {
    auto lockedIcon = icon_.lock();
    if (!lockedIcon) {
        return;
    }
    const float shift = (1.0f - std::cos(12.0f * percent * gdx::MathUtils::PI)) / 2.0f;
    tempColor.set(gdx::Color::WHITE).lerp(gdx::Color::RED, shift);
    lockedIcon->getColor().set(tempColor);
}

void NotificationsScroll::getUserSetting() {
    const std::string& settingString = GUI::getSettings().notificationScroll;
    const UserSetting setting =
        userSettingFromName(settingString).value_or(defaultUserSetting());
    if (userSetting_.has_value() && setting == *userSetting_) {
        userSettingChanged_ = false;
        return;
    }

    userSetting_ = setting;
    userSettingChanged_ = true;

    notificationsTable_->clearChildren();
    topSpacerCell_ = nullptr;
    bottomSpacerCell_ = nullptr;
    selectedCell_.reset();
    notificationsHash_ = 0;
    setScrollX(0.0f);
    updateVisualScroll();
    setScrollingDisabled(false, false);
    setVisible(false);
}

void NotificationsScroll::applyUserSettingChange() {
    if (!userSettingChanged_ || !userSetting_.has_value()) {
        return;
    }
    // Here the rebuild of content and restoring of scrollX/Y already happened.
    restoreButton_->block();
    const bool fromPermanent = isScrollingDisabledX();
    setScrollingDisabled(isUserSettingStatic(*userSetting_), false);
    if (fromPermanent) {
        validate();
        setScrollX(getMaxX());
        updateVisualScroll();
    }
    switch (*userSetting_) {
        case UserSetting::Hidden:
            if (!isHidden()) {
                setIsHidden(true);
            }
            restoreButton_->show();
            break;
        case UserSetting::Visible:
            if (isHidden()) {
                setIsHidden(false);
            }
            restoreButton_->hide();
            break;
        case UserSetting::Permanent:
            restoreButton_->hide();
            break;
        case UserSetting::Disabled:
            restoreButton_->show();
            return; // Leave the NotificationsScroll invisible
    }
    setVisible(true);
}

void NotificationsScroll::updateUserSetting(UserSetting newSetting) {
    if (!userSetting_.has_value() || newSetting == *userSetting_ ||
        isUserSettingStatic(*userSetting_)) {
        return;
    }
    userSetting_ = newSetting;
    GUI::getSettings().notificationScroll = userSettingName(newSetting);
}

gdx::Stage* NotificationsScroll::resolveStage() const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getWorldScreenStage) {
        if (gdx::Stage* stage = hooks.getWorldScreenStage(worldScreen_)) {
            return stage;
        }
    }
    return getStage();
}

std::shared_ptr<logic::GameInfo> NotificationsScroll::resolveGameInfo() const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getWorldScreenGameInfo) {
        if (auto info = hooks.getWorldScreenGameInfo(worldScreen_)) {
            return info;
        }
    }
    const auto gameHooks = UncivGame::getRuntimeHooks();
    if (gameHooks.getWorldScreenGameInfo) {
        if (auto info = gameHooks.getWorldScreenGameInfo(worldScreen_)) {
            return info;
        }
    }
    return UncivGame::getGameInfoOrNull();
}

logic::civilization::Civilization* NotificationsScroll::resolveSelectedCiv() const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getWorldScreenSelectedCiv) {
        return hooks.getWorldScreenSelectedCiv(worldScreen_);
    }
    const auto guiHooks = GUI::getRuntimeHooks();
    if (guiHooks.getWorldScreenSelectedCiv) {
        return guiHooks.getWorldScreenSelectedCiv(worldScreen_);
    }
    return nullptr;
}

void NotificationsScroll::openEmpireOverview(
    overviewscreen::EmpireOverviewCategories category) const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.openWorldScreenEmpireOverview) {
        hooks.openWorldScreenEmpireOverview(worldScreen_, category);
        return;
    }
    cityscreen::CityScreen::openWorldScreenEmpireOverview(
        worldScreen_, overviewscreen::EmpireOverviewCategoriesUtil::toOverviewCategory(category));
}

std::int32_t NotificationsScroll::hashNotification(
    const logic::civilization::Notification& notification) {
    std::int32_t h = static_cast<std::int32_t>(notification.category());
    h = utils::withHash(h, hashString32(notification.text()));
    for (const auto& icon : notification.icons()) {
        h = utils::withHash(h, hashString32(icon));
    }
    h = utils::withHash(h, static_cast<std::int32_t>(notification.actions().size()));
    return h;
}

std::int32_t NotificationsScroll::hashNotifications(
    const std::vector<logic::civilization::Notification>& notifications) {
    std::int32_t h = 1;
    for (const auto& notification : notifications) {
        h = utils::withHash(h, hashNotification(notification));
    }
    return h;
}

} // namespace unciv::ui::screens::worldscreen
