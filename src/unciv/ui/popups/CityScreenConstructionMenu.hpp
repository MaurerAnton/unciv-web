#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/models/ruleset/IConstruction.hpp"
#include "unciv/ui/popups/AnimatedMenuPopup.hpp"
#include "unciv/view/CityView.hpp"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace unciv::ui::popups {

/**
 * Context menu for City constructions, available by right-clicking (or long-pressing) in the
 * City Screen available constructions list or production queue entries.
 *
 * Mirrors `com.unciv.ui.popups.CityScreenConstructionMenu` 1:1.
 */
class CityScreenConstructionMenu : public AnimatedMenuPopup {
public:
    /**
     * @param stage           The stage this will be shown on.
     * @param positionNextTo  Actor used to align the popup position.
     * @param cityView        The `CityView` invoking this menu.
     * @param construction    The construction that was right-clicked.
     * @param onButtonClicked Callback invoked if closed due to any action having been chosen.
     */
    CityScreenConstructionMenu(gdx::Stage& stage,
                               const gdx::Actor& positionNextTo,
                               view::CityView cityView,
                               const models::ruleset::IConstruction& construction,
                               std::function<void()> onButtonClicked);

    ~CityScreenConstructionMenu() override = default;

    /**
     * Preferred shared-ownership factory scheduling menu display once the `std::shared_ptr`
     * control block is established.
     */
    static std::shared_ptr<CityScreenConstructionMenu> create(
        gdx::Stage& stage,
        const gdx::Actor& positionNextTo,
        view::CityView cityView,
        const models::ruleset::IConstruction& construction,
        std::function<void()> onButtonClicked);

    std::shared_ptr<gdx::Table> createContentTable() override;

private:
    CityScreenConstructionMenu(DeferShowTag tag,
                               gdx::Stage& stage,
                               const gdx::Actor& positionNextTo,
                               view::CityView cityView,
                               const models::ruleset::IConstruction& construction,
                               std::function<void()> onButtonClicked);

    void initializeMenu();

    int queueSizeWithoutPerpetual() const;
    bool isPerpetual() const;
    bool isIdleConstruction() const;

    /** Cities (including this one) where changing the construction queue makes sense. */
    std::vector<view::CityView> candidateCities() const;

    /**
     * Checks whether an "All cities" menu makes sense: `true` if there is more than one city,
     * the construction is not a Wonder, and any candidate city matches [predicate].
     */
    bool allCitiesEntryValid(const std::function<bool(const view::CityView&)>& predicate) const;

    void forAllCities(const std::function<void(view::CityView&)>& action);

    bool canMoveQueueTop() const;
    void moveQueueTop();

    bool canMoveQueueEnd() const;
    void moveQueueEnd();

    bool isConstructionImprovementCreationBuilding() const;

    bool canAddQueueTop() const;
    void addQueueTop();

    bool canAddAllQueues() const;
    void addAllQueues();

    bool canAddAllQueuesTop() const;
    void addAllQueuesTop();

    bool canRemoveAllQueues() const;
    void removeAllQueues();

    bool canDisable() const;
    bool canDisableAll() const;

    /** One-time effect: disables the construction in this city only. */
    void disableEntry();

    /**
     * One-time effect: disables this construction in all cities.
     * Persistent effect: disabled in newly founded cities.
     */
    void disableEntryInAllCities();

    bool canEnable() const;
    bool canEnableAll() const;

    /** Re-enables the construction in this city only. */
    void enableEntry();

    /** Re-enables the construction in all cities and newly founded cities. */
    void enableEntryInAllCities();

    view::CityView cityView_;
    const models::ruleset::IConstruction* construction_ = nullptr;
    std::function<void()> onButtonClicked_;
    std::string constructionName_;
    int myIndex_ = -1;
};

} // namespace unciv::ui::popups
