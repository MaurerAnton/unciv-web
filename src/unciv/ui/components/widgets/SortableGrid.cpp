#include "unciv/ui/components/widgets/SortableGrid.hpp"

#include "unciv/models/translations/TranslationExtensions.hpp"

#include <algorithm>
#include <mutex>
#include <utility>

namespace unciv::ui::components::widgets {

namespace {

std::mutex& sortableGridHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

SortableGridSupport::RuntimeHooks& sortableGridHooksSlot() {
    static SortableGridSupport::RuntimeHooks hooks;
    return hooks;
}

int countTableColumns(const gdx::Table& table) {
    int maxCols = 0;
    int curCols = 0;
    for (const auto& cell : table.getCells()) {
        if (!cell) continue;
        curCols += cell->colspan_;
        if (cell->endRow_) {
            maxCols = std::max(maxCols, curCols);
            curCols = 0;
        }
    }
    return std::max(1, std::max(maxCols, curCols));
}

} // namespace

// --- HorizontalGroup ---

float HorizontalGroup::getPrefWidth() const {
    float total = 0.0f;
    for (const auto& child : getChildren()) {
        if (child) total += child->getPrefWidth();
    }
    return total;
}

float HorizontalGroup::getPrefHeight() const {
    float maxH = 0.0f;
    for (const auto& child : getChildren()) {
        if (child) maxH = std::max(maxH, child->getPrefHeight());
    }
    return maxH;
}

void HorizontalGroup::layout() {
    const float totalW = getPrefWidth();
    const float h = getHeight() > 0.0f ? getHeight() : getPrefHeight();
    float xCursor = 0.0f;
    if ((align_ & gdx::Align::right) != 0) {
        xCursor = std::max(0.0f, getWidth() - totalW);
    } else if ((align_ & gdx::Align::left) == 0) {
        xCursor = std::max(0.0f, (getWidth() - totalW) * 0.5f);
    }

    for (const auto& child : getChildren()) {
        if (!child) continue;
        const float cw = child->getPrefWidth();
        const float ch = child->getPrefHeight();
        float y = 0.0f;
        if ((align_ & gdx::Align::top) != 0) {
            y = h - ch;
        } else if ((align_ & gdx::Align::bottom) == 0) {
            y = (h - ch) * 0.5f;
        }
        child->setBounds(xCursor, y, cw, ch);
        child->validate();
        xCursor += cw;
    }
}

// --- SortableGridSupport ---

void SortableGridSupport::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(sortableGridHooksMutex());
    sortableGridHooksSlot() = std::move(hooks);
}

SortableGridSupport::RuntimeHooks SortableGridSupport::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(sortableGridHooksMutex());
    return sortableGridHooksSlot();
}

void SortableGridSupport::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(sortableGridHooksMutex());
    sortableGridHooksSlot() = RuntimeHooks{};
}

std::shared_ptr<gdx::Label> SortableGridSupport::createSortSymbolLabel(bool descending) {
    const char* arrow = descending ? kSortDownArrowUtf8 : kSortUpArrowUtf8;
    return std::make_shared<gdx::Label>(models::translations::tr(arrow));
}

gdx::Cell& SortableGridSupport::addSeparatorRow(gdx::Table& table,
                                                const gdx::Color& color,
                                                float padVert) {
    const auto& cells = table.getCells();
    if (!cells.empty() && cells.back() && !cells.back()->endRow_) {
        table.row();
    }
    auto sep = std::make_shared<gdx::Image>(std::make_shared<gdx::ColorDrawable>(color));
    gdx::Cell& cell = table.add(std::move(sep));
    cell.colspan(countTableColumns(table))
        .height(1.0f)
        .fillX()
        .pad(padVert, 0.0f, padVert, 0.0f);
    table.row();
    return cell;
}

void SortableGridSupport::applyHeaderTooltip(gdx::Actor& actor,
                                             const std::string& tip,
                                             bool hideIcons) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.addHeaderTooltip) {
        hooks.addHeaderTooltip(actor, tip, 18.0f, gdx::Align::center, hideIcons);
    }
}

} // namespace unciv::ui::components::widgets
