#include "unciv/ui/screens/basescreen/StageMouseOverDebug.hpp"

#include "gdx/Gdx.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/fonts/Fonts.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/basescreen/SceneDebugMode.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <mutex>
#include <typeinfo>
#include <utility>
#include <vector>

namespace unciv::ui::screens::basescreen {

namespace {

std::mutex& mouseOverHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

StageMouseOverDebug::RuntimeHooks& mouseOverHooksSlot() {
    static StageMouseOverDebug::RuntimeHooks hooks;
    return hooks;
}

StageMouseOverDebug::RuntimeHooks currentMouseOverHooks() {
    std::lock_guard<std::mutex> lock(mouseOverHooksMutex());
    return mouseOverHooksSlot();
}

void drawBatchRectOutline(
    gdx::SpriteBatch& batch, float x, float y, float w, float h, const gdx::Color& color) {
    constexpr float kLineThickness = 1.0f;
    batch.begin();
    batch.drawRect(x, y, w, kLineThickness, color);
    batch.drawRect(x, y + std::max(0.0f, h - kLineThickness), w, kLineThickness, color);
    batch.drawRect(x, y, kLineThickness, h, color);
    batch.drawRect(x + std::max(0.0f, w - kLineThickness), y, kLineThickness, h, color);
    batch.end();
}

void drawBatchTick(gdx::SpriteBatch& batch,
                   float x1,
                   float y1,
                   float x2,
                   float y2,
                   float thickness,
                   const gdx::Color& color) {
    const float half = thickness * 0.5f;
    if (std::fabs(x2 - x1) < 1e-4f) {
        const float minY = std::min(y1, y2);
        const float height = std::fabs(y2 - y1);
        batch.drawRect(x1 - half, minY, thickness, height, color);
    } else {
        const float minX = std::min(x1, x2);
        const float width = std::fabs(x2 - x1);
        batch.drawRect(minX, y1 - half, width, thickness, color);
    }
}

} // namespace

/** Internal Label subclass exposing `gdx::Widget::needsLayout_` for `layoutLabel()`. */
class StageMouseOverDebug::DebugLabel : public gdx::Label {
public:
    DebugLabel(std::string text, gdx::Label::LabelStyle style)
        : gdx::Label(std::move(text), std::move(style)) {}

    bool needsLayout() const noexcept { return needsLayout_; }
};

StageMouseOverDebug::StageMouseOverDebug()
    : axisColor_(gdx::Color::RED.cpy()) {
    axisColor_.a = overlayAlpha;
    sb_.reserve(320);

    gdx::Label::LabelStyle style;
    style.font = components::fonts::Fonts::isFontInitialized()
        ? components::fonts::Fonts::fontPtr()
        : std::make_shared<gdx::BitmapFont>(18.0f);
    style.fontColor = gdx::Color::GOLDENROD;

    try {
        if (auto bg = images::ImageGetter::getWhiteDotDrawable()) {
            auto tinted = bg->tint(gdx::Color::DARK_GRAY);
            tinted->setLeftWidth(padding);
            tinted->setRightWidth(padding);
            tinted->setTopHeight(padding);
            tinted->setBottomHeight(padding);
            style.background = std::move(tinted);
        }
    } catch (...) {
        auto fallbackBg = std::make_shared<gdx::ColorDrawable>(gdx::Color::DARK_GRAY);
        fallbackBg->setPadding(padding, padding, padding, padding);
        style.background = std::move(fallbackBg);
    }

    label_ = std::make_shared<DebugLabel>("", std::move(style));
    label_->setAlignment(gdx::Align::center);
}

StageMouseOverDebug::~StageMouseOverDebug() = default;

std::shared_ptr<gdx::Label> StageMouseOverDebug::getLabel() const noexcept {
    return label_;
}

void StageMouseOverDebug::draw(gdx::Stage& stage, gdx::SpriteBatch* batch) {
    const float inputX = gdx::Gdx::isInitialized()
        ? static_cast<float>(gdx::Gdx::input().getX())
        : 0.0f;
    const float inputY = gdx::Gdx::isInitialized()
        ? static_cast<float>(gdx::Gdx::input().getY())
        : 0.0f;
    mouseCoords_.set(inputX, inputY);
    if (auto viewport = stage.getViewport()) {
        mouseCoords_ = viewport->unproject(mouseCoords_);
    }

    sb_.clear();
    sb_.append(models::translations::tr(static_cast<int>(mouseCoords_.x)));
    sb_.append(" / ");
    sb_.append(models::translations::tr(static_cast<int>(mouseCoords_.y)));
    sb_.append(" (");
    const int fps = gdx::Gdx::isInitialized() ? gdx::Gdx::graphics().getFramesPerSecond() : 0;
    sb_.append(models::translations::tr(fps));
    sb_.append(")\n");

    gdx::Actor* actor = debugHit(stage, mouseCoords_.x, mouseCoords_.y, false);
    addActorLabel(actor);

    label_->setText(sb_);
    layoutLabel(stage);

    gdx::SpriteBatch& activeBatch = (batch != nullptr) ? *batch : fallbackBatch_;
    activeBatch.begin();
    label_->draw(activeBatch, overlayAlpha);
    activeBatch.end();

    if (BaseScreen::enableSceneDebug == SceneDebugMode::VisibleActors && actor != nullptr) {
        drawDebugOutline(stage, *actor, activeBatch);
    }

    drawAxes(stage, activeBatch);
}

void StageMouseOverDebug::touchDown(
    gdx::Stage& stage, int screenX, int screenY, int pointer, int button) {
    mouseCoords_.set(static_cast<float>(screenX), static_cast<float>(screenY));
    if (auto viewport = stage.getViewport()) {
        mouseCoords_ = viewport->unproject(mouseCoords_);
    }
    sb_.clear();
    gdx::Actor* actor = debugHit(stage, mouseCoords_.x, mouseCoords_.y, true);
    addActorLabel(actor);
    utils::Log::debug(
        utils::Tag("StageMouseOverDebug"),
        "touchDown %d/%d, %d, %d hitting %s",
        screenX,
        screenY,
        pointer,
        button,
        sb_);
}

void StageMouseOverDebug::addActorLabel(const gdx::Actor* actor) {
    if (actor == nullptr) {
        return;
    }

    // Build the hierarchy chain from the actor up to the stage root.
    std::vector<const gdx::Actor*> chain;
    chain.reserve(8);
    const gdx::Actor* current = actor;
    while (current != nullptr) {
        chain.push_back(current);
        current = current->getParent();
    }

    // Show up to maxChainDepth levels, from the most significant ancestor down to the actor.
    // In visibleOnly mode, skip unnamed Groups/Tables that have no drawable.
    const bool visibleOnly = (BaseScreen::enableSceneDebug == SceneDebugMode::VisibleActors);
    const int end = std::min(static_cast<int>(chain.size()) - 1, maxChainDepth - 1);
    bool first = true;
    for (int i = end; i >= 0; --i) {
        const gdx::Actor* a = chain[static_cast<std::size_t>(i)];
        if (visibleOnly && i > 0 && shouldSkipActor(*a)) {
            continue;
        }
        if (!first) {
            sb_.append(" > ");
        }
        first = false;
        const AddToStringBuilderFactory nameBuilder = getActorDescriptiveName(*a);
        if (nameBuilder) {
            nameBuilder(sb_);
        } else {
            sb_.append(simpleClassName(*a));
        }
    }

    addActorAttributes(*actor);
}

bool StageMouseOverDebug::shouldSkipActor(const gdx::Actor& actor) const {
    if (dynamic_cast<const gdx::Group*>(&actor) == nullptr) {
        return false;
    }
    if (!actor.getName().empty()) {
        return false;
    }
    return !hasDrawable(actor);
}

bool StageMouseOverDebug::hasDrawable(const gdx::Actor& actor) const {
    if (const auto* textButton = dynamic_cast<const gdx::TextButton*>(&actor)) {
        const bool hasText =
            (textButton->getLabel() != nullptr) && !gdx::str::isBlank(textButton->getText());
        return hasText || textButton->getBackground() != nullptr;
    }
    if (const auto* image = dynamic_cast<const gdx::Image*>(&actor)) {
        return image->getDrawable() != nullptr;
    }
    if (const auto* label = dynamic_cast<const gdx::Label*>(&actor)) {
        return !gdx::str::isBlank(label->getText());
    }
    if (const auto* table = dynamic_cast<const gdx::Table*>(&actor)) {
        return table->getBackground() != nullptr;
    }
    return false;
}

gdx::Actor* StageMouseOverDebug::debugHit(gdx::Stage& stage, float x, float y, bool touchable) {
    gdx::Actor* hitActor = stage.hit(x, y, touchable);
    if (hitActor == nullptr) {
        return nullptr;
    }
    if (BaseScreen::enableSceneDebug != SceneDebugMode::VisibleActors) {
        return hitActor;
    }
    if (hasDrawable(*hitActor)) {
        return hitActor;
    }

    // Hit actor is a non-drawable container (e.g. a transparent Group whose children
    // don't contain this pixel). Walk down siblings at lower z-order to find the
    // topmost drawable actor at this pixel, using Scene2D's own hit() for transforms.
    gdx::Actor* current = hitActor;
    gdx::Group* parent = current->getParent();
    while (parent != nullptr) {
        tmpVec_ = parent->stageToLocalCoordinates(tmpVec_.set(x, y));
        const float px = tmpVec_.x;
        const float py = tmpVec_.y;
        const auto& siblings = parent->getChildren();
        int currentIndex = -1;
        for (int idx = 0; idx < static_cast<int>(siblings.size()); ++idx) {
            if (siblings[static_cast<std::size_t>(idx)].get() == current) {
                currentIndex = idx;
                break;
            }
        }
        for (int i = currentIndex - 1; i >= 0; --i) {
            gdx::Actor* sibling = siblings[static_cast<std::size_t>(i)].get();
            if (sibling == nullptr || !sibling->isVisible()) {
                continue;
            }
            tmpVec_ = parentToLocalCoordinates(*sibling, tmpVec_.set(px, py));
            const float sx = tmpVec_.x;
            const float sy = tmpVec_.y;
            if (sx < 0.0f || sx >= sibling->getWidth() ||
                sy < 0.0f || sy >= sibling->getHeight()) {
                continue;
            }
            if (hasDrawable(*sibling)) {
                return sibling;
            }
            if (auto* siblingGroup = dynamic_cast<gdx::Group*>(sibling)) {
                gdx::Actor* subHit = siblingGroup->hit(sx, sy, false);
                if (subHit != nullptr && hasDrawable(*subHit)) {
                    return subHit;
                }
            }
        }
        current = parent;
        parent = parent->getParent();
    }
    return hitActor;
}

void StageMouseOverDebug::addActorAttributes(const gdx::Actor& actor) {
    sb_.push_back('\n');
    sb_.append("color: ");
    appendColor(actor.getColor());
    sb_.append("  size: ");
    sb_.append(std::to_string(static_cast<int>(actor.getWidth())));
    sb_.push_back('x');
    sb_.append(std::to_string(static_cast<int>(actor.getHeight())));

    // Show drawable/texture name for Image actors.
    if (const auto* image = dynamic_cast<const gdx::Image*>(&actor)) {
        if (const auto name = findDrawableName(image->getDrawable()); name.has_value()) {
            sb_.push_back('\n');
            sb_.append("image: ");
            sb_.append(*name);
        }
    }

    // Show background name for Table actors.
    if (const auto* table = dynamic_cast<const gdx::Table*>(&actor)) {
        if (const auto name = findDrawableName(table->getBackground()); name.has_value()) {
            sb_.push_back('\n');
            sb_.append("background: ");
            sb_.append(*name);
        }
    }
}

void StageMouseOverDebug::appendColor(const gdx::Color& color) {
    sb_.append(std::to_string(static_cast<int>(color.r * 255.0f)));
    sb_.push_back(' ');
    sb_.append(std::to_string(static_cast<int>(color.g * 255.0f)));
    sb_.push_back(' ');
    sb_.append(std::to_string(static_cast<int>(color.b * 255.0f)));
    sb_.push_back(' ');
    sb_.append(std::to_string(static_cast<int>(color.a * 255.0f)));
}

std::optional<std::string> StageMouseOverDebug::findDrawableName(
    const std::shared_ptr<gdx::Drawable>& drawable) const {
    if (!drawable) {
        return std::nullopt;
    }
    if (auto trd = std::dynamic_pointer_cast<gdx::TextureRegionDrawable>(drawable)) {
        return images::ImageGetter::findTextureRegionName(trd);
    }
    if (auto npd = std::dynamic_pointer_cast<gdx::NinePatchDrawable>(drawable)) {
        return images::ImageGetter::findNinePatchName(npd);
    }
    return std::nullopt;
}

AddToStringBuilderFactory StageMouseOverDebug::getActorDescriptiveName(
    const gdx::Actor& actor) const {
    if (!actor.getName().empty()) {
        const std::string className = simpleClassName(actor);
        const std::string actorName = actor.getName();
        if (gdx::str::startsWith(actorName, className)) {
            return [actorName](std::string& sb) { sb.append(actorName); };
        }
        return [className, actorName](std::string& sb) {
            sb.append(className);
            sb.push_back(':');
            sb.append(actorName);
        };
    }
    if (const auto* label = dynamic_cast<const gdx::Label*>(&actor)) {
        if (!gdx::str::isBlank(label->getText())) {
            const std::string text = label->getText();
            return [text](std::string& sb) {
                sb.append("Label\"");
                appendLimited(sb, text);
                sb.push_back('"');
            };
        }
    }
    if (const auto* button = dynamic_cast<const gdx::TextButton*>(&actor)) {
        if (button->getLabel() != nullptr && !gdx::str::isBlank(button->getText())) {
            const std::string text = button->getText();
            return [text](std::string& sb) {
                sb.append("TextButton\"");
                appendLimited(sb, text);
                sb.push_back('"');
            };
        }
    }
    return {};
}

void StageMouseOverDebug::appendLimited(std::string& sb, std::string_view text) {
    const std::size_t nlPos = text.find('\n');
    const std::size_t lf = (nlPos == std::string_view::npos) ? 0U : (nlPos + 1U);
    const std::size_t len = std::min(
        (lf == 0U) ? text.size() : lf,
        static_cast<std::size_t>(maxTextLength));
    if (len == text.size()) {
        sb.append(text);
        return;
    }
    sb.append(text.substr(0U, len));
    sb.append("\xE2\x80\xA5"); // U+2025 two dot leader (U+2026 ellipsis is taken by Fonts::range)
}

void StageMouseOverDebug::layoutLabel(const gdx::Stage& stage) {
    if (!label_ || !label_->needsLayout()) {
        return;
    }
    const float width = label_->getPrefWidth() + 2.0f * padding;
    label_->setSize(width, label_->getPrefHeight() + 2.0f * padding);
    label_->setPosition(stage.getWidth() - width, 0.0f);
    label_->validate();
}

void StageMouseOverDebug::drawDebugOutline(
    const gdx::Stage& stage, const gdx::Actor& actor, gdx::SpriteBatch& fallbackBatch) {
    const gdx::Vector2 pos = actor.localToStageCoordinates(tmpVec_.set(0.0f, 0.0f));
    const RuntimeHooks hooks = currentMouseOverHooks();
    if (hooks.drawDebugOutlineRect) {
        hooks.drawDebugOutlineRect(
            stage, pos.x, pos.y, actor.getWidth(), actor.getHeight(), gdx::Color::GREEN);
        return;
    }
    drawBatchRectOutline(
        fallbackBatch, pos.x, pos.y, actor.getWidth(), actor.getHeight(), gdx::Color::GREEN);
}

void StageMouseOverDebug::drawAxes(const gdx::Stage& stage, gdx::SpriteBatch& fallbackBatch) {
    const RuntimeHooks hooks = currentMouseOverHooks();
    const bool useHooks = static_cast<bool>(hooks.drawAxisRectLine);

    if (useHooks) {
        if (hooks.beginAxes) {
            hooks.beginAxes(stage);
        }
    } else {
        fallbackBatch.begin();
    }

    const float stageWidth = stage.getWidth();
    const float stageHeight = stage.getHeight();
    const int maxX = static_cast<int>(stageWidth);
    const int maxY = static_cast<int>(stageHeight);

    const float y2 = stageHeight;
    const float y1 = y2 - axisTickLength;
    for (int x = 0; x <= maxX; x += axisInterval) {
        const float xf = static_cast<float>(x);
        if (useHooks) {
            hooks.drawAxisRectLine(xf, 0.0f, xf, axisTickLength, axisTickWidth, axisColor_);
            hooks.drawAxisRectLine(xf, y1, xf, y2, axisTickWidth, axisColor_);
        } else {
            drawBatchTick(fallbackBatch, xf, 0.0f, xf, axisTickLength, axisTickWidth, axisColor_);
            drawBatchTick(fallbackBatch, xf, y1, xf, y2, axisTickWidth, axisColor_);
        }
    }

    const float x2 = stageWidth;
    const float x1 = x2 - axisTickLength;
    for (int y = 0; y <= maxY; y += axisInterval) {
        const float yf = static_cast<float>(y);
        if (useHooks) {
            hooks.drawAxisRectLine(0.0f, yf, axisTickLength, yf, axisTickWidth, axisColor_);
            hooks.drawAxisRectLine(x1, yf, x2, yf, axisTickWidth, axisColor_);
        } else {
            drawBatchTick(fallbackBatch, 0.0f, yf, axisTickLength, yf, axisTickWidth, axisColor_);
            drawBatchTick(fallbackBatch, x1, yf, x2, yf, axisTickWidth, axisColor_);
        }
    }

    if (useHooks) {
        if (hooks.endAxes) {
            hooks.endAxes();
        }
    } else {
        fallbackBatch.end();
    }
}

gdx::Vector2 StageMouseOverDebug::parentToLocalCoordinates(
    const gdx::Actor& actor, gdx::Vector2 parentCoords) {
    const float rotation = actor.getRotation();
    const float scaleX = actor.getScaleX();
    const float scaleY = actor.getScaleY();
    const float childX = actor.getX();
    const float childY = actor.getY();

    if (rotation == 0.0f) {
        if (scaleX == 1.0f && scaleY == 1.0f) {
            parentCoords.x -= childX;
            parentCoords.y -= childY;
        } else {
            const float originX = actor.getOriginX();
            const float originY = actor.getOriginY();
            parentCoords.x = (parentCoords.x - childX - originX) / scaleX + originX;
            parentCoords.y = (parentCoords.y - childY - originY) / scaleY + originY;
        }
    } else {
        const float rad = rotation * gdx::MathUtils::degreesToRadians;
        const float cosVal = std::cos(rad);
        const float sinVal = std::sin(rad);
        const float originX = actor.getOriginX();
        const float originY = actor.getOriginY();
        const float tox = parentCoords.x - childX - originX;
        const float toy = parentCoords.y - childY - originY;
        parentCoords.x = (tox * cosVal + toy * sinVal) / scaleX + originX;
        parentCoords.y = (tox * -sinVal + toy * cosVal) / scaleY + originY;
    }
    return parentCoords;
}

std::string StageMouseOverDebug::simpleClassName(const gdx::Actor& actor) {
    const char* rawPtr = typeid(actor).name();
    if (rawPtr == nullptr) {
        return "Actor";
    }
    std::string raw(rawPtr);

    // Strip MSVC "class " / "struct " prefixes if present.
    if (gdx::str::startsWith(raw, "class ")) {
        raw = raw.substr(6);
    } else if (gdx::str::startsWith(raw, "struct ")) {
        raw = raw.substr(7);
    }

    // Strip template arguments for cleaner display.
    if (const std::size_t ltPos = raw.find('<'); ltPos != std::string::npos) {
        raw = raw.substr(0, ltPos);
    }

    // If "::" qualified (MSVC or demangled), take the final component.
    if (const std::size_t scopePos = raw.rfind("::"); scopePos != std::string::npos) {
        return raw.substr(scopePos + 2);
    }

    // Handle Itanium ABI mangled names (e.g. "N3gdx5LabelE" or "5Actor"): extract last length-prefixed identifier.
    std::string lastIdent;
    std::size_t pos = 0;
    while (pos < raw.size()) {
        if (std::isdigit(static_cast<unsigned char>(raw[pos])) != 0) {
            std::size_t num = 0;
            std::size_t digitPos = pos;
            while (digitPos < raw.size() &&
                   std::isdigit(static_cast<unsigned char>(raw[digitPos])) != 0) {
                num = num * 10U + static_cast<std::size_t>(raw[digitPos] - '0');
                ++digitPos;
            }
            if (num > 0 && digitPos + num <= raw.size()) {
                lastIdent = raw.substr(digitPos, num);
                pos = digitPos + num;
                continue;
            }
        }
        ++pos;
    }

    return lastIdent.empty() ? raw : lastIdent;
}

void StageMouseOverDebug::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(mouseOverHooksMutex());
    mouseOverHooksSlot() = std::move(hooks);
}

StageMouseOverDebug::RuntimeHooks StageMouseOverDebug::getRuntimeHooks() {
    return currentMouseOverHooks();
}

void StageMouseOverDebug::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(mouseOverHooksMutex());
    mouseOverHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::screens::basescreen
