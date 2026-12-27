#include "unciv/ui/components/widgets/ScalingTableWrapper.hpp"

#include "gdx/Math.hpp"

#include <algorithm>
#include <cstddef>
#include <utility>

namespace unciv::ui::components::widgets {

ScalingTableWrapper::ScalingTableWrapper(float minScale)
    : minScale_(minScale),
      innerTable_(std::make_shared<gdx::Table>()) {
    setTransform(false);
    innerTable_->setTransform(false);
    innerTable_->setTouchable(gdx::Touchable::childrenOnly);
    gdx::WidgetGroup::addActor(innerTable_);
}

float ScalingTableWrapper::getMinWidth() const {
    return innerTable_->getMinWidth() * innerTable_->getScaleX();
}

float ScalingTableWrapper::getPrefWidth() const {
    return innerTable_->getPrefWidth() * innerTable_->getScaleX();
}

float ScalingTableWrapper::getMaxWidth() const {
    return innerTable_->getPrefWidth();
}

float ScalingTableWrapper::getMinHeight() const {
    return innerTable_->getMinHeight() * innerTable_->getScaleY();
}

float ScalingTableWrapper::getPrefHeight() const {
    return innerTable_->getPrefHeight() * innerTable_->getScaleY();
}

float ScalingTableWrapper::getMaxHeight() const {
    return innerTable_->getPrefHeight();
}

void ScalingTableWrapper::layout() {
    const float sx = innerTable_->getScaleX();
    const float sy = innerTable_->getScaleY();
    const float targetW = (sx != 0.0f) ? (getWidth() / sx) : getWidth();
    const float targetH = (sy != 0.0f) ? (getHeight() / sy) : getHeight();
    innerTable_->setBounds(0.0f, 0.0f, targetW, targetH);
}

std::shared_ptr<gdx::Drawable> ScalingTableWrapper::getBackground() const {
    return innerTable_->getBackground();
}

void ScalingTableWrapper::setBackground(std::shared_ptr<gdx::Drawable> background) {
    innerTable_->setBackground(std::move(background));
}

int ScalingTableWrapper::getColumns() const {
    int maxCols = 0;
    int curCols = 0;
    for (const auto& cell : innerTable_->getCells()) {
        if (!cell) {
            continue;
        }
        curCols += cell->colspan_;
        if (cell->endRow_) {
            maxCols = std::max(maxCols, curCols);
            curCols = 0;
        }
    }
    return std::max(maxCols, curCols);
}

int ScalingTableWrapper::getRows() const {
    const auto& cells = innerTable_->getCells();
    if (cells.empty()) {
        return 0;
    }
    int rowCount = 1;
    for (std::size_t i = 0; i + 1 < cells.size(); ++i) {
        if (cells[i] && cells[i]->endRow_) {
            ++rowCount;
        }
    }
    return rowCount;
}

gdx::Cell& ScalingTableWrapper::defaults() {
    return innerTable_->defaults();
}

gdx::Cell& ScalingTableWrapper::add(std::shared_ptr<gdx::Actor> actor) {
    return innerTable_->add(std::move(actor));
}

gdx::Cell& ScalingTableWrapper::add() {
    // An explicit empty actor disambiguates `Table::add(shared_ptr<Actor>)` from
    // `Table::add(const std::string&)`, both of which accept `nullptr`.
    return innerTable_->add(std::shared_ptr<gdx::Actor>{});
}

gdx::Table& ScalingTableWrapper::row() {
    return innerTable_->row();
}

void ScalingTableWrapper::resetScale() {
    innerTable_->setScale(1.0f);
    innerTable_->setTransform(false);
}

void ScalingTableWrapper::scaleToWidth(float maxWidth) {
    const float prefW = innerTable_->getPrefWidth();
    if (prefW <= 0.0f) {
        return;
    }
    const float scale = gdx::MathUtils::clamp(maxWidth / prefW, minScale_, 1.0f);
    if (scale >= 1.0f) {
        return;
    }
    setScale(scale);
}

void ScalingTableWrapper::scaleToHeight(float maxHeight) {
    const float prefH = innerTable_->getPrefHeight();
    if (prefH <= 0.0f) {
        return;
    }
    const float scale = gdx::MathUtils::clamp(maxHeight / prefH, minScale_, 1.0f);
    if (scale >= 1.0f) {
        return;
    }
    setScale(scale);
}

void ScalingTableWrapper::setScale(float scale) {
    innerTable_->pack();
    innerTable_->setTransform(true);
    innerTable_->setScale(scale);
    innerTable_->invalidate();
    invalidate();
}

} // namespace unciv::ui::components::widgets
