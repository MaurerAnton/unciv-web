#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <mutex>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace unciv::ui::components::extensions {

namespace {

constexpr float kDefaultOriginalFontSize = 100.0f;

std::mutex& hooksMutex() {
    static std::mutex mtx;
    return mtx;
}

Scene2dExtensionsHooks& hooksSlot() {
    static Scene2dExtensionsHooks hooks;
    return hooks;
}

Scene2dExtensionsHooks currentHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    return hooksSlot();
}

// Tracks pre-disable styles per Button pointer (mirrors RestorableTextButtonStyle).
struct SavedButtonStyle {
    gdx::Button::ButtonStyle restoreStyle;
    bool hasTextButtonStyle = false;
    gdx::TextButton::TextButtonStyle restoreTextStyle;
};

std::mutex& buttonStyleMutex() {
    static std::mutex mtx;
    return mtx;
}

std::unordered_map<const gdx::Button*, SavedButtonStyle>& savedButtonStyles() {
    static std::unordered_map<const gdx::Button*, SavedButtonStyle> map;
    return map;
}

float originalFontSize() {
    const auto hooks = currentHooks();
    if (hooks.getOriginalFontSize) {
        const float v = hooks.getOriginalFontSize();
        if (v > 0.0f) return v;
    }
    return kDefaultOriginalFontSize;
}

std::shared_ptr<gdx::Image> fetchImage(const std::string& fileName) {
    const auto hooks = currentHooks();
    if (hooks.getImage) {
        auto img = hooks.getImage(fileName);
        if (img) return img;
    }
    auto fallback = std::make_shared<gdx::Image>(
        std::make_shared<gdx::ColorDrawable>(gdx::Color::WHITE));
    fallback->setName(fileName);
    return fallback;
}

std::shared_ptr<gdx::Image> fetchDot(const gdx::Color& color) {
    const auto hooks = currentHooks();
    if (hooks.getDot) {
        auto img = hooks.getDot(color);
        if (img) return img;
    }
    auto img = std::make_shared<gdx::Image>(
        std::make_shared<gdx::ColorDrawable>(gdx::Color::WHITE));
    img->setColor(color);
    return img;
}

gdx::Color defaultSkinColor() {
    const auto hooks = currentHooks();
    if (hooks.getSkin) {
        if (auto* skin = hooks.getSkin()) {
            return skin->getColor("color");
        }
    }
    return colorFromHex(0x334d80);
}

std::shared_ptr<gdx::Image> getSeparatorImage(const gdx::Color& color) {
    const gdx::Color effectiveColor = (color.a != 0.0f) ? color : defaultSkinColor();
    const auto hooks = currentHooks();
    if (hooks.getWhiteDotDrawable) {
        if (auto whiteDot = hooks.getWhiteDotDrawable()) {
            return std::make_shared<gdx::Image>(whiteDot->tint(effectiveColor));
        }
    }
    return std::make_shared<gdx::Image>(std::make_shared<gdx::ColorDrawable>(effectiveColor));
}

// Compute number of columns in a Table (equivalent to LibGDX Table.getColumns()).
int tableColumnCount(const gdx::Table& table) {
    int maxCols = 0;
    int curCols = 0;
    for (const auto& cell : table.getCells()) {
        if (!cell) continue;
        curCols += std::max(1, cell->colspan_);
        if (cell->endRow_) {
            maxCols = std::max(maxCols, curCols);
            curCols = 0;
        }
    }
    return std::max(maxCols, curCols);
}

int tableRowCount(const gdx::Table& table) {
    const auto& cells = table.getCells();
    if (cells.empty()) return 0;
    int rows = 1;
    for (std::size_t i = 0; i + 1 < cells.size(); ++i) {
        if (cells[i] && cells[i]->endRow_) {
            ++rows;
        }
    }
    return rows;
}

// Compute width of each column across all rows (mirrors LibGDX Table.getColumnWidth(col)).
std::vector<float> computeTableColumnWidths(const gdx::Table& table) {
    const int numCols = tableColumnCount(table);
    std::vector<float> colWidths(static_cast<std::size_t>(numCols), 0.0f);
    int col = 0;
    for (const auto& cell : table.getCells()) {
        if (!cell) continue;
        const int span = std::max(1, cell->colspan_);
        float cellW = cell->width_.value_or(cell->actor ? cell->actor->getPrefWidth() : 0.0f);
        if (cell->minWidth_) cellW = std::max(cellW, *cell->minWidth_);
        if (cell->maxWidth_) cellW = std::min(cellW, *cell->maxWidth_);
        const float totalW = cellW + cell->padLeft_ + cell->padRight_;
        if (span == 1 && col < numCols) {
            colWidths[static_cast<std::size_t>(col)] =
                std::max(colWidths[static_cast<std::size_t>(col)], totalW);
        }
        col += span;
        if (cell->endRow_) {
            col = 0;
        }
    }
    return colWidths;
}

// Decode next UTF-8 codepoint starting at index `pos`, advancing `pos`.
char32_t nextUtf8CodePoint(std::string_view text, std::size_t& pos) {
    const unsigned char b0 = static_cast<unsigned char>(text[pos]);
    if (b0 < 0x80u) {
        ++pos;
        return static_cast<char32_t>(b0);
    }
    if ((b0 & 0xE0u) == 0xC0u && pos + 1 < text.size()) {
        const char32_t cp = ((static_cast<char32_t>(b0 & 0x1Fu) << 6) |
                             static_cast<char32_t>(static_cast<unsigned char>(text[pos + 1]) & 0x3Fu));
        pos += 2;
        return cp;
    }
    if ((b0 & 0xF0u) == 0xE0u && pos + 2 < text.size()) {
        const char32_t cp =
            ((static_cast<char32_t>(b0 & 0x0Fu) << 12) |
             (static_cast<char32_t>(static_cast<unsigned char>(text[pos + 1]) & 0x3Fu) << 6) |
             static_cast<char32_t>(static_cast<unsigned char>(text[pos + 2]) & 0x3Fu));
        pos += 3;
        return cp;
    }
    if ((b0 & 0xF8u) == 0xF0u && pos + 3 < text.size()) {
        const char32_t cp =
            ((static_cast<char32_t>(b0 & 0x07u) << 18) |
             (static_cast<char32_t>(static_cast<unsigned char>(text[pos + 1]) & 0x3Fu) << 12) |
             (static_cast<char32_t>(static_cast<unsigned char>(text[pos + 2]) & 0x3Fu) << 6) |
             static_cast<char32_t>(static_cast<unsigned char>(text[pos + 3]) & 0x3Fu));
        pos += 4;
        return cp;
    }
    ++pos;
    return static_cast<char32_t>(b0);
}

void collectAllChildrenDepthFirst(const gdx::Group& group, std::vector<gdx::Actor*>& out) {
    for (const auto& child : group.getChildren()) {
        if (!child) continue;
        if (auto* subGroup = dynamic_cast<gdx::Group*>(child.get())) {
            collectAllChildrenDepthFirst(*subGroup, out);
        }
        out.push_back(child.get());
    }
}

double relativeChannelLuminance(float channel) {
    if (channel < 0.03928f) {
        return static_cast<double>(channel) / 12.92;
    }
    return std::pow((static_cast<double>(channel) + 0.055) / 1.055, 2.4);
}

} // namespace

void setScene2dExtensionsHooks(Scene2dExtensionsHooks hooks) {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = std::move(hooks);
}

Scene2dExtensionsHooks getScene2dExtensionsHooks() {
    return currentHooks();
}

void resetScene2dExtensionsHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = Scene2dExtensionsHooks{};
}

gdx::Color charcoalColor() {
    return gdx::Color(kCharcoalRgba);
}

PixmapTextureData::PixmapTextureData(gdx::Pixmap pixmap) : pixmap_(std::move(pixmap)) {}

FileTextureData::FileTextureData(gdx::Pixmap pixmap, bool initiallyPrepared)
    : pixmap_(std::move(pixmap)), prepared_(initiallyPrepared) {}

void disable(gdx::Button& button) {
    button.setTouchable(gdx::Touchable::disabled);
    button.setDisabled(true);

    std::lock_guard<std::mutex> lock(buttonStyleMutex());
    auto& styles = savedButtonStyles();
    if (styles.find(&button) != styles.end()) {
        return;
    }
    SavedButtonStyle saved;
    saved.restoreStyle = button.getStyle();
    styles.emplace(&button, saved);

    const auto hooks = currentHooks();
    if (hooks.getDisabledTextButtonStyle) {
        gdx::TextButton::TextButtonStyle disabledStyle = hooks.getDisabledTextButtonStyle();
        button.getStyle() = static_cast<const gdx::Button::ButtonStyle&>(disabledStyle);
        if (auto* tb = dynamic_cast<gdx::TextButton*>(&button)) {
            if (auto lbl = tb->getLabel()) {
                setFontColor(*lbl, disabledStyle.disabledFontColor);
            }
        }
    } else if (button.getStyle().disabled) {
        button.getStyle().up = button.getStyle().disabled;
    }
}

void enable(gdx::Button& button) {
    button.setTouchable(gdx::Touchable::enabled);
    {
        std::lock_guard<std::mutex> lock(buttonStyleMutex());
        auto& styles = savedButtonStyles();
        auto it = styles.find(&button);
        if (it != styles.end()) {
            button.getStyle() = it->second.restoreStyle;
            styles.erase(it);
        }
    }
    button.setDisabled(false);
}

bool isEnabled(const gdx::Button& button) {
    return button.getTouchable() == gdx::Touchable::enabled;
}

void setEnabled(gdx::Button& button, bool enabled) {
    if (enabled) enable(button);
    else disable(button);
}

gdx::Color colorFromHex(int hexColor) {
    constexpr int colorSize = 16 * 16;
    const int r = hexColor / (colorSize * colorSize);
    const int g = (hexColor / colorSize) % colorSize;
    const int b = hexColor % colorSize;
    return colorFromRGB(r, g, b);
}

gdx::Color colorFromRGB(int r, int g, int b) {
    return gdx::Color(static_cast<float>(r) / 255.0f,
                      static_cast<float>(g) / 255.0f,
                      static_cast<float>(b) / 255.0f,
                      1.0f);
}

gdx::Color colorFromRGB(const std::vector<int>& rgb) {
    if (rgb.size() < 3) {
        throw std::out_of_range("colorFromRGB requires at least 3 elements");
    }
    return colorFromRGB(rgb[0], rgb[1], rgb[2]);
}

gdx::Color darken(const gdx::Color& color, float t) {
    gdx::Color copy(color);
    copy.lerp(gdx::Color::BLACK, t);
    return copy;
}

gdx::Color brighten(const gdx::Color& color, float t) {
    gdx::Color copy(color);
    const float lightness = std::max({copy.r, copy.g, copy.b});
    if (lightness == 0.0f) {
        return copy;
    }
    const float targetRatio = (lightness + t * (1.0f - lightness)) / lightness;
    copy.mul(targetRatio);
    return copy;
}

gdx::Color coerceLightnessAtLeast(const gdx::Color& color, float minLightness) {
    const float lightness = std::max({color.r, color.g, color.b});
    if (lightness < minLightness && lightness > 0.0f) {
        return color.cpy().mul(minLightness / lightness);
    }
    return color;
}

double getRelativeLuminance(const gdx::Color& color) {
    const double r = relativeChannelLuminance(color.r);
    const double g = relativeChannelLuminance(color.g);
    const double b = relativeChannelLuminance(color.b);
    return 0.2126 * r + 0.7152 * g + 0.0722 * b;
}

double getContrastRatio(const gdx::Color& color1, const gdx::Color& color2) {
    const double innerColorLuminance = getRelativeLuminance(color1);
    const double outerColorLuminance = getRelativeLuminance(color2);
    if (innerColorLuminance > outerColorLuminance) {
        return (innerColorLuminance + 0.05) / (outerColorLuminance + 0.05);
    }
    return (outerColorLuminance + 0.05) / (innerColorLuminance + 0.05);
}

void centerX(gdx::Actor& actor, const gdx::Actor& parent) {
    actor.setX(parent.getWidth() / 2.0f - actor.getWidth() / 2.0f);
}

void centerY(gdx::Actor& actor, const gdx::Actor& parent) {
    actor.setY(parent.getHeight() / 2.0f - actor.getHeight() / 2.0f);
}

void center(gdx::Actor& actor, const gdx::Actor& parent) {
    centerX(actor, parent);
    centerY(actor, parent);
}

void centerX(gdx::Actor& actor, const gdx::Stage& parent) {
    actor.setX(parent.getWidth() / 2.0f - actor.getWidth() / 2.0f);
}

void centerY(gdx::Actor& actor, const gdx::Stage& parent) {
    actor.setY(parent.getHeight() / 2.0f - actor.getHeight() / 2.0f);
}

void center(gdx::Actor& actor, const gdx::Stage& parent) {
    centerX(actor, parent);
    centerY(actor, parent);
}

std::shared_ptr<gdx::Group> surroundWithCircle(std::shared_ptr<gdx::Actor> actor,
                                               float size,
                                               bool resizeActor,
                                               const gdx::Color& color,
                                               const std::string& circleImageLocation) {
    const auto hooks = currentHooks();
    if (hooks.createIconCircleGroup) {
        auto result = hooks.createIconCircleGroup(
            size, actor, resizeActor, color, circleImageLocation);
        if (result) return result;
    }

    auto group = std::make_shared<gdx::Group>();
    group->setTransform(false);
    group->setSize(size, size);

    auto circle = fetchImage(circleImageLocation);
    circle->setName("circle");
    circle->setSize(size, size);
    circle->setColor(color);
    group->addActor(circle);

    if (actor) {
        if (resizeActor) {
            actor->setSize(size * 0.75f, size * 0.75f);
        }
        center(*actor, *group);
        actor->setOrigin(gdx::Align::center);
        group->addActor(std::move(actor));
    }
    return group;
}

std::shared_ptr<gdx::Group> surroundWithThinCircle(std::shared_ptr<gdx::Actor> actor,
                                                   const gdx::Color& color) {
    const float w = actor ? actor->getWidth() : 0.0f;
    return surroundWithCircle(std::move(actor), w + 2.0f, false, color);
}

std::shared_ptr<gdx::Table> addBorder(std::shared_ptr<gdx::Actor> actor,
                                      float size,
                                      const gdx::Color& color,
                                      bool expandCell) {
    auto table = std::make_shared<gdx::Table>();
    table->pad(size);
    const auto hooks = currentHooks();
    std::shared_ptr<gdx::Drawable> borderBg;
    if (hooks.getSkinStrings) {
        if (auto* skinStrings = hooks.getSkinStrings()) {
            borderBg = skinStrings->getUiBackground("General/Border", std::nullopt, color);
        }
    }
    if (!borderBg) {
        borderBg = std::make_shared<gdx::ColorDrawable>(color);
    }
    table->setBackground(std::move(borderBg));
    gdx::Cell& cell = table->add(std::move(actor));
    if (expandCell) {
        cell.expand();
    }
    cell.fill();
    table->pack();
    return table;
}

gdx::Actor* getAscendant(const gdx::Actor& actor,
                         const std::function<bool(const gdx::Actor&)>& predicate) {
    if (!predicate) return nullptr;
    gdx::Group* curParent = actor.getParent();
    while (curParent != nullptr) {
        if (predicate(*curParent)) {
            return curParent;
        }
        curParent = curParent->getParent();
    }
    return nullptr;
}

gdx::Rectangle stageBoundingBox(const gdx::Actor& actor) {
    const gdx::Vector2 bottomLeft = actor.localToStageCoordinates(gdx::Vector2::Zero.cpy());
    const gdx::Vector2 topRight =
        actor.localToStageCoordinates(gdx::Vector2(actor.getWidth(), actor.getHeight()));
    return gdx::Rectangle(bottomLeft.x,
                          bottomLeft.y,
                          topRight.x - bottomLeft.x,
                          topRight.y - bottomLeft.y);
}

std::optional<gdx::Rectangle> getOverlap(const gdx::Rectangle& rect,
                                         const gdx::Rectangle& other) {
    const float overlapX = (rect.x > other.x) ? rect.x : other.x;

    const float rightX = rect.x + rect.width;
    const float otherRightX = other.x + other.width;
    const float overlapWidth = ((rightX < otherRightX) ? rightX : otherRightX) - overlapX;

    const float overlapY = (rect.y > other.y) ? rect.y : other.y;

    const float topY = rect.y + rect.height;
    const float otherTopY = other.y + other.height;
    const float overlapHeight = ((topY < otherTopY) ? topY : otherTopY) - overlapY;

    if (overlapWidth <= 0.0f || overlapHeight <= 0.0f) {
        return std::nullopt;
    }
    return gdx::Rectangle(overlapX, overlapY, overlapWidth, overlapHeight);
}

gdx::Group& addBorderAllowOpacity(gdx::Group& group, float size, const gdx::Color& color) {
    auto makeTopBottomBorder = [&]() {
        auto border = fetchDot(color);
        border->setWidth(group.getWidth());
        border->setHeight(size);
        return border;
    };
    auto topBorder = makeTopBottomBorder();
    topBorder->setPosition(0.0f, group.getHeight(), gdx::Align::topLeft);
    group.addActor(std::move(topBorder));

    auto bottomBorder = makeTopBottomBorder();
    bottomBorder->setPosition(0.0f, 0.0f, gdx::Align::bottomLeft);
    group.addActor(std::move(bottomBorder));

    auto makeLeftRightBorder = [&]() {
        auto border = fetchDot(color);
        border->setWidth(size);
        border->setHeight(group.getHeight());
        return border;
    };
    auto leftBorder = makeLeftRightBorder();
    leftBorder->setPosition(0.0f, 0.0f, gdx::Align::bottomLeft);
    group.addActor(std::move(leftBorder));

    auto rightBorder = makeLeftRightBorder();
    rightBorder->setPosition(group.getWidth(), 0.0f, gdx::Align::bottomRight);
    group.addActor(std::move(rightBorder));

    return group;
}

gdx::Cell& addSeparator(gdx::Table& table,
                        std::optional<gdx::Color> color,
                        int colSpan,
                        float height) {
    const auto& cells = table.getCells();
    if (!cells.empty() && cells.back() && !cells.back()->endRow_) {
        table.row();
    }
    const gdx::Color resolvedColor = color.value_or(defaultSkinColor());
    auto separator = getSeparatorImage(resolvedColor);
    const int effectiveSpan = (colSpan == 0) ? std::max(1, tableColumnCount(table)) : colSpan;
    gdx::Cell& cell = table.add(std::move(separator))
                          .colspan(effectiveSpan)
                          .height(height)
                          .fillX();
    table.row();
    return cell;
}

gdx::Cell& addSeparatorVertical(gdx::Table& table, const gdx::Color& color, float width) {
    return table.add(getSeparatorImage(color)).width(width).fillY();
}

void setEnabled(gdx::Table& table, bool enabled) {
    table.getColor().a = enabled ? 1.0f : 0.5f;
    table.setTouchable(enabled ? gdx::Touchable::enabled : gdx::Touchable::disabled);
}

gdx::Table& addCell(gdx::Table& table, std::shared_ptr<gdx::Actor> actor) {
    table.add(std::move(actor));
    return table;
}

gdx::Cell& pad(gdx::Cell& cell, float vertical, float horizontal) {
    return cell.pad(vertical, horizontal, vertical, horizontal);
}

void setSize(gdx::Image& image, float size) {
    image.setSize(size, size);
}

void scrollTo(gdx::ScrollPane& scrollPane, const gdx::Actor& actor, bool center) {
    if (!center) {
        scrollPane.scrollTo(actor.getX(), actor.getY(),
                            actor.getWidth(), actor.getHeight(), false, false);
        return;
    }
    scrollPane.scrollTo(actor.getX() + actor.getWidth() / 2.0f,
                        actor.getY() + actor.getHeight() / 2.0f,
                        0.0f, 0.0f, true, true);
}

std::shared_ptr<gdx::TextButton> toTextButton(
    std::string_view text,
    const std::optional<gdx::TextButton::TextButtonStyle>& style,
    bool hideIcons) {
    const std::string translated = models::translations::tr(text, hideIcons);
    if (style.has_value()) {
        return std::make_shared<gdx::TextButton>(translated, *style);
    }
    const auto hooks = currentHooks();
    if (hooks.getDefaultTextButtonStyle) {
        return std::make_shared<gdx::TextButton>(translated, hooks.getDefaultTextButtonStyle());
    }
    return std::make_shared<gdx::TextButton>(translated);
}

std::shared_ptr<gdx::Group> toImageButton(const std::string& imagePath,
                                          float iconSize,
                                          float circleSize,
                                          const gdx::Color& circleColor,
                                          const gdx::Color& overColor) {
    const auto hooks = currentHooks();
    if (hooks.createIconCircleButton) {
        auto btn = hooks.createIconCircleButton(
            imagePath, iconSize, circleSize, circleColor, overColor);
        if (btn) return btn;
    }

    auto icon = fetchImage(imagePath);
    icon->setSize(iconSize, iconSize);
    return surroundWithCircle(std::move(icon), circleSize, false, circleColor);
}

std::shared_ptr<gdx::Group> getCloseButton(float size,
                                           std::optional<float> iconSize,
                                           std::optional<gdx::Color> circleColor,
                                           const gdx::Color& overColor,
                                           std::function<void()> action) {
    const float resolvedIconSize = iconSize.value_or(size - 20.0f);
    gdx::Color resolvedCircleColor = colorFromHex(0x334d80);
    if (circleColor.has_value()) {
        resolvedCircleColor = *circleColor;
    } else {
        const auto hooks = currentHooks();
        if (hooks.getSkinStrings) {
            if (auto* ss = hooks.getSkinStrings()) {
                resolvedCircleColor = ss->skinConfig.baseColor;
            }
        }
    }

    const auto hooks = currentHooks();
    if (hooks.createCloseButton) {
        auto btn = hooks.createCloseButton(
            size, resolvedIconSize, resolvedCircleColor, overColor, std::move(action));
        if (btn) return btn;
    }

    auto btn = toImageButton("OtherIcons/Close", resolvedIconSize, size,
                             resolvedCircleColor, overColor);
    if (action) {
        btn->addListener(std::make_shared<gdx::ClickListener>(std::move(action)));
    }
    return btn;
}

std::shared_ptr<gdx::Group> addRoundCloseButton(gdx::Group& parent, std::function<void()> action) {
    constexpr float size = 30.0f;
    gdx::Color clearCol = gdx::Color::BLACK;
    const auto hooks = currentHooks();
    if (hooks.getClearColor) {
        clearCol = hooks.getClearColor();
    }
    auto closeBtn = getCloseButton(size, size - 15.0f, gdx::Color::CLEAR, gdx::Color::RED,
                                   std::move(action));
    auto innerCircled = surroundWithCircle(std::move(closeBtn), size, false, clearCol);
    auto button = surroundWithCircle(std::move(innerCircled), size + 4.0f, false, gdx::Color::WHITE);
    parent.addActor(button);
    button->setPosition(parent.getWidth() - button->getWidth() * 0.75f,
                        parent.getHeight() - button->getHeight() * 0.75f);
    return button;
}

std::shared_ptr<gdx::Label> toLabel(std::string_view text) {
    const std::string translated = models::translations::tr(text);
    const auto hooks = currentHooks();
    if (hooks.getDefaultLabelStyle) {
        return std::make_shared<gdx::Label>(translated, hooks.getDefaultLabelStyle());
    }
    return std::make_shared<gdx::Label>(translated);
}

std::shared_ptr<gdx::Label> toLabel(int value) {
    return toLabel(models::translations::tr(value));
}

std::shared_ptr<gdx::Label> toLabel(std::string_view text,
                                    const gdx::Color& fontColor,
                                    int fontSize,
                                    int alignment,
                                    bool hideIcons) {
    const auto hooks = currentHooks();
    gdx::Label::LabelStyle labelStyle =
        hooks.getDefaultLabelStyle ? hooks.getDefaultLabelStyle() : gdx::Label::LabelStyle{};

    if (fontColor != gdx::Color::WHITE || fontSize != Constants::defaultFontSize) {
        labelStyle.fontColor = fontColor;
        if (fontSize != Constants::defaultFontSize && hooks.getFontsBitmapFont) {
            if (auto f = hooks.getFontsBitmapFont()) {
                labelStyle.font = std::move(f);
            }
        }
    }

    const std::string translatedText = models::translations::tr(text, hideIcons);
    auto label = std::make_shared<gdx::Label>(translatedText, std::move(labelStyle));
    label->setFontScale(static_cast<float>(fontSize) / originalFontSize());
    label->setAlignment(alignment);
    return label;
}

std::shared_ptr<gdx::CheckBox> toCheckBox(std::string_view text,
                                          bool startsOutChecked,
                                          std::function<void(bool)> changeAction) {
    auto cb = std::make_shared<gdx::CheckBox>(models::translations::tr(text), startsOutChecked);
    if (changeAction) {
        gdx::CheckBox* rawCb = cb.get();
        cb->addListener(std::make_shared<gdx::ChangeListener>(
            [rawCb, fn = std::move(changeAction)]() {
                fn(rawCb->isChecked());
            }));
    }
    if (!cb->getCells().empty() && cb->getCells().front()) {
        cb->getCells().front()->padRight(static_cast<float>(Constants::defaultFontSize) / 2.0f);
    }
    return cb;
}

gdx::Label& setFontColor(gdx::Label& label, const gdx::Color& color) {
    if (color != label.getStyle().fontColor) {
        label.getStyle().fontColor = color;
    }
    return label;
}

gdx::Label& setFontSize(gdx::Label& label, int size) {
    const auto hooks = currentHooks();
    if (hooks.getFontsBitmapFont) {
        if (auto f = hooks.getFontsBitmapFont()) {
            label.getStyle().font = std::move(f);
        }
    }
    label.setFontScale(static_cast<float>(size) / originalFontSize());
    return label;
}

void removeFontColorFromStatIcons(gdx::Label& label) {
    const std::string& text = label.getText();
    if (!models::stats::StatUtil::containsFontChar(text)) {
        return;
    }
    const auto& statChars = models::stats::StatUtil::fontChars();
    const std::string fontColorMarkup =
        "[#" + label.getStyle().fontColor.toHexString(false) + "]";
    std::string newText;
    newText.reserve(text.size() + 32);
    newText += fontColorMarkup;

    std::size_t pos = 0;
    while (pos < text.size()) {
        const std::size_t start = pos;
        const char32_t cp = nextUtf8CodePoint(text, pos);
        const std::string_view glyph(text.data() + start, pos - start);
        if (statChars.contains(cp)) {
            newText += "[]";
            newText.append(glyph.data(), glyph.size());
            newText += fontColorMarkup;
        } else {
            newText.append(glyph.data(), glyph.size());
        }
    }
    setFontColor(label, gdx::Color::WHITE);
    label.setText(std::move(newText));
}

gdx::WidgetGroup& packIfNeeded(gdx::WidgetGroup& group) {
    group.pack();
    return group;
}

bool isNarrowerThan4to3(const gdx::Stage& stage) {
    auto vp = stage.getViewport();
    if (!vp) return false;
    return vp->getScreenHeight() * 4 > vp->getScreenWidth() * 3;
}

std::shared_ptr<gdx::Group> toGroup(std::shared_ptr<gdx::Image> image, float size) {
    auto group = std::make_shared<gdx::Group>();
    group->setSize(size, size);
    if (image) {
        image->setSize(size, size);
        center(*image, *group);
        image->setOrigin(gdx::Align::center);
        group->addActor(std::move(image));
    }
    return group;
}

void addToCenter(gdx::Group& group, std::shared_ptr<gdx::Actor> actor) {
    if (!actor) return;
    group.addActor(actor);
    center(*actor, group);
}

std::string GdxKeyCodeFixes::toString(int keyCode) {
    if (keyCode == KEY_UNKNOWN) return "";
    if (keyCode == KEY_DEL) return "Del";
    if (keyCode == KEY_BACKSPACE) return "Backspace";

    std::string name = gdx::Input::Keys::toString(keyCode);
    if (!name.empty() && name != "Unknown") {
        return name;
    }
    const auto hooks = currentHooks();
    if (hooks.virtualMouseButtonLabelFromKey) {
        if (auto label = hooks.virtualMouseButtonLabelFromKey(keyCode)) {
            return *label;
        }
    }
    return "";
}

int GdxKeyCodeFixes::valueOf(const std::string& name) {
    if (name.empty()) return KEY_UNKNOWN;
    if (name == "Del") return KEY_DEL;
    if (name == "Backspace") return KEY_BACKSPACE;

    const auto hooks = currentHooks();
    if (hooks.virtualMouseButtonKeyFromLabel) {
        if (auto keyCode = hooks.virtualMouseButtonKeyFromLabel(name)) {
            return (*keyCode == -1) ? KEY_UNKNOWN : *keyCode;
        }
    }
    const int code = gdx::Input::Keys::valueOf(name);
    return (code == -1) ? KEY_UNKNOWN : code;
}

bool isShiftKeyPressed(const gdx::Input& input) {
    return input.isKeyPressed(gdx::Input::Keys::SHIFT_LEFT) ||
           input.isKeyPressed(gdx::Input::Keys::SHIFT_RIGHT);
}

bool isControlKeyPressed(const gdx::Input& input) {
    return input.isKeyPressed(gdx::Input::Keys::CONTROL_LEFT) ||
           input.isKeyPressed(gdx::Input::Keys::CONTROL_RIGHT);
}

bool isAltKeyPressed(const gdx::Input& input) {
    return input.isKeyPressed(gdx::Input::Keys::ALT_LEFT) ||
           input.isKeyPressed(gdx::Input::Keys::ALT_RIGHT);
}

bool areSecretKeysPressed(const gdx::Input& input) {
    return input.isKeyPressed(gdx::Input::Keys::SHIFT_RIGHT) &&
           (input.isKeyPressed(gdx::Input::Keys::CONTROL_RIGHT) ||
            input.isKeyPressed(gdx::Input::Keys::ALT_RIGHT));
}

void equalizeColumns(const std::vector<gdx::Table*>& tables) {
    for (gdx::Table* table : tables) {
        if (table != nullptr) {
            packIfNeeded(*table);
        }
    }

    std::vector<gdx::Table*> tablesWithRows;
    for (gdx::Table* table : tables) {
        if (table != nullptr && tableRowCount(*table) > 0) {
            tablesWithRows.push_back(table);
        }
    }
    if (tablesWithRows.size() <= 1) {
        return;
    }

    int maxColumns = 0;
    std::vector<std::vector<float>> perTableWidths;
    perTableWidths.reserve(tablesWithRows.size());
    for (gdx::Table* table : tablesWithRows) {
        auto widths = computeTableColumnWidths(*table);
        maxColumns = std::max(maxColumns, static_cast<int>(widths.size()));
        perTableWidths.push_back(std::move(widths));
    }

    std::vector<float> widths(static_cast<std::size_t>(maxColumns), 0.0f);
    for (const auto& tableWidths : perTableWidths) {
        for (std::size_t c = 0; c < tableWidths.size(); ++c) {
            widths[c] = std::max(widths[c], tableWidths[c]);
        }
    }

    auto makeNeutralActor = []() {
        auto actor = std::make_shared<gdx::Actor>();
        actor->setTouchable(gdx::Touchable::disabled);
        return actor;
    };

    for (gdx::Table* table : tablesWithRows) {
        const int cols = tableColumnCount(*table);
        std::vector<bool> columnDone(static_cast<std::size_t>(cols), false);
        int col = 0;
        for (const auto& cellPtr : table->getCells()) {
            if (!cellPtr) continue;
            gdx::Cell& cell = *cellPtr;
            const int span = std::max(1, cell.colspan_);
            const int curCol = col;
            col += span;
            if (cell.endRow_) {
                col = 0;
            }
            if (span != 1) continue;
            if (curCol < 0 || curCol >= cols) continue;
            if (columnDone[static_cast<std::size_t>(curCol)]) continue;
            columnDone[static_cast<std::size_t>(curCol)] = true;

            if (!cell.actor) {
                cell.setActor(makeNeutralActor());
            } else if (auto* label = dynamic_cast<gdx::Label*>(cell.actor.get())) {
                const bool cellCenterH =
                    (cell.align_ & (gdx::Align::left | gdx::Align::right)) == 0;
                const bool cellRight = (cell.align_ & gdx::Align::right) != 0;
                if (cellCenterH) {
                    label->setAlignment(gdx::Align::center);
                } else if (cellRight) {
                    label->setAlignment(gdx::Align::right);
                }
            }
            const float targetMin =
                widths[static_cast<std::size_t>(curCol)] - cell.padLeft_ - cell.padRight_;
            cell.minWidth(std::max(0.0f, targetMin));
        }
        table->invalidate();
    }
}

gdx::Pixmap getReadonlyPixmap(TextureData& textureData) {
    if (!textureData.isPrepared()) {
        textureData.prepare();
    }
    if (auto* pixmapData = dynamic_cast<PixmapTextureData*>(&textureData)) {
        return pixmapData->consumePixmap();
    }
    if (auto* fileData = dynamic_cast<FileTextureData*>(&textureData)) {
        if (const gdx::Pixmap* borrowed = fileData->borrowPixmap()) {
            return *borrowed;
        }
        return fileData->consumePixmap();
    }
    throw std::runtime_error(
        "getReadonlyPixmap only works on file or pixmap based textures");
}

gdx::Cell& addInTable(gdx::Stack& stack, std::shared_ptr<gdx::Actor> actor) {
    auto table = std::make_shared<gdx::Table>();
    stack.addActor(table);
    return table->add(std::move(actor)).grow();
}

std::vector<gdx::Actor*> allChildren(const gdx::Group& group) {
    std::vector<gdx::Actor*> result;
    collectAllChildrenDepthFirst(group, result);
    return result;
}

void addCapitalIndicator(gdx::Group& portrait,
                         float relativeSize,
                         float shiftXSize,
                         std::optional<float> shiftYSize,
                         const std::string& indicatorName) {
    const float resolvedShiftY = shiftYSize.value_or(shiftXSize);
    const float shiftX = portrait.getWidth() * shiftXSize;
    const float shiftY = portrait.getWidth() * resolvedShiftY;
    const float indicatorSize = portrait.getWidth() * relativeSize;

    auto shadow = fetchImage(indicatorName);
    gdx::Color shadowColor = gdx::Color::BLACK.cpy();
    shadowColor.a = 0.4f;
    shadow->setColor(shadowColor);
    setSize(*shadow, indicatorSize * 1.2f);
    shadow->setPosition(shiftX * 1.04f, shiftY * 0.96f, gdx::Align::center);
    portrait.addActor(std::move(shadow));

    auto indicator = fetchImage(indicatorName);
    setSize(*indicator, indicatorSize);
    indicator->setPosition(shiftX, shiftY, gdx::Align::center);
    portrait.addActor(std::move(indicator));
}

} // namespace unciv::ui::components::extensions
