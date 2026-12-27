#pragma once

#include "gdx/Scene2D.hpp"

#include <memory>

namespace unciv::ui::components::widgets {

/**
 * Allows inserting a scaled `Table` into another, such that the outer `Table` sees the
 * correctly scaled inner `Table` dimensions.
 *
 * Delegates the basic `Table` API: `background`, `columns`, `rows`, `add`, `row`, and `defaults`.
 *
 * Mirrors `com.unciv.ui.components.widgets.ScalingTableWrapper` 1:1.
 */
class ScalingTableWrapper : public gdx::WidgetGroup {
public:
    explicit ScalingTableWrapper(float minScale = 0.5f);
    ~ScalingTableWrapper() override = default;

    // WidgetGroup overrides
    float getMinWidth() const override;
    float getPrefWidth() const override;
    virtual float getMaxWidth() const;

    float getMinHeight() const override;
    float getPrefHeight() const override;
    virtual float getMaxHeight() const;

    void layout() override;

    // Table API delegates
    std::shared_ptr<gdx::Drawable> getBackground() const;
    void setBackground(std::shared_ptr<gdx::Drawable> background);

    int getColumns() const;
    int getRows() const;

    gdx::Cell& defaults();
    gdx::Cell& add(std::shared_ptr<gdx::Actor> actor);
    gdx::Cell& add();
    gdx::Table& row();

    /** Resets scale back to 1:1 and disables transform on the inner table. */
    void resetScale();

    /** Scale to fit width in `maxWidth`, bounded between `minScale` and 1:1 (no enlarging). */
    void scaleToWidth(float maxWidth);

    /** Scale to fit height in `maxHeight`, bounded between `minScale` and 1:1 (no enlarging). */
    void scaleToHeight(float maxHeight);

    /** Packs the inner table, enables transform, applies uniform scale, and invalidates layout. */
    virtual void setScale(float scale);

    const std::shared_ptr<gdx::Table>& getInnerTable() const noexcept { return innerTable_; }
    float getMinScale() const noexcept { return minScale_; }

private:
    float minScale_ = 0.5f;
    std::shared_ptr<gdx::Table> innerTable_;
};

} // namespace unciv::ui::components::widgets
