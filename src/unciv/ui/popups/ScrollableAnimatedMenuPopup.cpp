#include "unciv/ui/popups/ScrollableAnimatedMenuPopup.hpp"

#include "unciv/ui/components/widgets/AutoScrollPane.hpp"

#include <algorithm>
#include <utility>

namespace unciv::ui::popups {

namespace {

float effectiveCellPrefWidth(const gdx::Cell& cell) {
    float w = cell.width_.value_or(cell.actor ? cell.actor->getPrefWidth() : 0.0f);
    if (cell.minWidth_.has_value()) {
        w = std::max(w, *cell.minWidth_);
    }
    if (cell.maxWidth_.has_value()) {
        w = std::min(w, *cell.maxWidth_);
    }
    return w + cell.padLeft_ + cell.padRight_;
}

float effectiveCellPrefHeight(const gdx::Cell& cell) {
    float h = cell.height_.value_or(cell.actor ? cell.actor->getPrefHeight() : 0.0f);
    if (cell.minHeight_.has_value()) {
        h = std::max(h, *cell.minHeight_);
    }
    if (cell.maxHeight_.has_value()) {
        h = std::min(h, *cell.maxHeight_);
    }
    return h + cell.padTop_ + cell.padBottom_;
}

// Mirrors LibGDX Table.getRowPrefHeight(rowIndex).
float getTableRowPrefHeight(const gdx::Table& table, int rowIndex) {
    int currentRow = 0;
    float rowHeight = 0.0f;
    for (const auto& cell : table.getCells()) {
        if (!cell) {
            continue;
        }
        if (currentRow == rowIndex) {
            rowHeight = std::max(rowHeight, effectiveCellPrefHeight(*cell));
        }
        if (cell->endRow_) {
            if (currentRow == rowIndex) {
                break;
            }
            ++currentRow;
        }
    }
    return rowHeight;
}

// Mirrors LibGDX Table.getColumnPrefWidth(columnIndex).
float getTableColumnPrefWidth(const gdx::Table& table, int columnIndex) {
    int currentCol = 0;
    float colWidth = 0.0f;
    for (const auto& cell : table.getCells()) {
        if (!cell) {
            continue;
        }
        if (currentCol == columnIndex) {
            colWidth = std::max(colWidth, effectiveCellPrefWidth(*cell));
        }
        currentCol += std::max(1, cell->colspan_);
        if (cell->endRow_) {
            currentCol = 0;
        }
    }
    return colWidth;
}

} // namespace

ScrollableAnimatedMenuPopup::ScrollableAnimatedMenuPopup(gdx::Stage& stage,
                                                         const gdx::Actor& actor,
                                                         int align)
    : AnimatedMenuPopup(stage, actor, align) {
    setName("ScrollableAnimatedMenuPopup");
}

ScrollableAnimatedMenuPopup::ScrollableAnimatedMenuPopup(DeferShowTag tag,
                                                         gdx::Stage& stage,
                                                         const gdx::Actor& actor,
                                                         int align)
    : AnimatedMenuPopup(tag, stage, actor, align) {
    setName("ScrollableAnimatedMenuPopup");
}

std::shared_ptr<gdx::Table> ScrollableAnimatedMenuPopup::createContentTable() {
    std::shared_ptr<gdx::Table> top = createScrollableContent();
    if (!top) {
        return nullptr;
    }

    // Build content by wrapping scrollable and fixed parts
    std::shared_ptr<gdx::Table> table = createWrapperTable();
    auto scroll = std::make_shared<components::widgets::AutoScrollPane>(top);
    // gdx::ScrollPane inherits Actor::getPrefWidth/Height (size-backed), so seed size from child pref size.
    scroll->setSize(top->getPrefWidth(), top->getPrefHeight());
    gdx::Cell& scrollCell = table->add(scroll).growX();
    table->row();
    std::shared_ptr<gdx::Table> bottom = createFixedContent();
    if (bottom) {
        table->add(std::move(bottom));
    }

    // ScrollBars need to be told their size
    const float paddedMaxHeight = maxPopupHeight();
    const float desiredTotalHeight = table->getPrefHeight();
    const float desiredScrollHeight = getTableRowPrefHeight(*table, 0);
    const float scrollHeight =
        (desiredTotalHeight <= paddedMaxHeight)
            ? desiredScrollHeight
            : (paddedMaxHeight - (desiredTotalHeight - desiredScrollHeight));

    const float paddedMaxWidth = maxPopupWidth();
    const float desiredTotalWidth = table->getPrefWidth();
    const float desiredContentWidth = getTableColumnPrefWidth(*table, 0);
    // Mirrors upstream ScrollableAnimatedMenuPopup.kt exact condition.
    const float scrollWidth =
        (desiredTotalWidth <= paddedMaxHeight)
            ? desiredContentWidth
            : (paddedMaxWidth - (desiredTotalWidth - desiredContentWidth));

    scrollCell.size(scrollWidth, scrollHeight);

    return table;
}

std::shared_ptr<gdx::Table> ScrollableAnimatedMenuPopup::createWrapperTable() {
    return AnimatedMenuPopup::createContentTable();
}

float ScrollableAnimatedMenuPopup::maxPopupWidth() {
    return 0.95f * stageToShowOn.getWidth() - 5.0f;
}

float ScrollableAnimatedMenuPopup::maxPopupHeight() {
    return 0.95f * stageToShowOn.getHeight() - 5.0f;
}

} // namespace unciv::ui::popups
