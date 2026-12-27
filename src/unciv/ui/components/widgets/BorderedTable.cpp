#include "unciv/ui/components/widgets/BorderedTable.hpp"

#include <mutex>
#include <utility>

namespace unciv::ui::components::widgets {

namespace {

std::mutex& borderedTableHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

BorderedTable::RuntimeHooks& borderedTableHooksSlot() {
    static BorderedTable::RuntimeHooks hooks;
    return hooks;
}

BorderedTable::RuntimeHooks currentBorderedTableHooks() {
    std::lock_guard<std::mutex> lock(borderedTableHooksMutex());
    return borderedTableHooksSlot();
}

} // namespace

void BorderedTable::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(borderedTableHooksMutex());
    borderedTableHooksSlot() = std::move(hooks);
}

BorderedTable::RuntimeHooks BorderedTable::getRuntimeHooks() {
    return currentBorderedTableHooks();
}

void BorderedTable::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(borderedTableHooksMutex());
    borderedTableHooksSlot() = RuntimeHooks{};
}

const gdx::Color& BorderedTable::charcoalColor() {
    static const gdx::Color kCharcoal(0x111111FFu);
    return kCharcoal;
}

const models::skins::SkinStrings& BorderedTable::resolveSkinStrings() {
    const RuntimeHooks hooks = currentBorderedTableHooks();
    if (hooks.getSkinStrings) {
        if (const auto* skinStrings = hooks.getSkinStrings()) {
            return *skinStrings;
        }
    }
    static const models::skins::SkinStrings fallbackSkinStrings;
    return fallbackSkinStrings;
}

BorderedTable::BorderedTable(const std::string& pathValue,
                             const std::string& defaultBgShape,
                             const std::string& defaultBgBorder)
    : path(pathValue) {
    const auto& skinStrings = resolveSkinStrings();
    bgInner_ = skinStrings.getUiBackground(path, defaultBgShape);
    bgBorder_ = skinStrings.getUiBackground(path + "Border", defaultBgBorder);
}

void BorderedTable::drawBackground(gdx::SpriteBatch& batch,
                                   float parentAlpha,
                                   float x,
                                   float y) {
    const gdx::Color& actorColor = getColor();
    const float w = getWidth();
    const float h = getHeight();

    if (borderOnTop) {
        batch.setColor(bgColor.r * actorColor.r,
                       bgColor.g * actorColor.g,
                       bgColor.b * actorColor.b,
                       bgColor.a * actorColor.a * parentAlpha);
        if (bgInner_) {
            bgInner_->draw(batch, x, y, w, h);
        }
        batch.setColor(bgBorderColor.r * actorColor.r,
                       bgBorderColor.g * actorColor.g,
                       bgBorderColor.b * actorColor.b,
                       bgBorderColor.a * actorColor.a * parentAlpha);
        if (bgBorder_) {
            bgBorder_->draw(batch,
                            x - borderSize / 2.0f,
                            y - borderSize / 2.0f,
                            w + borderSize,
                            h + borderSize);
        }
    } else {
        batch.setColor(bgBorderColor.r * actorColor.r,
                       bgBorderColor.g * actorColor.g,
                       bgBorderColor.b * actorColor.b,
                       bgBorderColor.a * actorColor.a * parentAlpha);
        if (bgBorder_) {
            bgBorder_->draw(batch,
                            x - borderSize / 2.0f,
                            y - borderSize / 2.0f,
                            w + borderSize,
                            h + borderSize);
        }
        batch.setColor(bgColor.r * actorColor.r,
                       bgColor.g * actorColor.g,
                       bgColor.b * actorColor.b,
                       bgColor.a * actorColor.a * parentAlpha);
        if (bgInner_) {
            bgInner_->draw(batch, x, y, w, h);
        }
    }
}

void BorderedTable::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    validate();
    drawBackground(batch, parentAlpha, getX(), getY());
    gdx::Group::draw(batch, parentAlpha);
}

} // namespace unciv::ui::components::widgets
