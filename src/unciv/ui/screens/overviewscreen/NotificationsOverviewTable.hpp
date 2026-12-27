#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/Notification.hpp"
#include "unciv/ui/components/widgets/ExpanderTab.hpp"
#include "unciv/ui/components/widgets/TabbedPager.hpp"
#include "unciv/ui/screens/overviewscreen/EmpireOverviewTab.hpp"
#include "unciv/view/CivView.hpp"

#include <atomic>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace unciv::ui::screens::overviewscreen {

/**
 * Notifications history tab for `EmpireOverviewScreen`.
 *
 * Displays the current turn's notifications (highlighting unseen and new-this-turn items)
 * followed asynchronously by past turn logs grouped by `NotificationCategory`, plus a floating
 * turn-jump `SelectBox`.
 *
 * Mirrors `com.unciv.ui.screens.overviewscreen.NotificationsOverviewTable` 1:1.
 */
class NotificationsOverviewTable : public EmpireOverviewTab {
public:
    /**
     * In-session persisted state for the Notifications tab (scroll position, seen counts,
     * and collapsed turns). Does not override `isEmpty()` so it is not persisted to disk.
     *
     * Mirrors `NotificationsOverviewTable.NotificationsTabPersistableData` 1:1.
     */
    class NotificationsTabPersistableData : public EmpireOverviewTabPersistableData {
    public:
        std::optional<float> scrollY;
        std::optional<int> lastCount;
        std::optional<int> lastTurn;
        gdx::OrderedSet<int> closedTurns;

        NotificationsTabPersistableData() = default;
        NotificationsTabPersistableData(std::optional<float> scrollYVal,
                                        std::optional<int> lastCountVal,
                                        std::optional<int> lastTurnVal,
                                        gdx::OrderedSet<int> closedTurnsVal = {});
        ~NotificationsTabPersistableData() override = default;

        std::shared_ptr<models::metadata::OverviewTabPersistableData> clone() const override;
    };

    std::shared_ptr<NotificationsTabPersistableData> notificationsPersistableData;

    NotificationsOverviewTable(
        view::CivView viewingPlayerArg,
        EmpireOverviewScreen& overviewScreenRef,
        std::shared_ptr<EmpireOverviewTabPersistableData> persistedData = nullptr);
    ~NotificationsOverviewTable() override;

    void activated(int index,
                   const std::string& caption,
                   components::widgets::TabbedPager& pager) override;
    void deactivated(int index,
                     const std::string& caption,
                     components::widgets::TabbedPager& pager) override;

private:
    static constexpr float iconSize = 20.0f;
    static constexpr float tablePadding = 30.0f;
    static constexpr const char* currentTurn = "Current turn";

    struct SelectItem {
        int turn = 0;
        std::string label;

        SelectItem() = default;
        SelectItem(int turnVal, std::string labelVal)
            : turn(turnVal), label(std::move(labelVal)) {}

        const std::string& toString() const noexcept { return label; }
        bool operator==(const SelectItem& other) const noexcept {
            return turn == other.turn && label == other.label;
        }
    };

    void generateNotificationTable();
    void addNotificationLogTurnsAsync(std::size_t nextReverseIndex);
    void refreshSelectBoxItems();
    float resolveSelectBoxBackgroundWidth() const;

    std::shared_ptr<gdx::Table> oneTurnTable(
        int turn,
        const std::vector<logic::civilization::Notification>& notifications,
        bool doHighlight);
    std::shared_ptr<gdx::Label> getTurnLabel(int turn) const;
    std::shared_ptr<gdx::Table> getCategoryTable(
        logic::civilization::NotificationCategory category) const;
    std::shared_ptr<gdx::Table> getNotificationTable(
        int index,
        const logic::civilization::Notification& notification,
        bool doHighlight);
    std::shared_ptr<gdx::SelectBox<SelectItem>> getSelectBox();
    void scrollTo(int turn, const components::widgets::ExpanderTab& expander);

    const std::vector<logic::civilization::Civilization::NotificationsLog>& notificationLog_;
    float stageWidth_ = 0.0f;
    float notificationWidth_ = 0.0f;

    /** Color for notifications that are new this turn but already seen. Defaults to Eggshell. */
    gdx::Color highlightColor1_;
    /** Color for notifications that are new and unseen this turn. Defaults to intensified Bisque. */
    gdx::Color highlightColor2_;

    int highlightCount1_ = 0;
    int highlightCount2_ = 0;

    gdx::OrderedMap<int, std::shared_ptr<components::widgets::ExpanderTab>> expanders_;
    std::vector<SelectItem> selectItems_;
    float selectWidth_ = 0.0f;
    std::shared_ptr<gdx::SelectBox<SelectItem>> selectBox_;
    std::shared_ptr<std::atomic<bool>> aliveToken_;
};

} // namespace unciv::ui::screens::overviewscreen
