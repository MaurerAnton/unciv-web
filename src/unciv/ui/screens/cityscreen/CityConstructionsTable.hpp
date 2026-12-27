#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/models/Counter.hpp"
#include "unciv/models/UncivSound.hpp"
#include "unciv/models/ruleset/IConstruction.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"

#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace unciv::view {
class CityView;
} // namespace unciv::view

namespace unciv::ui::components::widgets {
class AutoScrollPane;
class ExpanderTab;
} // namespace unciv::ui::components::widgets

namespace unciv::ui::screens::cityscreen {

class BuyButtonFactory;
class CityScreen;

/**
 * Manager to hold and coordinate two widgets for the city screen left side:
 * - Construction queue with the buy button.
 *   The queue is scrollable, limited to three quarters of the stage height when expanded.
 * - Available constructions display, scrolling, grouped with expanders and therefore of dynamic height.
 *
 * Mirrors `com.unciv.ui.screens.cityscreen.CityConstructionsTable` 1:1.
 */
class CityConstructionsTable {
public:
    /** -1 = Nothing, >= 0 queue entry (0 = current construction). */
    int selectedQueueEntry = -1;

    explicit CityConstructionsTable(CityScreen& cityScreenRef);
    ~CityConstructionsTable();

    CityConstructionsTable(const CityConstructionsTable&) = delete;
    CityConstructionsTable& operator=(const CityConstructionsTable&) = delete;

    /** Gets or sets visibility of both widgets managed by `CityConstructionsTable`. */
    bool isVisible() const;
    void setVisible(bool value);

    /** Forces layout calculation and returns the upper Table's (construction queue) width. */
    float getUpperWidth();

    /**
     * Forces layout calculation and returns the lower Table's (available constructions) width
     * - or - the upper Table's width, whichever is greater (in case the former only contains "Loading...").
     */
    float getLowerWidth();

    void addActorsToStage();

    void update(const models::ruleset::IConstruction* selectedConstruction);

private:
    struct ConstructionButtonDTO {
        const models::ruleset::IConstruction* construction = nullptr;
        std::string buttonText;
        std::optional<models::Counter<std::string>> resourcesRequired;
        std::optional<models::ruleset::RejectionReason> rejectionReason;
    };

    class QueuePreviewClickListener;

    view::CityView& cityView();
    const view::CityView& cityView() const;

    void updateQueueAndButtons(const models::ruleset::IConstruction* construction);
    void updateButtons(const models::ruleset::IConstruction* construction);
    void updateConstructionQueue();
    void updateQueuePreview(const std::vector<std::string>& queue);
    std::vector<ConstructionButtonDTO> getConstructionButtonDTOs();
    void updateAvailableConstructions();

    std::shared_ptr<gdx::Table> getQueueEntry(const std::vector<std::string>& queue,
                                              int constructionQueueIndex,
                                              const std::string& constructionName);

    template <typename Fn>
    decltype(auto) selectQueueEntry(int constructionQueueIndex, Fn&& onBeforeUpdate);
    void selectQueueEntry(int constructionQueueIndex);

    void highlightQueueEntry(gdx::Table& queueEntry, bool highlight);

    std::shared_ptr<gdx::Group> getProgressBar(const std::string& constructionName);

    std::shared_ptr<gdx::Table> getConstructionButton(
        const ConstructionButtonDTO& constructionButtonDTO);

    void highlightConstructionButton(gdx::Table& pickConstructionButton,
                                     bool highlight,
                                     bool clearOthers = false);

    bool isSelectedQueueEntry() const noexcept { return selectedQueueEntry >= 0; }

    bool cannotAddConstructionToQueue(const models::ruleset::IConstruction& construction) const;

    void addConstructionToQueue(const models::ruleset::IConstruction& construction);

    models::UncivSound getConstructionSound(const models::ruleset::IConstruction& construction) const;

    std::shared_ptr<gdx::Table> getMovePriorityButton(
        int arrowDirection,
        components::input::KeyboardBinding binding,
        int constructionQueueIndex,
        const std::string& name,
        std::function<std::optional<int>(int)> movePriority);

    std::shared_ptr<gdx::Table> getRaisePriorityButton(int constructionQueueIndex,
                                                       const std::string& name);

    std::shared_ptr<gdx::Table> getLowerPriorityButton(int constructionQueueIndex,
                                                       const std::string& name);

    std::shared_ptr<gdx::Table> getRemoveFromQueueButton(int constructionQueueIndex);

    std::shared_ptr<gdx::Table> getHeader(const std::string& title);

    void ensureQueueEntryVisible();

    /**
     * The queue widgets can be out of sync with the construction queue when this is called:
     * `selectQueueEntry` triggers asynchronous `CityScreen::updateAsync` and then scrolls to
     * the selected entry, so cells are checked defensively for bounds.
     */
    gdx::Actor* getSelectedQueueButton();

    void resizeAvailableConstructionsScrollPane();

    void addCategory(gdx::Table& targetTable,
                     const std::string& title,
                     const std::vector<std::shared_ptr<gdx::Table>>& list,
                     float prefWidth,
                     components::input::KeyboardBinding toggleKey,
                     bool startsOutOpened);
    void addCategory(gdx::Table& targetTable,
                     const std::string& title,
                     const std::vector<std::shared_ptr<gdx::Table>>& list,
                     float prefWidth,
                     components::input::KeyboardBinding toggleKey);

    CityScreen& cityScreen_;

    std::shared_ptr<gdx::Table> upperTable_;
    std::shared_ptr<components::widgets::AutoScrollPane> constructionsQueueScrollPane_;
    std::shared_ptr<gdx::Table> constructionsQueueTable_;
    std::shared_ptr<components::widgets::ExpanderTab> queueExpander_;
    std::shared_ptr<gdx::Table> buttonsTable_;
    std::unique_ptr<BuyButtonFactory> buyButtonFactory_;

    std::shared_ptr<gdx::Table> lowerTable_;
    std::shared_ptr<components::widgets::AutoScrollPane> availableConstructionsScrollPane_;
    std::shared_ptr<gdx::Table> availableConstructionsTable_;
    gdx::Cell* lowerTableScrollCell_ = nullptr;

    float pad_ = 10.0f;
    float miniQueueHeight_ = 54.0f;
    float posFromEdge_ = 5.0f;
    float stageHeight_ = 0.0f;

    gdx::Color highlightColor_;
    std::shared_ptr<std::atomic<bool>> aliveToken_;
};

} // namespace unciv::ui::screens::cityscreen
