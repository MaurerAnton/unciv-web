#include "unciv/ui/screens/victoryscreen/LineChart.hpp"

#include "gdx/Math.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/fonts/Fonts.hpp"
#include "unciv/ui/images/ImageGetter.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

namespace unciv::ui::screens::victoryscreen {

LineChart::LineChart(logic::civilization::Civilization& viewingCiv)
    : viewingCiv_(&viewingCiv), selectedCiv_(&viewingCiv) {}

const gdx::Label::LabelStyle& LineChart::getAxisLabelStyle() const {
    if (!axisLabelStyle_.has_value()) {
        gdx::Label::LabelStyle style;
        if (auto font = components::fonts::Fonts::fontPtr()) {
            style.font = std::move(font);
        } else {
            style.font =
                std::make_shared<gdx::BitmapFont>(components::fonts::Fonts::ORIGINAL_FONT_SIZE);
        }
        style.fontColor = axisLabelColor;
        axisLabelStyle_ = std::move(style);
    }
    return *axisLabelStyle_;
}

float LineChart::getMinWidth() const {
    return static_cast<float>(kMaxLabels) * (21.0f + kAxisToLabelPadding);
}

float LineChart::getMinHeight() const {
    return static_cast<float>(kMaxLabels) * (18.0f + kAxisToLabelPadding);
}

float LineChart::getPrefWidth() const {
    return hasChildren() ? getWidth() : getMinWidth();
}

float LineChart::getPrefHeight() const {
    return hasChildren() ? getHeight() : getMinHeight();
}

void LineChart::validate() {
    if (preparedForWidth_ != getWidth() || preparedForHeight_ != getHeight()) {
        prepareForDraw();
    }
    gdx::WidgetGroup::validate();
}

void LineChart::update(const std::vector<DataPoint<int>>& newData,
                       logic::civilization::Civilization& newSelectedCiv) {
    selectedCiv_ = &newSelectedCiv;

    dataPoints_ = newData;
    updateLabels(dataPoints_);
    preparedForWidth_ = 0.0f;
    invalidate();
}

void LineChart::updateLabels(const std::vector<DataPoint<int>>& newData) {
    xLabels_ = generateLabels(newData, false);
    yLabels_ = generateLabels(newData, true);

    const gdx::Label::LabelStyle& style = getAxisLabelStyle();
    xLabelsAsLabels_.clear();
    xLabelsAsLabels_.reserve(xLabels_.size());
    for (int value : xLabels_) {
        xLabelsAsLabels_.push_back(
            std::make_shared<gdx::Label>(models::translations::tr(value), style));
    }
    yLabelsAsLabels_.clear();
    yLabelsAsLabels_.reserve(yLabels_.size());
    for (int value : yLabels_) {
        yLabelsAsLabels_.push_back(
            std::make_shared<gdx::Label>(models::translations::tr(value), style));
    }
}

std::vector<int> LineChart::generateLabels(const std::vector<DataPoint<int>>& value,
                                           bool yAxis) const {
    if (value.empty()) {
        return {0};
    }

    int minVal = yAxis ? value.front().y : value.front().x;
    int maxVal = minVal;
    for (const auto& point : value) {
        const int v = yAxis ? point.y : point.x;
        if (v < minVal) minVal = v;
        if (v > maxVal) maxVal = v;
    }

    const int minLabelValue = getPrevNumberDivisibleByPowOfTen(minVal);
    const int maxLabelValue = getNextNumberDivisibleByPowOfTen(maxVal);
    int stepSizePositive = static_cast<int>(
        std::ceil(static_cast<float>(maxLabelValue) / static_cast<float>(kMaxLabels)));

    if (minLabelValue < 0) {
        int stepSizeNegative = static_cast<int>(
            std::ceil(-static_cast<float>(minLabelValue) / static_cast<float>(kMaxLabels)));
        const int maxStep = std::max(stepSizePositive, stepSizeNegative);
        const int stepCountNegative = static_cast<int>(
            std::floor(static_cast<double>(minLabelValue) / static_cast<double>(maxStep)));
        stepSizeNegative =
            (std::abs(stepCountNegative) < 2) ? std::abs(minLabelValue) : maxStep;
        const int stepCountPositive = static_cast<int>(
            std::ceil(static_cast<double>(maxLabelValue) / static_cast<double>(maxStep)));
        stepSizePositive =
            (std::abs(stepCountPositive) < 2) ? std::abs(maxLabelValue) : maxStep;

        std::vector<int> result;
        for (int i = stepCountNegative; i < 0; ++i) {
            result.push_back(i * stepSizeNegative);
        }
        if (maxLabelValue != 0) {
            for (int i = 0; i < stepCountPositive + 1; ++i) {
                result.push_back(i * stepSizePositive);
            }
        } else {
            result.push_back(0);
        }
        return result;
    }

    if (maxLabelValue != 0) {
        std::vector<int> result;
        result.reserve(static_cast<std::size_t>(kMaxLabels + 1));
        if (minLabelValue < stepSizePositive) {
            for (int i = 0; i < kMaxLabels + 1; ++i) {
                result.push_back(i * stepSizePositive);
            }
        } else {
            stepSizePositive = static_cast<int>(std::ceil(
                static_cast<float>(maxLabelValue - minLabelValue) /
                static_cast<float>(kMaxLabels)));
            for (int i = 0; i < kMaxLabels + 1; ++i) {
                result.push_back(minLabelValue + i * stepSizePositive);
            }
        }
        return result;
    }

    return {0, 1};
}

int LineChart::getNextNumberDivisibleByPowOfTen(int value) {
    if (value == 0) {
        return 0;
    }
    const int numberOfDigits = gdx::MathUtils::clamp(
        static_cast<int>(std::ceil(std::log10(std::abs(static_cast<double>(value))))), 2, 3);
    const double oneWithZeros = std::pow(10.0, numberOfDigits - 1);
    return static_cast<int>(
        std::ceil(static_cast<double>(value) / oneWithZeros) * oneWithZeros);
}

int LineChart::getPrevNumberDivisibleByPowOfTen(int value) {
    if (value == 0) {
        return 0;
    }
    const int numberOfDigits = gdx::MathUtils::clamp(
        static_cast<int>(std::ceil(std::log10(std::abs(static_cast<double>(value))))), 2, 3);
    const double oneWithZeros = std::pow(10.0, numberOfDigits - 1);
    return static_cast<int>(
        std::floor(static_cast<double>(value) / oneWithZeros) * oneWithZeros);
}

void LineChart::prepareForDraw() {
    clearChildren();

    if (xLabels_.empty() || yLabels_.empty()) {
        return;
    }

    const auto lastTurnDataPoints = getLastTurnDataPoints();

    const float labelHeight = yLabelsAsLabels_.front()->getHeight();
    float widestYLabelWidth = 0.0f;
    for (const auto& label : yLabelsAsLabels_) {
        widestYLabelWidth = std::max(widestYLabelWidth, label->getWidth());
    }

    const float yAxisLabelMaxY = getHeight() - labelHeight;
    const float xAxisLabelsHeight = labelHeight;
    const float zeroYAxisLabelHeight = labelHeight;
    const float yAxisLabelMinY =
        xAxisLabelsHeight + kAxisToLabelPadding + kAxisLineWidth / 2.0f -
        zeroYAxisLabelHeight / 2.0f;
    const float yAxisLabelYRange = yAxisLabelMaxY - yAxisLabelMinY;

    float yAxisLowestOrientationLinePosition = 0.0f;
    float zeroAxisYPosition = 0.0f;
    const float yLabelStepDenom =
        yLabels_.size() > 1 ? static_cast<float>(yLabels_.size() - 1) : 1.0f;
    for (std::size_t index = 0; index < yLabels_.size(); ++index) {
        const int value = yLabels_[index];
        auto& label = yLabelsAsLabels_[index];
        const float yPos =
            yAxisLabelMinY + static_cast<float>(index) * (yAxisLabelYRange / yLabelStepDenom);
        label->setPosition((widestYLabelWidth - label->getWidth()) / 2.0f, yPos);
        addActor(label);

        const bool zeroIndex = (value == 0);
        const float labelAdjustedYPos = yPos + labelHeight / 2.0f;
        drawLine(widestYLabelWidth + kAxisToLabelPadding + kAxisLineWidth,
                 labelAdjustedYPos,
                 getWidth(),
                 labelAdjustedYPos,
                 zeroIndex ? axisColor : orientationLineColor,
                 zeroIndex ? kAxisLineWidth : kOrientationLineWidth);
        if (value <= 0) {
            if (zeroIndex) {
                zeroAxisYPosition = labelAdjustedYPos;
            }
            yAxisLowestOrientationLinePosition =
                std::min(yAxisLowestOrientationLinePosition, labelAdjustedYPos);
        }
    }

    const float lastXAxisLabelWidth = xLabelsAsLabels_.back()->getWidth();
    const float xAxisLabelMinX =
        widestYLabelWidth + kAxisToLabelPadding + kAxisLineWidth / 2.0f;
    const float xAxisLabelMaxX = getWidth() - lastXAxisLabelWidth / 2.0f;
    const float xAxisLabelXRange = xAxisLabelMaxX - xAxisLabelMinX;
    const float xLabelStepDenom =
        xLabels_.size() > 1 ? static_cast<float>(xLabels_.size() - 1) : 1.0f;
    for (std::size_t index = 0; index < xLabelsAsLabels_.size(); ++index) {
        auto& label = xLabelsAsLabels_[index];
        const float xPos =
            xAxisLabelMinX + static_cast<float>(index) * (xAxisLabelXRange / xLabelStepDenom);
        label->setPosition(xPos - label->getWidth() / 2.0f, 0.0f);
        addActor(label);

        drawLine(xPos,
                 labelHeight + kAxisToLabelPadding + kAxisLineWidth,
                 xPos,
                 getHeight(),
                 index > 0 ? orientationLineColor : axisColor,
                 index > 0 ? kOrientationLineWidth : kAxisLineWidth);
    }

    const float linesMinX = widestYLabelWidth + kAxisToLabelPadding + kAxisLineWidth;
    const float linesMaxX = getWidth() - lastXAxisLabelWidth / 2.0f;
    const float linesMinY =
        yAxisLowestOrientationLinePosition + labelHeight + kAxisToLabelPadding + kAxisLineWidth;
    const float linesMaxY = getHeight() - labelHeight / 2.0f;
    const int minXLabel = *std::min_element(xLabels_.begin(), xLabels_.end());
    const int maxXLabel = *std::max_element(xLabels_.begin(), xLabels_.end());
    const int minYLabel = *std::min_element(yLabels_.begin(), yLabels_.end());
    const int maxYLabel = *std::max_element(yLabels_.begin(), yLabels_.end());
    const float scaleX =
        (maxXLabel == minXLabel)
            ? 0.0f
            : (linesMaxX - linesMinX) / static_cast<float>(maxXLabel - minXLabel);
    const float scaleY =
        (maxYLabel == minYLabel)
            ? 0.0f
            : (linesMaxY - linesMinY) / static_cast<float>(maxYLabel - minYLabel);
    const float negativeOrientationLineYPosition = yAxisLabelMinY + labelHeight / 2.0f;
    const float negativeScaleY =
        (negativeOrientationLineYPosition - zeroAxisYPosition) /
        static_cast<float>(minYLabel < 0 ? minYLabel : 1);

    std::vector<DataPoint<int>> sortedPoints = dataPoints_;
    std::stable_sort(sortedPoints.begin(), sortedPoints.end(),
                     [](const DataPoint<int>& a, const DataPoint<int>& b) {
                         return a.x < b.x;
                     });

    gdx::OrderedMap<logic::civilization::Civilization*,
                    std::vector<DataPoint<int>>>
        pointsByCiv;
    for (const auto& point : sortedPoints) {
        pointsByCiv[point.civ].push_back(point);
    }

    std::vector<logic::civilization::Civilization*> civIterationOrder = pointsByCiv.keys();
    std::stable_sort(civIterationOrder.begin(), civIterationOrder.end(),
                     [&lastTurnDataPoints](
                         logic::civilization::Civilization* a,
                         logic::civilization::Civilization* b) {
                         const auto* pa = lastTurnDataPoints.getPtr(a);
                         const auto* pb = lastTurnDataPoints.getPtr(b);
                         const int ya = pa ? pa->y : 0;
                         const int yb = pb ? pb->y : 0;
                         return ya < yb;
                     });
    {
        auto it = std::find(civIterationOrder.begin(), civIterationOrder.end(), selectedCiv_);
        if (it != civIterationOrder.end()) {
            civIterationOrder.erase(it);
            civIterationOrder.push_back(selectedCiv_);
        }
    }

    for (auto* civ : civIterationOrder) {
        const auto& points = pointsByCiv.at(civ);
        std::vector<DataPoint<float>> scaledPoints;
        scaledPoints.reserve(points.size());
        for (const auto& point : points) {
            const float y = (point.y >= 0)
                ? linesMinY + (static_cast<float>(point.y) - static_cast<float>(minYLabel)) * scaleY
                : zeroAxisYPosition + static_cast<float>(point.y) * negativeScaleY;
            const float x = linesMinX +
                (static_cast<float>(point.x) - static_cast<float>(minXLabel)) * scaleX;
            scaledPoints.emplace_back(x, y, point.civ);
        }

        const auto simplifiedScaledPoints = douglasPeucker(scaledPoints, 1.0f);
        if (civ == selectedCiv_) {
            const gdx::Color selectedCivBackgroundColor =
                useActualColor(*civ) ? civ->nation().getInnerColor().cpy() : gdx::Color::LIGHT_GRAY;
            for (std::size_t i = 1; i < simplifiedScaledPoints.size(); ++i) {
                const auto& a = simplifiedScaledPoints[i - 1];
                const auto& b = simplifiedScaledPoints[i];
                drawLine(a.x, a.y, b.x, b.y, selectedCivBackgroundColor, kChartLineWidth * 3.0f);
            }
        }
        const gdx::Color civLineColor =
            useActualColor(*civ) ? civ->nation().getOuterColor().cpy() : gdx::Color::DARK_GRAY;
        for (std::size_t i = 1; i < simplifiedScaledPoints.size(); ++i) {
            const auto& a = simplifiedScaledPoints[i - 1];
            const auto& b = simplifiedScaledPoints[i];
            drawLine(a.x, a.y, b.x, b.y, civLineColor, kChartLineWidth);

            if (i == simplifiedScaledPoints.size() - 1 &&
                selectedCiv_ == civ &&
                lastTurnDataPoints.contains(selectedCiv_)) {
                auto selectedCivIcon =
                    VictoryScreenCivGroup::getCivImageAndColors(
                        *selectedCiv_, *viewingCiv_, DefeatedPlayerStyle::REGULAR)
                        .image;
                if (selectedCivIcon) {
                    selectedCivIcon->setPosition(b.x, b.y, gdx::Align::center);
                    selectedCivIcon->setSize(33.0f, 33.0f);
                    addActor(selectedCivIcon);
                }
            }
        }
    }

    preparedForWidth_ = getWidth();
    preparedForHeight_ = getHeight();
}

bool LineChart::useActualColor(
    const logic::civilization::Civilization& civ) const {
    return viewingCiv_->isSpectator ||
           viewingCiv_->isDefeated() ||
           viewingCiv_->victoryManager.hasWon() ||
           viewingCiv_ == &civ ||
           viewingCiv_->knows(civ) ||
           civ.isDefeated();
}

gdx::OrderedMap<logic::civilization::Civilization*, DataPoint<int>>
LineChart::getLastTurnDataPoints() const {
    gdx::OrderedMap<logic::civilization::Civilization*, DataPoint<int>> lastDataPoints;
    for (const auto& dataPoint : dataPoints_) {
        if (dataPoint.civ == nullptr) {
            continue;
        }
        const DataPoint<int>* existing = lastDataPoints.getPtr(dataPoint.civ);
        if (existing == nullptr || existing->x < dataPoint.x) {
            lastDataPoints.insertOrAssign(dataPoint.civ, dataPoint);
        }
    }
    return lastDataPoints;
}

void LineChart::drawLine(float x1, float y1, float x2, float y2,
                         const gdx::Color& lineColor, float width) {
    auto line = images::ImageGetter::getLine(x1, y1, x2, y2, width);
    line->setColor(lineColor);
    addActor(line);

    auto edgeRounding = images::ImageGetter::getCircle(lineColor, width);
    edgeRounding->setPosition(x1 - width / 2.0f, y1 - width / 2.0f);
    addActor(edgeRounding);
}

std::vector<DataPoint<float>> LineChart::douglasPeucker(
    const std::vector<DataPoint<float>>& points, float epsilon) {
    if (points.size() < 3) {
        return points;
    }

    std::vector<float> dMax(points.size(), 0.0f);
    std::size_t index = 0;
    float maxDistance = 0.0f;

    for (std::size_t i = 1; i < points.size() - 1; ++i) {
        const float distance = perpendicularDistance(points[i], points.front(), points.back());
        dMax[i] = distance;

        if (distance > maxDistance) {
            index = i;
            maxDistance = distance;
        }
    }

    std::vector<DataPoint<float>> resultList;
    if (maxDistance > epsilon) {
        std::vector<DataPoint<float>> sub1(
            points.begin(), points.begin() + static_cast<std::ptrdiff_t>(index + 1));
        std::vector<DataPoint<float>> sub2(
            points.begin() + static_cast<std::ptrdiff_t>(index), points.end());
        const auto recursiveList1 = douglasPeucker(sub1, epsilon);
        const auto recursiveList2 = douglasPeucker(sub2, epsilon);

        if (recursiveList1.size() > 1) {
            resultList.insert(resultList.end(), recursiveList1.begin(), recursiveList1.end() - 1);
        }
        resultList.insert(resultList.end(), recursiveList2.begin(), recursiveList2.end());
    } else {
        resultList.push_back(points.front());
        resultList.push_back(points.back());
    }

    return resultList;
}

float LineChart::perpendicularDistance(const DataPoint<float>& point,
                                       const DataPoint<float>& start,
                                       const DataPoint<float>& end) {
    const float x = point.x;
    const float y = point.y;
    const float x1 = start.x;
    const float y1 = start.y;
    const float x2 = end.x;
    const float y2 = end.y;

    const float a = x - x1;
    const float b = y - y1;
    const float c = x2 - x1;
    const float d = y2 - y1;

    const float dot = a * c + b * d;
    const float lenSq = c * c + d * d;
    const float param = (lenSq == 0.0f) ? 0.0f : dot / lenSq;

    const float xx = (param < 0.0f) ? x1 : (param > 1.0f ? x2 : x1 + param * c);
    const float yy = (param < 0.0f) ? y1 : (param > 1.0f ? y2 : y1 + param * d);

    const float dx = x - xx;
    const float dy = y - yy;

    return static_cast<float>(std::sqrt(static_cast<double>(dx * dx + dy * dy)));
}

std::optional<IntRange> LineChart::getTurnAt(float x) const {
    if (xLabels_.empty() || xLabelsAsLabels_.empty() || yLabelsAsLabels_.empty()) {
        return std::nullopt;
    }
    float widestYLabelWidth = 0.0f;
    for (const auto& label : yLabelsAsLabels_) {
        widestYLabelWidth = std::max(widestYLabelWidth, label->getWidth());
    }
    const float linesMinX = widestYLabelWidth + kAxisToLabelPadding + kAxisLineWidth;
    const float linesMaxX = getWidth() - xLabelsAsLabels_.back()->getWidth() / 2.0f;
    if (linesMinX == linesMaxX) {
        return IntRange{xLabels_.front(), xLabels_.back()};
    }
    const float ratio = (x - linesMinX) / (linesMaxX - linesMinX);
    const int turn = std::max(
        1,
        static_cast<int>(gdx::MathUtils::lerp(
            static_cast<float>(xLabels_.front()),
            static_cast<float>(xLabels_.back()),
            ratio)));
    return IntRange{
        getPrevNumberDivisibleByPowOfTen(turn - 1),
        getNextNumberDivisibleByPowOfTen(turn + 1)};
}

} // namespace unciv::ui::screens::victoryscreen
