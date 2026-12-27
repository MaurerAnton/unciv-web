#include "unciv/ui/components/UncivTooltip.hpp"

#include "unciv/GUI.hpp"
#include "unciv/models/skins/SkinStrings.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/KeyboardBindings.hpp"
#include "unciv/ui/components/widgets/ColorMarkupLabel.hpp"

#include <algorithm>
#include <cctype>
#include <mutex>
#include <vector>

namespace unciv::ui::components {

namespace {

std::mutex& hooksMutex() {
    static std::mutex mutex;
    return mutex;
}

UncivTooltipHooks& storedHooks() {
    static UncivTooltipHooks hooks;
    return hooks;
}

UncivTooltipHooks currentHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    return storedHooks();
}

float getMultiRowSize(const std::string& text, float size) {
    const auto newlineCount = std::count(text.begin(), text.end(), '\n');
    return size * static_cast<float>(1 + newlineCount);
}

gdx::Vector2 scaleContainerAndGetSize(TooltipContainer& container,
                                      const std::string& text,
                                      float size) {
    const float multiRowSize = getMultiRowSize(text, size);
    container.pack();
    container.setScale(1.0f);
    const float height = container.getHeight();
    const float width = container.getWidth();
    const float ratio = (height > 0.0f) ? (width / height) : 1.0f;
    if (height > 0.0f) {
        container.setScale(multiRowSize / height);
    }
    return gdx::Vector2(multiRowSize * ratio, multiRowSize);
}

} // namespace

void setUncivTooltipHooks(UncivTooltipHooks hooks) {
    std::lock_guard<std::mutex> lock(hooksMutex());
    storedHooks() = std::move(hooks);
}

UncivTooltipHooks getUncivTooltipHooks() {
    return currentHooks();
}

void resetUncivTooltipHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    storedHooks() = UncivTooltipHooks{};
}

// --- TemporalAction ---

bool TemporalAction::act(float delta) {
    if (complete_) {
        return true;
    }
    if (!began_) {
        begin();
        began_ = true;
    }
    time_ += delta;
    complete_ = (time_ >= duration_);
    float percent = 1.0f;
    if (!complete_) {
        percent = (duration_ > 0.0f) ? (time_ / duration_) : 1.0f;
        percent = interpolation_.apply(percent);
    }
    update(reverse_ ? (1.0f - percent) : percent);
    if (complete_) {
        end();
    }
    return complete_;
}

void TemporalAction::restart() {
    time_ = 0.0f;
    began_ = false;
    complete_ = false;
}

void TemporalAction::reset() {
    setActor(nullptr);
    reverse_ = false;
    interpolation_ = gdx::Interpolation::linear;
    restart();
}

// --- TooltipContainer ---

TooltipContainer::TooltipContainer(std::shared_ptr<gdx::Actor> actor)
    : gdx::Container(std::move(actor)) {}

void TooltipContainer::setBackground(std::shared_ptr<gdx::Drawable> background) {
    background_ = std::move(background);
    invalidateHierarchy();
}

float TooltipContainer::getPrefWidth() const {
    const auto actor = getActor();
    float w = actor ? actor->getPrefWidth() : 0.0f;
    if (background_) {
        w += background_->getLeftWidth() + background_->getRightWidth();
        w = std::max(w, background_->getMinWidth());
    }
    return w;
}

float TooltipContainer::getPrefHeight() const {
    const auto actor = getActor();
    float h = actor ? actor->getPrefHeight() : 0.0f;
    if (background_) {
        h += background_->getTopHeight() + background_->getBottomHeight();
        h = std::max(h, background_->getMinHeight());
    }
    return h;
}

void TooltipContainer::layout() {
    const auto actor = getActor();
    if (!actor) {
        return;
    }
    const float padLeft = background_ ? background_->getLeftWidth() : 0.0f;
    const float padRight = background_ ? background_->getRightWidth() : 0.0f;
    const float padBottom = background_ ? background_->getBottomHeight() : 0.0f;
    const float padTop = background_ ? background_->getTopHeight() : 0.0f;
    const float availW = std::max(0.0f, width_ - padLeft - padRight);
    const float availH = std::max(0.0f, height_ - padTop - padBottom);
    const float prefW = actor->getPrefWidth();
    const float prefH = actor->getPrefHeight();
    const float xPos = padLeft + std::max(0.0f, (availW - prefW) * 0.5f);
    const float yPos = padBottom + std::max(0.0f, (availH - prefH) * 0.5f);
    actor->setBounds(xPos, yPos, prefW, prefH);
    actor->validate();
}

void TooltipContainer::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    if (!isVisible()) {
        return;
    }
    validate();
    if (background_) {
        const gdx::Color saved = batch.getColor();
        gdx::Color drawColor = color_;
        drawColor.a *= parentAlpha;
        batch.setColor(drawColor);
        background_->draw(batch, x_, y_, width_, height_);
        batch.setColor(saved);
    }
    gdx::Group::draw(batch, parentAlpha);
}

// --- UncivTooltipBase ---

float UncivTooltipBase::getOriginX(float width, int align) {
    if ((align & gdx::Align::left) != 0) {
        return 0.0f;
    }
    if ((align & gdx::Align::right) != 0) {
        return width;
    }
    return width / 2.0f;
}

float UncivTooltipBase::getOriginY(float height, int align) {
    if ((align & gdx::Align::bottom) != 0) {
        return 0.0f;
    }
    if ((align & gdx::Align::top) != 0) {
        return height;
    }
    return height / 2.0f;
}

bool UncivTooltipBase::isDescendantOf(const gdx::Actor& candidate, const gdx::Actor* ancestor) {
    if (ancestor == nullptr) {
        return false;
    }
    const gdx::Actor* current = &candidate;
    while (current != nullptr) {
        if (current == ancestor) {
            return true;
        }
        current = current->getParent();
    }
    return false;
}

gdx::Vector2 UncivTooltipBase::getEdgePoint(const gdx::Actor& actor, int align) {
    return gdx::Vector2(getOriginX(actor.getWidth(), align),
                        getOriginY(actor.getHeight(), align));
}

void UncivTooltipBase::addTooltip(gdx::Actor& actor,
                                  const std::string& text,
                                  float size,
                                  bool always,
                                  int targetAlign,
                                  int tipAlign,
                                  bool hideIcons,
                                  std::function<std::string()> dynamicTextProvider) {
    removeTooltips(actor);

    if (!(always || GUI::keyboardAvailable()) || text.empty()) {
        return;
    }

    const auto extHooks = extensions::getScene2dExtensionsHooks();
    const auto tipHooks = currentHooks();

    models::skins::SkinStrings* skinStrings =
        extHooks.getSkinStrings ? extHooks.getSkinStrings() : nullptr;

    const gdx::Color labelColor =
        skinStrings != nullptr ? skinStrings->skinConfig.baseColor
                               : extensions::colorFromHex(0x334d80);

    std::shared_ptr<gdx::Label> label;
    if (hideIcons) {
        label = extensions::toLabel(text, labelColor, 38, gdx::Align::left, true);
    } else if (tipHooks.createColorMarkupLabel) {
        label = tipHooks.createColorMarkupLabel(text, labelColor, 38);
    } else {
        label = std::make_shared<widgets::ColorMarkupLabel>(text, labelColor, gdx::Color::WHITE, 38);
    }
    if (!label) {
        label = extensions::toLabel(text, labelColor, 38, gdx::Align::left, hideIcons);
    }
    label->setAlignment(gdx::Align::center);

    std::shared_ptr<gdx::Drawable> background;
    if (skinStrings != nullptr) {
        background = skinStrings->getUiBackground(
            "General/Tooltip",
            models::skins::SkinStrings::roundedEdgeRectangleShape,
            gdx::Color::LIGHT_GRAY);
    }
    if (!background) {
        background = std::make_shared<gdx::ColorDrawable>(gdx::Color::LIGHT_GRAY);
    }

    // Fine-tuned vertical padding so both single capitals and longer text look centered.
    const bool hasDescender = (text.find_first_of(",;gjpqy") != std::string::npos);
    const float skewPadDescenders = hasDescender ? 0.0f : 2.5f;
    const float horizontalPad = (text.size() > 1) ? 10.0f : 6.0f;
    background->setPadding(
        4.0f + skewPadDescenders, horizontalPad, 8.0f - skewPadDescenders, horizontalPad);

    auto labelWithBackground = std::make_shared<TooltipContainer>(label);
    labelWithBackground->setBackground(std::move(background));
    // Transform must be enabled so setScale applies during rendering.
    labelWithBackground->setTransform(true);

    std::function<std::optional<gdx::Vector2>()> contentRefresher;
    if (dynamicTextProvider) {
        contentRefresher = [provider = std::move(dynamicTextProvider),
                            hideIcons,
                            label,
                            labelColor,
                            labelWithBackground,
                            size]() -> std::optional<gdx::Vector2> {
            const std::string newText = provider();
            if (hideIcons) {
                label->setText(models::translations::tr(newText));
            } else {
                const auto hooks = currentHooks();
                if (hooks.prepareColorMarkupText) {
                    label->setText(
                        hooks.prepareColorMarkupText(newText, labelColor, gdx::Color::WHITE));
                } else {
                    label->setText(
                        widgets::ColorMarkupLabel::prepareText(newText, labelColor, gdx::Color::WHITE));
                }
            }
            return scaleContainerAndGetSize(*labelWithBackground, newText, size);
        };
    }

    const gdx::Vector2 forcedSize = scaleContainerAndGetSize(*labelWithBackground, text, size);
    const gdx::Vector2 offset(-getMultiRowSize(text, size) / 4.0f, size / 4.0f);

    actor.addListener(std::make_shared<UncivTooltip<TooltipContainer>>(
        &actor,
        std::move(labelWithBackground),
        targetAlign,
        tipAlign,
        offset,
        true,
        forcedSize,
        std::move(contentRefresher)));
}

void UncivTooltipBase::removeTooltips(gdx::Actor& actor) {
    std::vector<std::shared_ptr<gdx::EventListener>> tipsToRemove;
    for (const auto& listener : actor.getListeners()) {
        if (auto* tip = dynamic_cast<UncivTooltipBase*>(listener.get())) {
            tip->hide(true);
            tipsToRemove.push_back(listener);
        }
    }
    for (const auto& listener : tipsToRemove) {
        actor.removeListener(listener);
    }

    auto* group = dynamic_cast<gdx::Group*>(&actor);
    if (group == nullptr) {
        return;
    }
    std::vector<gdx::Actor*> indicatorsToRemove;
    for (const auto& child : group->getChildren()) {
        if (child && child->getName() == kAnimatedMenuIndicatorAndroid) {
            indicatorsToRemove.push_back(child.get());
        }
    }
    for (gdx::Actor* indicator : indicatorsToRemove) {
        indicator->remove();
    }
}

void UncivTooltipBase::addTooltip(gdx::Actor& actor, char ch, float size) {
    const char resolved =
        (ch == 'I' || ch == 'i')
            ? 'i'
            : static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    addTooltip(actor, std::string(1, resolved), size);
}

void UncivTooltipBase::addTooltip(gdx::Actor& actor,
                                  input::KeyboardBinding binding,
                                  float size) {
    auto getText = [binding]() -> std::string {
        const auto hooks = currentHooks();
        if (hooks.keyboardBindingToString) {
            return models::translations::tr(hooks.keyboardBindingToString(binding));
        }
        return models::translations::tr(input::KeyboardBindings::getGlobal(binding).toString());
    };
    addTooltip(actor, getText(), size, false, gdx::Align::topRight, gdx::Align::top,
               false, getText);
}

void UncivTooltipBase::addTooltipForKey(gdx::Actor& actor,
                                        const std::string& keyDisplay,
                                        bool isUnknown,
                                        float size) {
    if (!isUnknown) {
        addTooltip(actor, models::translations::tr(keyDisplay), size);
    }
}

} // namespace unciv::ui::components
