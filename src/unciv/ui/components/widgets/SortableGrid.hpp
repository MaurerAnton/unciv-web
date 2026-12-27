#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ui/components/widgets/IconCircleGroup.hpp"

#include <algorithm>
#include <concepts>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace unciv::view {
class CivView;
} // namespace unciv::view

namespace unciv::ui::components::widgets {

/** Sort direction enum mirroring `SortableGrid.SortDirection`. */
enum class SortDirection {
    None,
    Ascending,
    Descending
};

/**
 * Simple horizontal layout group mirroring LibGDX `HorizontalGroup`, used by
 * `SortableGrid::LayoutHeaderElement` to place header text and sort arrow side by side.
 */
class HorizontalGroup : public gdx::WidgetGroup {
public:
    HorizontalGroup() = default;
    ~HorizontalGroup() override = default;

    HorizontalGroup& align(int a) noexcept {
        align_ = a;
        invalidate();
        return *this;
    }
    int getAlign() const noexcept { return align_; }

    float getPrefWidth() const override;
    float getPrefHeight() const override;
    void layout() override;

private:
    int align_ = gdx::Align::left;
};

/**
 * Non-templated support & hook registry for `SortableGrid` template instantiations.
 */
class SortableGridSupport {
public:
    /** Optional hooks decoupling `SortableGrid` from `UncivTooltip` and `Scene2dExtensions`. */
    struct RuntimeHooks {
        /** Mirrors `actor.addTooltip(text, size, tipAlign = Align.center, hideIcons = hideIcons)`. */
        std::function<void(gdx::Actor& actor,
                           const std::string& text,
                           float size,
                           int tipAlign,
                           bool hideIcons)>
            addHeaderTooltip;
    };

    /** Mirrors `Fonts.sortUpArrow` (U+2191) and `Fonts.sortDownArrow` (U+2193) in UTF-8. */
    static constexpr const char* kSortUpArrowUtf8 = "\xE2\x86\x91";
    static constexpr const char* kSortDownArrowUtf8 = "\xE2\x86\x93";

    static std::shared_ptr<gdx::Label> createSortSymbolLabel(bool descending);
    static gdx::Cell& addSeparatorRow(gdx::Table& table, const gdx::Color& color, float padVert);
    static void applyHeaderTooltip(gdx::Actor& actor,
                                   const std::string& tip,
                                   bool hideIcons);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();
};

/**
 * Concept capturing the contract of `com.unciv.ui.components.ISortableGridContentProvider<IT, ACT>`.
 * Concrete column provider types (or pointer/shared_ptr wrappers via `ColumnProviderTraits`)
 * satisfy this contract when instantiating `SortableGrid`.
 */
template <typename CT, typename IT, typename ACT>
struct SortableGridColumnTraits {
    static bool isVisible(const CT& col, const view::CivView* viewingPlayer) {
        return viewingPlayer == nullptr ? true : col.isVisible(*viewingPlayer);
    }
    static int align(const CT& col) { return col.getAlign(); }
    static bool fillX(const CT& col) { return col.getFillX(); }
    static bool expandX(const CT& col) { return col.getExpandX(); }
    static bool equalizeHeight(const CT& col) { return col.getEqualizeHeight(); }
    static SortDirection defaultSort(const CT& col) { return col.getDefaultSort(); }
    static std::string headerTip(const CT& col) { return col.getHeaderTip(); }
    static bool headerTipHideIcons(const CT& col) { return col.getHeaderTipHideIcons(); }
    static std::function<int(const IT&, const IT&)> getComparator(const CT& col) {
        return col.getComparator();
    }
    static std::shared_ptr<gdx::Actor> getHeaderActor(const CT& col, float iconSize) {
        return col.getHeaderActor(iconSize);
    }
    static std::shared_ptr<gdx::Actor> getEntryActor(const CT& col,
                                                     const IT& item,
                                                     float iconSize,
                                                     ACT actionContext) {
        return col.getEntryActor(item, iconSize, actionContext);
    }
    static std::shared_ptr<gdx::Actor> getTotalsActor(const CT& col,
                                                      const std::vector<IT>& items) {
        return col.getTotalsActor(items);
    }
};

/** Pointer specialization allowing `CT = ISortableGridContentProvider<IT, ACT>*` or `shared_ptr<...>`. */
template <typename InnerCT, typename IT, typename ACT>
struct SortableGridColumnTraits<std::shared_ptr<InnerCT>, IT, ACT> {
    static bool isVisible(const std::shared_ptr<InnerCT>& col, const view::CivView* viewingPlayer) {
        return (!col || viewingPlayer == nullptr) ? true : col->isVisible(*viewingPlayer);
    }
    static int align(const std::shared_ptr<InnerCT>& col) { return col->getAlign(); }
    static bool fillX(const std::shared_ptr<InnerCT>& col) { return col->getFillX(); }
    static bool expandX(const std::shared_ptr<InnerCT>& col) { return col->getExpandX(); }
    static bool equalizeHeight(const std::shared_ptr<InnerCT>& col) {
        return col->getEqualizeHeight();
    }
    static SortDirection defaultSort(const std::shared_ptr<InnerCT>& col) {
        return col->getDefaultSort();
    }
    static std::string headerTip(const std::shared_ptr<InnerCT>& col) { return col->getHeaderTip(); }
    static bool headerTipHideIcons(const std::shared_ptr<InnerCT>& col) {
        return col->getHeaderTipHideIcons();
    }
    static std::function<int(const IT&, const IT&)> getComparator(
        const std::shared_ptr<InnerCT>& col) {
        return col->getComparator();
    }
    static std::shared_ptr<gdx::Actor> getHeaderActor(const std::shared_ptr<InnerCT>& col,
                                                      float iconSize) {
        return col->getHeaderActor(iconSize);
    }
    static std::shared_ptr<gdx::Actor> getEntryActor(const std::shared_ptr<InnerCT>& col,
                                                     const IT& item,
                                                     float iconSize,
                                                     ACT actionContext) {
        return col->getEntryActor(item, iconSize, actionContext);
    }
    static std::shared_ptr<gdx::Actor> getTotalsActor(const std::shared_ptr<InnerCT>& col,
                                                      const std::vector<IT>& items) {
        return col->getTotalsActor(items);
    }
};

template <typename InnerCT, typename IT, typename ACT>
struct SortableGridColumnTraits<InnerCT*, IT, ACT> {
    static bool isVisible(InnerCT* col, const view::CivView* viewingPlayer) {
        return (!col || viewingPlayer == nullptr) ? true : col->isVisible(*viewingPlayer);
    }
    static int align(InnerCT* col) { return col->getAlign(); }
    static bool fillX(InnerCT* col) { return col->getFillX(); }
    static bool expandX(InnerCT* col) { return col->getExpandX(); }
    static bool equalizeHeight(InnerCT* col) { return col->getEqualizeHeight(); }
    static SortDirection defaultSort(InnerCT* col) { return col->getDefaultSort(); }
    static std::string headerTip(InnerCT* col) { return col->getHeaderTip(); }
    static bool headerTipHideIcons(InnerCT* col) { return col->getHeaderTipHideIcons(); }
    static std::function<int(const IT&, const IT&)> getComparator(InnerCT* col) {
        return col->getComparator();
    }
    static std::shared_ptr<gdx::Actor> getHeaderActor(InnerCT* col, float iconSize) {
        return col->getHeaderActor(iconSize);
    }
    static std::shared_ptr<gdx::Actor> getEntryActor(InnerCT* col,
                                                     const IT& item,
                                                     float iconSize,
                                                     ACT actionContext) {
        return col->getEntryActor(item, iconSize, actionContext);
    }
    static std::shared_ptr<gdx::Actor> getTotalsActor(InnerCT* col,
                                                      const std::vector<IT>& items) {
        return col->getTotalsActor(items);
    }
};

/**
 * Generic sortable grid widget with clickable headers, sort direction indicators,
 * optional detached header row, equalized row heights, and totals row.
 *
 * Mirrors `com.unciv.ui.components.widgets.SortableGrid<IT, ACT, CT>` 1:1.
 */
template <typename IT, typename ACT, typename CT>
class SortableGrid : public gdx::Table {
public:
    using SortDirection = ::unciv::ui::components::widgets::SortDirection;
    using Traits = SortableGridColumnTraits<CT, IT, ACT>;

    /** Interface defining persisted or transient sorting state for the grid. */
    class ISortState {
    public:
        virtual ~ISortState() = default;
        virtual CT getSortedBy() const = 0;
        virtual void setSortedBy(CT column) = 0;
        virtual SortDirection getDirection() const = 0;
        virtual void setDirection(SortDirection dir) = 0;
    };

    /** Wrapper holding a header cell's outer container, original header actor, and sort state. */
    class IHeaderElement {
    public:
        virtual ~IHeaderElement() = default;
        virtual std::shared_ptr<gdx::Actor> getOuterActor() const = 0;
        virtual std::shared_ptr<gdx::Actor> getHeaderActor() const = 0;
        virtual SortDirection getSortShown() const = 0;
        virtual void setSortShown(SortDirection dir) = 0;
        virtual void setSortState(SortDirection newSort) = 0;
        virtual void removeSortSymbol(const std::shared_ptr<gdx::Label>& sortSymbol) = 0;
        virtual void showSortSymbol(const std::shared_ptr<gdx::Label>& sortSymbol) = 0;
        virtual void sizeCell(gdx::Cell& cell) { (void)cell; }
    };

    using UpdateCallback =
        std::function<void(gdx::Table& header, gdx::Table& details, gdx::Table& totals)>;

    std::shared_ptr<gdx::Table> details;

    SortableGrid(std::vector<CT> columns,
                 std::vector<IT> data,
                 ACT actionContext,
                 std::shared_ptr<ISortState> sortState = nullptr,
                 float iconSize = 50.0f,
                 float paddingVert = 5.0f,
                 float paddingHorz = 8.0f,
                 bool separateHeader = false,
                 const view::CivView* viewingPlayer = nullptr,
                 UpdateCallback updateCallback = nullptr)
        : gdx::Table(),
          details(std::make_shared<gdx::Table>()),
          columns_(std::move(columns)),
          data_(std::move(data)),
          actionContext_(std::move(actionContext)),
          iconSize_(iconSize),
          separateHeader_(separateHeader),
          viewingPlayer_(viewingPlayer),
          updateCallback_(std::move(updateCallback)),
          headerRow_(std::make_shared<gdx::Table>()),
          totalsRow_(std::make_shared<gdx::Table>()) {
        if (sortState) {
            sortState_ = std::move(sortState);
        } else {
            bool foundVisible = false;
            for (const CT& col : columns_) {
                if (Traits::isVisible(col, viewingPlayer_)) {
                    sortState_ = std::make_shared<DefaultSortState>(col);
                    foundVisible = true;
                    break;
                }
            }
            if (!foundVisible) {
                throw std::logic_error("SortableGrid initialized with all columns hidden");
            }
        }

        if (separateHeader_) {
            for (const CT& col : columns_) {
                if (Traits::isVisible(col, viewingPlayer_) && Traits::expandX(col)) {
                    throw std::invalid_argument(
                        "SortableGrid currently does not support separateHeader combined with expanding columns");
                }
            }
        }

        headerRow_->defaults().pad(paddingVert, paddingHorz, paddingVert, paddingHorz).minWidth(iconSize_);
        details->defaults().pad(paddingVert, paddingHorz, paddingVert, paddingHorz).minWidth(iconSize_);
        totalsRow_->defaults().pad(paddingVert, paddingHorz, paddingVert, paddingHorz).minWidth(iconSize_);

        initHeader();
        updateHeader();
        updateDetails();
        initTotals();
        fireCallback();

        top();
        if (!separateHeader_) {
            add(headerRow_).row();
            SortableGridSupport::addSeparatorRow(*this, gdx::Color::GRAY, paddingVert);
        }
        add(details).row();
        SortableGridSupport::addSeparatorRow(*this, gdx::Color::GRAY, paddingVert);
        add(totalsRow_);
    }

    ~SortableGrid() override = default;

    /** Provides the header row separately if and only if `separateHeader` is true. */
    std::shared_ptr<gdx::Table> getHeader() const {
        if (!separateHeader_) {
            throw std::logic_error(
                "You can't call SortableGrid.getHeader unless you set separateHeader to true");
        }
        return headerRow_;
    }

    /** Updates data (if provided), sort icons, and detail rows (does not invoke `updateCallback`). */
    void update(const std::vector<IT>* newData = nullptr) {
        if (newData != nullptr) {
            data_ = *newData;
        }
        updateHeader();
        updateDetails();
    }

    void update(std::vector<IT> newData) {
        data_ = std::move(newData);
        updateHeader();
        updateDetails();
    }

    /** Updates the sort direction arrow icons in the header row. */
    void updateHeader() {
        const CT currentSortBy = sortState_->getSortedBy();
        const SortDirection currentDir = sortState_->getDirection();
        for (std::size_t i = 0; i < columns_.size(); ++i) {
            auto it = headerElements_.find(i);
            if (it == headerElements_.end() || !it->second) continue;
            const SortDirection dir = (currentSortBy == columns_[i]) ? currentDir : SortDirection::None;
            it->second->setSortState(dir);
        }
    }

    /** Rebuilds the grid detail cells with the current data and sort state. */
    void updateDetails() {
        details->clearChildren();
        if (data_.empty()) return;

        std::vector<std::size_t> indices(data_.size());
        for (std::size_t i = 0; i < data_.size(); ++i) {
            indices[i] = i;
        }

        const SortDirection dir = sortState_->getDirection();
        if (dir != SortDirection::None) {
            const auto comparator = Traits::getComparator(sortState_->getSortedBy());
            if (comparator) {
                std::stable_sort(indices.begin(), indices.end(), [&](std::size_t a, std::size_t b) {
                    const int cmp = comparator(data_[a], data_[b]);
                    return dir == SortDirection::Ascending ? (cmp < 0) : (cmp > 0);
                });
            }
        }

        std::vector<gdx::Cell*> cellsToEqualize;
        for (std::size_t rowIdx : indices) {
            const IT& item = data_[rowIdx];
            for (const CT& column : columns_) {
                if (!Traits::isVisible(column, viewingPlayer_)) continue;
                auto actor = Traits::getEntryActor(column, item, iconSize_, actionContext_);
                if (!actor) {
                    // An explicit empty actor disambiguates `Table::add(shared_ptr<Actor>)` from
                    // `Table::add(const std::string&)` (both accept `nullptr`).
                    details->add(std::shared_ptr<gdx::Actor>{});
                    continue;
                }
                gdx::Cell& cell = details->add(std::move(actor));
                cell.align(Traits::align(column));
                if (Traits::fillX(column)) cell.fillX();
                if (Traits::expandX(column)) cell.expandX();
                if (Traits::equalizeHeight(column)) {
                    cellsToEqualize.push_back(&cell);
                }
            }
            details->row();
        }

        // Equalize row heights across cells marked `equalizeHeight`.
        if (!cellsToEqualize.empty()) {
            float largestHeight = 0.0f;
            for (const gdx::Cell* cell : cellsToEqualize) {
                if (cell && cell->actor) {
                    largestHeight = std::max(largestHeight, cell->actor->getPrefHeight());
                }
            }
            for (gdx::Cell* cell : cellsToEqualize) {
                if (cell) {
                    cell->minHeight(largestHeight);
                }
            }
        }
    }

    /** Changes the active sort column and direction, re-sorts, and invokes `updateCallback`. */
    void setSort(CT sortBy, SortDirection direction) {
        sortState_->setSortedBy(std::move(sortBy));
        sortState_->setDirection(direction);
        update();
        fireCallback();
    }

    /** Finds the first cell in `details` containing an actor of type `T` matching `predicate`. */
    template <std::derived_from<gdx::Actor> T, typename Pred>
        requires std::invocable<Pred&, T&>
    gdx::Cell* findCell(Pred&& predicate) const {
        for (const auto& cell : details->getCells()) {
            if (!cell || !cell->actor) continue;
            if (auto* typed = dynamic_cast<T*>(cell->actor.get())) {
                if (predicate(*typed)) {
                    return cell.get();
                }
            }
        }
        return nullptr;
    }

    /** Finds the first cell in `details` containing an actor of type `T` with `getName() == name`. */
    template <std::derived_from<gdx::Actor> T>
    gdx::Cell* findCell(const std::string& name) const {
        return findCell<T>([&name](const T& actor) { return actor.getName() == name; });
    }

    const std::shared_ptr<gdx::Table>& getTotalsRow() const noexcept { return totalsRow_; }
    const std::shared_ptr<ISortState>& getSortState() const noexcept { return sortState_; }

private:
    class DefaultSortState final : public ISortState {
    public:
        explicit DefaultSortState(CT initialColumn) : sortedBy_(std::move(initialColumn)) {}
        CT getSortedBy() const override { return sortedBy_; }
        void setSortedBy(CT column) override { sortedBy_ = std::move(column); }
        SortDirection getDirection() const override { return direction_; }
        void setDirection(SortDirection dir) override { direction_ = dir; }

    private:
        CT sortedBy_;
        SortDirection direction_ = SortDirection::None;
    };

    class EmptyHeaderElement final : public IHeaderElement {
    public:
        EmptyHeaderElement() : outerActor_(std::make_shared<gdx::Actor>()) {}
        std::shared_ptr<gdx::Actor> getOuterActor() const override { return outerActor_; }
        std::shared_ptr<gdx::Actor> getHeaderActor() const override { return nullptr; }
        SortDirection getSortShown() const override { return sortShown_; }
        void setSortShown(SortDirection dir) override { sortShown_ = dir; }
        void setSortState(SortDirection) override {}
        void removeSortSymbol(const std::shared_ptr<gdx::Label>&) override {}
        void showSortSymbol(const std::shared_ptr<gdx::Label>&) override {}

    private:
        std::shared_ptr<gdx::Actor> outerActor_;
        SortDirection sortShown_ = SortDirection::None;
    };

    class IconHeaderElement final : public IHeaderElement {
    public:
        IconHeaderElement(SortableGrid& grid,
                          const CT& column,
                          std::shared_ptr<gdx::Actor> headerActor)
            : grid_(grid),
              headerActor_(std::move(headerActor)),
              outerActor_(std::make_shared<gdx::Group>()) {
            outerActor_->setTransform(false); // Mirrors NonTransformGroup
            outerActor_->setSize(grid_.iconSize_, grid_.iconSize_);
            outerActor_->addActor(headerActor_);
            headerActor_->setSize(grid_.iconSize_, grid_.iconSize_);
            headerActor_->setPosition(
                outerActor_->getWidth() * 0.5f - headerActor_->getWidth() * 0.5f,
                outerActor_->getHeight() * 0.5f - headerActor_->getHeight() * 0.5f);
            grid_.initActivationAndTooltip(*this, column);
        }

        std::shared_ptr<gdx::Actor> getOuterActor() const override { return outerActor_; }
        std::shared_ptr<gdx::Actor> getHeaderActor() const override { return headerActor_; }
        SortDirection getSortShown() const override { return sortShown_; }
        void setSortShown(SortDirection dir) override { sortShown_ = dir; }

        void sizeCell(gdx::Cell& cell) override { cell.size(grid_.iconSize_); }
        void setSortState(SortDirection newSort) override {
            grid_.setSortStateImpl(*this, newSort);
        }
        void removeSortSymbol(const std::shared_ptr<gdx::Label>& sortSymbol) override {
            if (sortSymbol) outerActor_->removeActor(sortSymbol.get());
        }
        void showSortSymbol(const std::shared_ptr<gdx::Label>& sortSymbol) override {
            if (sortSymbol) {
                sortSymbol->setPosition(grid_.iconSize_ - 2.0f, 0.0f);
                outerActor_->addActor(sortSymbol);
            }
        }

    private:
        SortableGrid& grid_;
        std::shared_ptr<gdx::Actor> headerActor_;
        std::shared_ptr<gdx::Group> outerActor_;
        SortDirection sortShown_ = SortDirection::None;
    };

    class LayoutHeaderElement final : public IHeaderElement {
    public:
        LayoutHeaderElement(SortableGrid& grid,
                            const CT& column,
                            std::shared_ptr<gdx::Actor> headerActor)
            : grid_(grid),
              headerActor_(std::move(headerActor)),
              outerActor_(std::make_shared<HorizontalGroup>()) {
            outerActor_->align(Traits::align(column));
            outerActor_->addActor(headerActor_);
            grid_.initActivationAndTooltip(*this, column);
        }

        std::shared_ptr<gdx::Actor> getOuterActor() const override { return outerActor_; }
        std::shared_ptr<gdx::Actor> getHeaderActor() const override { return headerActor_; }
        SortDirection getSortShown() const override { return sortShown_; }
        void setSortShown(SortDirection dir) override { sortShown_ = dir; }

        void setSortState(SortDirection newSort) override {
            grid_.setSortStateImpl(*this, newSort);
        }
        void removeSortSymbol(const std::shared_ptr<gdx::Label>& sortSymbol) override {
            if (sortSymbol) outerActor_->removeActor(sortSymbol.get());
        }
        void showSortSymbol(const std::shared_ptr<gdx::Label>& sortSymbol) override {
            if (sortSymbol) outerActor_->addActor(sortSymbol);
        }

    private:
        SortableGrid& grid_;
        std::shared_ptr<gdx::Actor> headerActor_;
        std::shared_ptr<HorizontalGroup> outerActor_;
        SortDirection sortShown_ = SortDirection::None;
    };

    void fireCallback() {
        if (!updateCallback_) return;
        headerRow_->pack();
        details->pack();
        totalsRow_->pack();
        updateCallback_(*headerRow_, *details, *totalsRow_);
    }

    void initHeader() {
        sortSymbolAsc_ = SortableGridSupport::createSortSymbolLabel(/*descending=*/false);
        sortSymbolDesc_ = SortableGridSupport::createSortSymbolLabel(/*descending=*/true);

        for (std::size_t i = 0; i < columns_.size(); ++i) {
            const CT& column = columns_[i];
            if (!Traits::isVisible(column, viewingPlayer_)) continue;
            auto element = getHeaderElement(column);
            gdx::Cell& cell = headerRow_->add(element->getOuterActor());
            element->sizeCell(cell);
            cell.align(Traits::align(column));
            if (Traits::fillX(column)) cell.fillX();
            if (Traits::expandX(column)) cell.expandX();
            headerElements_[i] = std::move(element);
        }

        if (headerElements_.empty()) {
            throw std::logic_error("SortableGrid initialized with all columns hidden");
        }
    }

    void initTotals() {
        for (const CT& column : columns_) {
            if (!Traits::isVisible(column, viewingPlayer_)) continue;
            gdx::Cell& cell = totalsRow_->add(Traits::getTotalsActor(column, data_));
            cell.align(Traits::align(column));
            if (Traits::fillX(column)) cell.fillX();
            if (Traits::expandX(column)) cell.expandX();
        }
    }

    void toggleSort(const CT& sortBy) {
        const SortDirection currentDir =
            (sortState_->getSortedBy() == sortBy) ? sortState_->getDirection() : SortDirection::None;
        SortDirection inverted = Traits::defaultSort(sortBy);
        if (currentDir == SortDirection::Ascending) {
            inverted = SortDirection::Descending;
        } else if (currentDir == SortDirection::Descending) {
            inverted = SortDirection::Ascending;
        }
        setSort(sortBy, inverted);
    }

    void initActivationAndTooltip(IHeaderElement& element, const CT& column) {
        if (Traits::defaultSort(column) != SortDirection::None) {
            if (auto outer = element.getOuterActor()) {
                outer->addListener(std::make_shared<gdx::ClickListener>(
                    [this, col = column]() { toggleSort(col); }));
            }
        }
        const std::string tip = Traits::headerTip(column);
        if (!tip.empty()) {
            if (auto hdr = element.getHeaderActor()) {
                SortableGridSupport::applyHeaderTooltip(
                    *hdr, tip, Traits::headerTipHideIcons(column));
            }
        }
    }

    void setSortStateImpl(IHeaderElement& element, SortDirection newSort) {
        if (newSort == element.getSortShown()) return;
        element.removeSortSymbol(sortSymbolAsc_);
        element.removeSortSymbol(sortSymbolDesc_);
        element.setSortShown(newSort);
        if (newSort == SortDirection::None) return;
        const auto& symbol =
            (newSort == SortDirection::Descending) ? sortSymbolDesc_ : sortSymbolAsc_;
        element.showSortSymbol(symbol);
    }

    std::unique_ptr<IHeaderElement> getHeaderElement(const CT& column) {
        std::shared_ptr<gdx::Actor> headerActor = Traits::getHeaderActor(column, iconSize_);
        if (!headerActor) {
            return std::make_unique<EmptyHeaderElement>();
        }
        if (dynamic_cast<gdx::Image*>(headerActor.get()) != nullptr ||
            dynamic_cast<IconCircleGroupBase*>(headerActor.get()) != nullptr) {
            return std::make_unique<IconHeaderElement>(*this, column, std::move(headerActor));
        }
        if (dynamic_cast<gdx::Widget*>(headerActor.get()) != nullptr ||
            dynamic_cast<gdx::WidgetGroup*>(headerActor.get()) != nullptr) {
            return std::make_unique<LayoutHeaderElement>(*this, column, std::move(headerActor));
        }
        return std::make_unique<IconHeaderElement>(*this, column, std::move(headerActor));
    }

    std::vector<CT> columns_;
    std::vector<IT> data_;
    ACT actionContext_;
    std::shared_ptr<ISortState> sortState_;
    float iconSize_ = 50.0f;
    bool separateHeader_ = false;
    const view::CivView* viewingPlayer_ = nullptr;
    UpdateCallback updateCallback_;

    std::shared_ptr<gdx::Table> headerRow_;
    std::unordered_map<std::size_t, std::unique_ptr<IHeaderElement>> headerElements_;
    std::shared_ptr<gdx::Label> sortSymbolAsc_;
    std::shared_ptr<gdx::Label> sortSymbolDesc_;
    std::shared_ptr<gdx::Table> totalsRow_;
};

} // namespace unciv::ui::components::widgets
