#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/civilization/Notification.hpp"
#include "unciv/ui/components/UncivTooltip.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"
#include "unciv/ui/screens/overviewscreen/EmpireOverviewCategories.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace unciv::ui::screens::worldscreen {

/**
 * Scrollable right-edge notification feed on `WorldScreen` with collapsible category headers,
 * highlight/enlarge support, one-time history re-display, swipe-to-hide behavior, and a
 * floating `RestoreButton` badge.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.NotificationsScroll` 1:1.
 */
class NotificationsScroll : public components::widgets::AutoScrollPane {
public:
    /**
     * Visibility and swipe-hiding policy persisted in `GameSettings::notificationScroll`.
     *
     * Mirrors `NotificationsScroll.UserSetting` 1:1.
     */
    enum class UserSetting {
        Disabled,
        Hidden,
        Visible,
        Permanent
    };

    static constexpr std::size_t USER_SETTING_COUNT = 4;

    /**
     * Runtime callbacks decoupling `NotificationsScroll` from the not-yet-translated
     * `WorldScreen` definition (`stage`, `gameInfo`, `selectedCiv`, and `openEmpireOverview`).
     */
    struct RuntimeHooks {
        /** Mirrors `&worldScreen.stage`. */
        std::function<gdx::Stage*(const WorldScreen& worldScreen)> getWorldScreenStage;

        /** Mirrors `worldScreen.gameInfo`. */
        std::function<std::shared_ptr<logic::GameInfo>(const WorldScreen& worldScreen)>
            getWorldScreenGameInfo;

        /** Mirrors `&worldScreen.selectedCiv`. */
        std::function<logic::civilization::Civilization*(const WorldScreen& worldScreen)>
            getWorldScreenSelectedCiv;

        /** Mirrors `worldScreen.openEmpireOverview(category)`. */
        std::function<void(WorldScreen& worldScreen,
                           overviewscreen::EmpireOverviewCategories category)>
            openWorldScreenEmpireOverview;
    };

    /**
     * Floating bell button with notification count overlay shown whenever the notifications
     * scroll pane is hidden or disabled.
     *
     * Mirrors `NotificationsScroll.RestoreButton` 1:1.
     */
    class RestoreButton : public gdx::Container {
    public:
        using gdx::Actor::setPosition;

        explicit RestoreButton(NotificationsScroll& owner);
        ~RestoreButton() override = default;

        float getPrefWidth() const override { return restoreButtonSize; }
        float getPrefHeight() const override { return restoreButtonSize; }

        /** Sets `RestoreButton` position relative to the screen as parent is `stage.root`. */
        void setPosition(float coveredNotificationsBottom);

        void updateCount(int count);

        void block();
        void unblock();

        void show();
        void hide();

        void checkScrollX(float scrollX);

        void clicked();

        void flash();

        void act(float delta) override;

    private:
        static void centerAtNumberPosition(gdx::Actor& actor);

        NotificationsScroll& owner_;
        bool blockCheck_ = true;
        bool blockAct_ = true;
        bool active_ = false;
        int shownCount_ = -1;
        std::shared_ptr<gdx::Label> countLabel_;
        std::shared_ptr<gdx::Image> bellIcon_;
        std::shared_ptr<gdx::Image> labelInnerCircle_;
        std::shared_ptr<gdx::Image> labelOuterCircle_;
    };

    /** Display one additional notification once, to re-show an entry from the history in overview. */
    std::optional<logic::civilization::Notification> oneTimeNotification;

    explicit NotificationsScroll(WorldScreen& worldScreenRef);
    ~NotificationsScroll() override = default;

    /**
     * Prevents horizontal mouse-wheel scrolling when both axes are scrollable, preferring
     * vertical scrolling of the notification list.
     */
    virtual float getMouseWheelX() const noexcept { return 0.0f; }

    /**
     * Access to hidden state - setting it ensures the pane is fully visible or hidden and the
     * restore button is shown or hidden as needed with animation.
     */
    bool isHidden() const noexcept;
    void setIsHidden(bool value);

    /**
     * Updates widget contents if necessary and recalculates layout.
     *
     * The `covered` parameters ensure scrolling can reach the top and bottom entries cleanly.
     *
     * @param notifications              Data to display.
     * @param coveredNotificationsTop    Height of the portion covered at the top without padding.
     * @param coveredNotificationsBottom Height of the portion covered at the bottom without padding.
     */
    void update(const std::vector<logic::civilization::Notification>& notifications,
                float coveredNotificationsTop,
                float coveredNotificationsBottom);

    /** Mirrors `override fun scrollX(pixelsX: Float)`. */
    virtual void scrollX(float pixelsX);

    /** Clamps `pixelsX` into `[0, getMaxX()]` and invokes `scrollX(clamped)` (mirrors LibGDX). */
    void setScrollX(float pixelsX);

    /** Clamps `pixelsY` into `[0, getMaxY()]` and forwards to `gdx::ScrollPane::setScrollY`. */
    void setScrollY(float pixelsY);

    RestoreButton& getRestoreButton() noexcept { return *restoreButton_; }
    const std::shared_ptr<RestoreButton>& getRestoreButtonPtr() const noexcept {
        return restoreButton_;
    }

    // --- `UserSetting` companion helpers ---

    static constexpr bool isUserSettingStatic(UserSetting setting) noexcept {
        return setting == UserSetting::Disabled || setting == UserSetting::Permanent;
    }
    static constexpr UserSetting defaultUserSetting() noexcept { return UserSetting::Visible; }
    static const std::array<UserSetting, USER_SETTING_COUNT>& userSettingEntries() noexcept;
    static const std::string& userSettingName(UserSetting setting);
    static std::optional<UserSetting> userSettingFromName(std::string_view name);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    /** Scale the entire ScrollPane by this factor. */
    static constexpr float scaleFactor = 0.5f;
    /** Complement of `scaleFactor` because multiplication is cheaper. */
    static constexpr float inverseScaleFactor = 1.0f / scaleFactor;
    /** Limit width by wrapping labels to this percentage of the stage. */
    static constexpr float maxWidthOfStage = 0.333f;
    /** Logical size of the notification icons. */
    static constexpr float iconSize = 30.0f;
    /** Logical font size used in notification and category labels. */
    static constexpr int fontSize = 30;
    /** Spacing between categories and between the next turn button and the first header. */
    static constexpr float categoryTopPad = 15.0f;
    /** Spacing between rightmost Label edge and right Screen limit. */
    static constexpr float rightPadToScreenEdge = 10.0f;
    /** Extra right padding when there's a selection. */
    static constexpr float selectionExtraRightPad = 12.0f;
    /** Padding within ListItem, included in clickable area, except to the right. */
    static constexpr float listItemPad = 3.0f;
    /** Top/Bottom padding within ListItem replacing `listItemPad` for `highlightNotification_`. */
    static constexpr float selectedListItemPad = 15.0f;
    /**
     * Extra spacing between the outer edges of the category header decoration lines and
     * the left and right edges of the widest notification label.
     */
    static constexpr float categoryHorizontalPad = 13.0f;
    /** Size of the restore button. */
    static constexpr float restoreButtonSize = 42.0f;
    /** Distance of restore button to TileInfoTable and screen edge. */
    static constexpr float restoreButtonPad = 12.0f;
    /** Outer size of the number+circle within the restore button. */
    static constexpr float restoreButtonNumbersSize = 0.5f * restoreButtonSize;
    /** Font size for the count number label overlaid on the restore button. */
    static constexpr int restoreButtonNumberFontSize = 13;
    /** Center x/y coordinates of the number+circle within the restore button. */
    static constexpr float restoreButtonNumbersCenter =
        restoreButtonSize - restoreButtonNumbersSize / 2.0f;

    /** Background tint for `oneTimeNotification`. */
    static gdx::Color oneTimeNotificationColor();

    class CategoryHeader : public gdx::Table {
    public:
        CategoryHeader(NotificationsScroll& owner,
                       logic::civilization::NotificationCategory category,
                       std::shared_ptr<gdx::NinePatchDrawable> backgroundDrawable);
        ~CategoryHeader() override = default;

        /**
         * Equalizes width by adjusting length of the decoration lines.
         * Does nothing if that would leave the lines shorter than `minCategoryLineWidth_`.
         * @param newWidth average notification label width including background padding.
         */
        void increaseWidthTo(float newWidth);

    private:
        NotificationsScroll& owner_;
        gdx::Cell* leftLineCell_ = nullptr;
        gdx::Cell* rightLineCell_ = nullptr;
        float captionWidth_ = 0.0f;
    };

    class ListItem : public gdx::Table {
    public:
        ListItem(NotificationsScroll& owner,
                 const logic::civilization::Notification& notification,
                 std::shared_ptr<gdx::NinePatchDrawable> backgroundDrawable);
        ~ListItem() override = default;

        /**
         * Width of the visible Notification including background padding but not including
         * outer touchable area padding.
         */
        float itemWidth = 0.0f;

    private:
        NotificationsScroll& owner_;
        std::shared_ptr<logic::civilization::Notification> storedNotification_;
    };

    class ButtonFlashAction : public components::TemporalAction {
    public:
        explicit ButtonFlashAction(std::shared_ptr<gdx::Actor> icon);
        ~ButtonFlashAction() override = default;

        gdx::Color tempColor;

    protected:
        void update(float percent) override;

    private:
        std::weak_ptr<gdx::Actor> icon_;
    };

    struct SelectedCellInfo {
        gdx::Cell* cell = nullptr;
        gdx::Table* table = nullptr;
    };

    bool updateContent(const std::vector<logic::civilization::Notification>& notifications,
                       float coveredNotificationsTop,
                       float coveredNotificationsBottom);

    /** Should only be called when `updateContent` just rebuilt `notificationsTable_`. */
    void updateLayout();

    void updateSpacers(float coveredNotificationsTop, float coveredNotificationsBottom);

    void getUserSetting();
    void applyUserSettingChange();
    void updateUserSetting(UserSetting newSetting);

    gdx::Stage* resolveStage() const;
    std::shared_ptr<logic::GameInfo> resolveGameInfo() const;
    logic::civilization::Civilization* resolveSelectedCiv() const;
    void openEmpireOverview(overviewscreen::EmpireOverviewCategories category) const;

    static std::int32_t hashNotification(const logic::civilization::Notification& notification);
    static std::int32_t hashNotifications(
        const std::vector<logic::civilization::Notification>& notifications);

    WorldScreen& worldScreen_;

    std::int32_t notificationsHash_ = 0;

    std::shared_ptr<gdx::Table> notificationsTable_;
    gdx::Cell* topSpacerCell_ = nullptr;
    gdx::Cell* bottomSpacerCell_ = nullptr;

    float maxEntryWidth_ = 0.0f;
    /** For category header decoration lines. */
    float minCategoryLineWidth_ = 0.0f;
    /** Show `restoreButton_` when less than this much of the pane is left. */
    float scrolledAwayEpsilon_ = 0.0f;

    std::shared_ptr<RestoreButton> restoreButton_;

    std::optional<UserSetting> userSetting_;
    bool userSettingChanged_ = false;
    bool enlargeHighlight_ = false;

    /** `onClick` sets this to request highlighting on the next update (which it then triggers). */
    std::optional<logic::civilization::Notification> clickedNotification_;
    /** Set only during `updateContent` to draw the actual highlighting. */
    std::optional<logic::civilization::Notification> highlightNotification_;
    /** Set only during `updateContent` to draw the highlighted entry with a colored background. */
    bool coloredHighlight_ = false;
    /** Used once after `updateContent` to scroll the highlighted notification into view. */
    std::optional<SelectedCellInfo> selectedCell_;
};

} // namespace unciv::ui::screens::worldscreen
