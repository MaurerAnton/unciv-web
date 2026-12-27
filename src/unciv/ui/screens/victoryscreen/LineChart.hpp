#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/ui/screens/victoryscreen/VictoryScreenCivGroup.hpp"

#include <memory>
#include <optional>
#include <vector>

namespace unciv::ui::screens::victoryscreen {

/**
 * A single plotted point on a [LineChart].
 *
 * Mirrors `com.unciv.ui.screens.victoryscreen.DataPoint<T>` 1:1.
 */
template <typename T>
struct DataPoint {
    T x{};
    T y{};
    logic::civilization::Civilization* civ = nullptr;

    DataPoint() = default;
    DataPoint(T xVal, T yVal, logic::civilization::Civilization* civPtr)
        : x(std::move(xVal)), y(std::move(yVal)), civ(civPtr) {}
    DataPoint(T xVal, T yVal, logic::civilization::Civilization& civRef)
        : x(std::move(xVal)), y(std::move(yVal)), civ(&civRef) {}
};

/**
 * Inclusive integer range mirroring Kotlin's `IntRange` for chart zoom queries.
 */
struct IntRange {
    int first = 0;
    int last = 0;

    constexpr IntRange() = default;
    constexpr IntRange(int firstVal, int lastVal) : first(firstVal), last(lastVal) {}

    constexpr bool contains(int value) const noexcept {
        return value >= first && value <= last;
    }
    constexpr int getStart() const noexcept { return first; }
    constexpr int getEndInclusive() const noexcept { return last; }
    constexpr bool isEmpty() const noexcept { return first > last; }

    constexpr bool operator==(const IntRange& other) const noexcept {
        return first == other.first && last == other.last;
    }
    constexpr bool operator!=(const IntRange& other) const noexcept {
        return !(*this == other);
    }
};

/**
 * Multi-series line chart widget plotting civilization ranking statistics over turns.
 *
 * Mirrors `com.unciv.ui.screens.victoryscreen.LineChart` 1:1.
 */
class LineChart : public gdx::WidgetGroup {
public:
    explicit LineChart(logic::civilization::Civilization& viewingCiv);

    float getMinWidth() const override;
    float getMinHeight() const override;
    float getPrefWidth() const override;
    float getPrefHeight() const override;

    void validate() override;

    /** Updates plotted data and the highlighted civilization. */
    void update(const std::vector<DataPoint<int>>& newData,
                logic::civilization::Civilization& newSelectedCiv);

    /** Generates axis tick labels for [value] along either the Y or X axis. */
    std::vector<int> generateLabels(const std::vector<DataPoint<int>>& value, bool yAxis) const;

    /** Maps a local X coordinate to the corresponding turn range, or `std::nullopt` when unavailable. */
    std::optional<IntRange> getTurnAt(float x) const;

private:
    static constexpr float kAxisLineWidth = 2.0f;
    static constexpr float kAxisToLabelPadding = 5.0f;
    static constexpr float kChartLineWidth = 3.0f;
    static constexpr float kOrientationLineWidth = 1.0f;
    static constexpr int kMaxLabels = 10;

    const gdx::Label::LabelStyle& getAxisLabelStyle() const;

    void updateLabels(const std::vector<DataPoint<int>>& newData);
    static int getNextNumberDivisibleByPowOfTen(int value);
    static int getPrevNumberDivisibleByPowOfTen(int value);
    void prepareForDraw();
    bool useActualColor(const logic::civilization::Civilization& civ) const;
    gdx::OrderedMap<logic::civilization::Civilization*, DataPoint<int>> getLastTurnDataPoints() const;
    void drawLine(float x1, float y1, float x2, float y2,
                  const gdx::Color& lineColor, float width);
    static std::vector<DataPoint<float>> douglasPeucker(
        const std::vector<DataPoint<float>>& points, float epsilon);
    static float perpendicularDistance(const DataPoint<float>& point,
                                       const DataPoint<float>& start,
                                       const DataPoint<float>& end);

    logic::civilization::Civilization* viewingCiv_ = nullptr;

    gdx::Color axisColor = gdx::Color::WHITE;
    gdx::Color axisLabelColor = axisColor;
    mutable std::optional<gdx::Label::LabelStyle> axisLabelStyle_;
    gdx::Color orientationLineColor = gdx::Color::LIGHT_GRAY;

    std::vector<int> xLabels_;
    std::vector<int> yLabels_;
    std::vector<std::shared_ptr<gdx::Label>> xLabelsAsLabels_;
    std::vector<std::shared_ptr<gdx::Label>> yLabelsAsLabels_;

    std::vector<DataPoint<int>> dataPoints_;
    logic::civilization::Civilization* selectedCiv_ = nullptr;

    float preparedForWidth_ = 0.0f;
    float preparedForHeight_ = 0.0f;
};

} // namespace unciv::ui::screens::victoryscreen
