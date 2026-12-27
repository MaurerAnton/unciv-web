#include "unciv/ui/components/widgets/UncivSlider.hpp"

#include "gdx/Gdx.hpp"
#include "gdx/Input.hpp"
#include "gdx/Math.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <mutex>
#include <utility>

namespace unciv::ui::components::widgets {

namespace {

std::mutex& uncivSliderHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

UncivSlider::RuntimeHooks& uncivSliderHooksSlot() {
    static UncivSlider::RuntimeHooks hooks;
    return hooks;
}

bool isShiftKeyPressed() {
    if (!gdx::Gdx::isInitialized()) return false;
    const auto& input = gdx::Gdx::input();
    return input.isKeyPressed(gdx::Input::Keys::SHIFT_LEFT) ||
           input.isKeyPressed(gdx::Input::Keys::SHIFT_RIGHT);
}

void playSliderSound(const models::UncivSound& sound) {
    const auto hooks = UncivSlider::getRuntimeHooks();
    if (hooks.playSound) {
        hooks.playSound(sound);
    }
}

// U+270F PENCIL in UTF-8: 0xE2 0x9C 0x8F (matches Fonts.pencil)
constexpr const char* kPencilUtf8 = "\xE2\x9C\x8F";

} // namespace

// --- SnappingSlider ---

UncivSlider::SnappingSlider::SnappingSlider(float minVal,
                                            float maxVal,
                                            float stepSize,
                                            bool vertical)
    : gdx::Slider(minVal, maxVal, stepSize, vertical),
      stepSize_(stepSize > 0.0f ? stepSize : 0.01f) {}

void UncivSlider::SnappingSlider::setStepSizeValue(float newStep) {
    if (newStep > 0.0f) {
        stepSize_ = newStep;
    }
}

void UncivSlider::SnappingSlider::setSnapToValues(float threshold,
                                                  const std::vector<float>& values) {
    snapThreshold_ = threshold;
    snapValues_ = values;
}

void UncivSlider::SnappingSlider::clearSnapToValues() {
    snapThreshold_ = 0.0f;
    snapValues_.clear();
}

float UncivSlider::SnappingSlider::applySnap(float rawValue) const {
    if (snapValues_.empty() || isShiftKeyPressed()) {
        return rawValue;
    }
    float bestDiff = -1.0f;
    float bestValue = rawValue;
    for (float snapVal : snapValues_) {
        if (std::isnan(snapVal)) continue;
        const float diff = std::fabs(rawValue - snapVal);
        if (diff <= snapThreshold_) {
            if (bestDiff < 0.0f || diff < bestDiff) {
                bestDiff = diff;
                bestValue = snapVal;
            }
        }
    }
    return bestValue;
}

bool UncivSlider::SnappingSlider::setValueWithSnap(float newValue) {
    const float snapped = applySnap(newValue);
    const float minV = getMinValue();
    const float maxV = getMaxValue();
    float clamped = gdx::MathUtils::clamp(snapped, minV, maxV);
    if (stepSize_ > 0.0f && snapValues_.empty()) {
        clamped = minV + std::round((clamped - minV) / stepSize_) * stepSize_;
        clamped = gdx::MathUtils::clamp(clamped, minV, maxV);
    }
    // Delegate to base gdx::Slider::setValue; if stepSize_ differs from base step,
    // adjust directly via range & base quantization.
    return gdx::Slider::setValue(clamped);
}

// --- Internal Listeners ---

class UncivSlider::SliderChangeListener final : public gdx::ChangeListener {
public:
    explicit SliderChangeListener(UncivSlider* owner) : owner_(owner) {}

    void changed(gdx::ChangeEvent&, gdx::Actor*) override {
        if (owner_ == nullptr || owner_->blockListener_) return;
        if (owner_->slider_->isDragging() != owner_->hasFocus_) {
            owner_->hasFocus_ = owner_->slider_->isDragging();
            if (owner_->hasFocus_) {
                owner_->killScrollPanes();
            } else {
                owner_->resurrectScrollPanes();
            }
        }
        owner_->valueChanged();
        if (owner_->onChange_) {
            owner_->onChange_(owner_->slider_->getValue());
        }
        playSliderSound(owner_->sound_);
    }

private:
    UncivSlider* owner_ = nullptr;
};

class UncivSlider::SliderDragListener final : public gdx::InputListener {
public:
    explicit SliderDragListener(UncivSlider* owner) : owner_(owner) {}

    bool touchDown(gdx::InputEvent&, float, float, int, int) override {
        if (owner_ == nullptr || owner_->isDisabled()) return false;
        owner_->slider_->setDragging(true);
        return true;
    }

    void touchUp(gdx::InputEvent&, float, float, int, int) override {
        if (owner_ == nullptr) return;
        if (owner_->slider_->isDragging()) {
            owner_->slider_->setDragging(false);
            if (owner_->hasFocus_) {
                owner_->hasFocus_ = false;
                owner_->resurrectScrollPanes();
            }
        }
    }

private:
    UncivSlider* owner_ = nullptr;
};

// --- UncivSlider static methods ---

void UncivSlider::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(uncivSliderHooksMutex());
    uncivSliderHooksSlot() = std::move(hooks);
}

UncivSlider::RuntimeHooks UncivSlider::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(uncivSliderHooksMutex());
    return uncivSliderHooksSlot();
}

void UncivSlider::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(uncivSliderHooksMutex());
    uncivSliderHooksSlot() = RuntimeHooks{};
}

std::string UncivSlider::formatPercent(float value) {
    return models::translations::tr(static_cast<int>(value * 100.0f + 0.5f)) + "%";
}

gdx::Color UncivSlider::getSkinColor(const std::string& name, const gdx::Color& fallback) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getSkin) {
        if (const gdx::Skin* skin = hooks.getSkin()) {
            auto it = skin->colors.find(name);
            if (it != skin->colors.end()) {
                return it->second;
            }
        }
    }
    return fallback;
}

// --- UncivSlider constructor & methods ---

UncivSlider::UncivSlider(float minVal,
                         float maxVal,
                         float step,
                         bool vertical,
                         bool plusMinus,
                         float initial,
                         models::UncivSound sound,
                         TipType tipType,
                         std::function<std::string(float)> getTipText,
                         std::function<void(float)> onChange)
    : gdx::Table(),
      tipType_(tipType),
      getTipText_(std::move(getTipText)),
      onChange_(std::move(onChange)),
      sound_(std::move(sound)),
      slider_(std::make_shared<SnappingSlider>(minVal, maxVal, step, vertical)),
      buttonCircleColorDefault_(getSkinColor("color", gdx::Color(0.2f, 0.3f, 0.5f, 1.0f))),
      buttonCircleColorDisabled_(getSkinColor("disabled", gdx::Color::GRAY)),
      buttonCircleColorSnapDisabled_(getSkinColor("highlight", gdx::Color::GREEN)) {
    if (UncivGame::isCurrentInitialized()) {
        tipFormat_ = UncivGame::current().settings.getAndModifyCurrentNumberFormat(
            [](models::metadata::DecimalFormat& fmt) { fmt.groupingUsed = false; });
    } else {
        tipFormat_ = models::metadata::DecimalFormat::forLocale(
            models::metadata::Locale::getDefault());
        tipFormat_.groupingUsed = false;
    }

    gdx::Label::LabelStyle tipStyle;
    tipStyle.fontColor = gdx::Color::LIGHT_GRAY;
    tipLabel_ = std::make_shared<gdx::Label>("", std::move(tipStyle));
    tipLabel_->setOrigin(gdx::Align::center);

    tipContainer_ = std::make_shared<gdx::Container>(tipLabel_);
    tipContainer_->setTouchable(gdx::Touchable::disabled);

    stepChanged(); // Initialize tip formatting

    auto addPlusOrMinusButton =
        [this, vertical, plusMinus](const std::string& text,
                                    bool isMinus,
                                    std::function<void()> onClickCb)
        -> std::shared_ptr<IconCircleGroup<gdx::Label>> {
        if (!plusMinus) return nullptr;
        if (vertical && !isMinus) row();

        gdx::Label::LabelStyle ls;
        ls.fontColor = gdx::Color::WHITE;
        auto lbl = std::make_shared<gdx::Label>(models::translations::tr(text), std::move(ls));
        lbl->setAlignment(gdx::Align::center);

        auto button = std::make_shared<IconCircleGroup<gdx::Label>>(
            plusMinusCircleSize, std::move(lbl), true, buttonCircleColorDefault_);
        button->addListener(std::make_shared<gdx::ClickListener>([onClickCb = std::move(onClickCb)]() {
            playSliderSound(models::UncivSound::Click);
            if (onClickCb) onClickCb();
        }));

        gdx::Cell& cell = add(button);
        if (isMinus) {
            if (vertical) cell.padBottom(padding);
            else cell.padLeft(padding);
        } else {
            if (vertical) cell.padTop(padding);
            else cell.padRight(padding);
        }
        if (vertical && isMinus) row();
        return button;
    };

    minusButton_ = addPlusOrMinusButton("-", true, [this]() { addToValue(-getStepSize()); });
    add(slider_).pad(padding).fillY().growX();
    plusButton_ = addPlusOrMinusButton("+", false, [this]() { addToValue(getStepSize()); });
    row();

    setValue(initial); // Set initial value late so tooltip can work with layout

    // Add listeners late so initial value setting is silent.
    slider_->addListener(std::make_shared<SliderDragListener>(this));
    slider_->addListener(std::make_shared<SliderChangeListener>(this));
}

bool UncivSlider::isSnapEnabled() const noexcept {
    return snapEnabledField_ && snapToValues_.has_value();
}

void UncivSlider::setSnapEnabled(bool value) {
    if (!snapToValues_.has_value()) return;
    snapEnabledField_ = value;
    if (value) {
        slider_->setSnapToValues(snapThreshold_, *snapToValues_);
    } else {
        slider_->clearSnapToValues();
    }
    setPlusMinusEnabled();
}

void UncivSlider::setSnapToValues(float threshold,
                                  const std::vector<float>& values,
                                  std::optional<std::string> editLabel) {
    snapToValues_ = values;
    snapThreshold_ = threshold;
    editLabel_ = std::move(editLabel);
    if (isSnapEnabled()) {
        slider_->setSnapToValues(threshold, values);
        const RuntimeHooks hooks = getRuntimeHooks();
        if (hooks.bindLongPress) {
            hooks.bindLongPress(*this, getHalfTapSize(getStage()), [this]() {
                setSnapEnabled(!isSnapEnabled());
            });
        }
        setEditable(true);
    }
}

void UncivSlider::setValue(float newValue) {
    blockListener_ = true;
    slider_->setValueWithSnap(newValue);
    blockListener_ = false;
    valueChanged();
}

void UncivSlider::setStepSize(float newStep) {
    slider_->setStepSizeValue(newStep);
    stepChanged();
}

void UncivSlider::setDisabled(bool value) {
    slider_->setDisabled(value);
    setPlusMinusEnabled();
}

void UncivSlider::setRange(float minVal, float maxVal) {
    slider_->setRange(minVal, maxVal);
    setPlusMinusEnabled();
}

void UncivSlider::act(float delta) {
    gdx::Table::act(delta);
    if (tipHideScheduled_) {
        tipHideRemaining_ -= delta;
        if (tipHideRemaining_ <= 0.0f) {
            tipHideScheduled_ = false;
            tipHideRemaining_ = 0.0f;
            hideTip();
        }
    }
}

void UncivSlider::addToValue(float delta) {
    if (!isSnapEnabled() || isShiftKeyPressed()) {
        setValue(getValue() + delta);
        if (onChange_) onChange_(getValue());
        return;
    }

    const auto& snaps = *snapToValues_;
    float bestDiff = -1.0f;
    int bestIndex = -1;
    const float curValue = getValue();
    for (int i = 0; i < static_cast<int>(snaps.size()); ++i) {
        const float diff = std::fabs(curValue - snaps[static_cast<std::size_t>(i)]);
        if (diff <= snapThreshold_) {
            if (bestIndex == -1 || diff < bestDiff) {
                bestDiff = diff;
                bestIndex = i;
            }
        }
    }
    const int dir = (delta > 0.0f) ? 1 : ((delta < 0.0f) ? -1 : 0);
    bestIndex += dir;
    if (bestIndex < 0 || bestIndex >= static_cast<int>(snaps.size())) return;
    setValue(snaps[static_cast<std::size_t>(bestIndex)]);
    if (onChange_) onChange_(getValue());
}

void UncivSlider::valueChanged() {
    setTipText();
    switch (tipType_) {
        case TipType::None:
            break;
        case TipType::Auto:
            if (!tipHideScheduled_) {
                showTip();
            }
            tipHideScheduled_ = true;
            tipHideRemaining_ = hideDelay;
            break;
        case TipType::Permanent:
            showTip();
            break;
    }
    setPlusMinusEnabled();
}

std::string UncivSlider::formatDefaultTip(float value) const {
    return tipFormat_.format(static_cast<double>(value));
}

void UncivSlider::setTipText() {
    if (tipType_ == TipType::None) return;
    std::string formatted = getTipText_ ? getTipText_(slider_->getValue())
                                        : formatDefaultTip(slider_->getValue());
    if (isEditable()) {
        formatted.append(" ");
        formatted.append(kPencilUtf8);
    }
    tipLabel_->setText(std::move(formatted));
}

bool UncivSlider::showSnapDisabled() const noexcept {
    return !isSnapEnabled() && snapToValues_.has_value();
}

void UncivSlider::setButtonEnabled(IconCircleGroup<gdx::Label>& button, bool enabled) {
    button.setTouchable(enabled ? gdx::Touchable::enabled : gdx::Touchable::disabled);
    if (button.circle) {
        if (!enabled) {
            button.circle->setColor(buttonCircleColorDisabled_);
        } else if (showSnapDisabled()) {
            button.circle->setColor(buttonCircleColorSnapDisabled_);
        } else {
            button.circle->setColor(buttonCircleColorDefault_);
        }
    }
}

void UncivSlider::setPlusMinusEnabled() {
    if (minusButton_) {
        setButtonEnabled(*minusButton_, slider_->getValue() > slider_->getMinValue() && !isDisabled());
    }
    if (plusButton_) {
        setButtonEnabled(*plusButton_, slider_->getValue() < slider_->getMaxValue() && !isDisabled());
    }
}

void UncivSlider::stepChanged() {
    const float s = getStepSize();
    int fractionDigits = 3;
    if (s > 0.99f) fractionDigits = 0;
    else if (s > 0.099f) fractionDigits = 1;
    else if (s > 0.0099f) fractionDigits = 2;
    tipFormat_.minimumFractionDigits = fractionDigits;
    tipFormat_.maximumFractionDigits = fractionDigits;
    if (tipType_ != TipType::None && !getTipText_) {
        setTipText();
    }
}

void UncivSlider::killScrollPanes() {
    gdx::Group* widget = this;
    while (widget->getParent() != nullptr) {
        widget = widget->getParent();
        auto* scrollPane = dynamic_cast<gdx::ScrollPane*>(widget);
        if (scrollPane == nullptr) continue;
        if (!scrollPane->getListeners().empty()) {
            killedListeners_[scrollPane] = scrollPane->getListeners();
        }
        scrollPane->clearListeners();
    }
}

void UncivSlider::resurrectScrollPanes() {
    gdx::Group* widget = this;
    while (widget->getParent() != nullptr) {
        widget = widget->getParent();
        auto* scrollPane = dynamic_cast<gdx::ScrollPane*>(widget);
        if (scrollPane == nullptr) continue;
        auto it = killedListeners_.find(scrollPane);
        if (it != killedListeners_.end()) {
            for (const auto& listener : it->second) {
                scrollPane->addListener(listener);
            }
            killedListeners_.erase(it);
        }
    }
}

void UncivSlider::showTip() {
    if (tipContainer_->getParent() != nullptr) return;
    setEditable(true);
    tipContainer_->pack();
    if (needsLayout_) pack();

    // Mirrors `slider.localToParentCoordinates(Vector2(slider.width / 2, slider.height))`
    const float posX = slider_->getX() + slider_->getWidth() * 0.5f;
    const float posY = slider_->getY() + slider_->getHeight();

    tipContainer_->setOrigin(gdx::Align::bottom);
    tipContainer_->setPosition(posX, posY, gdx::Align::bottom);
    tipContainer_->setTransform(true);
    tipContainer_->getColor().a = 0.2f;
    tipContainer_->setScale(0.05f);

    addActor(tipContainer_);
    tipContainer_->addAction(gdx::Actions::parallel({
        gdx::Actions::fadeIn(tipAnimationDuration),
        gdx::Actions::scaleTo(1.0f, 1.0f, 0.2f)
    }));
}

void UncivSlider::hideTip() {
    setEditable(false);
    tipContainer_->addAction(gdx::Actions::sequence({
        gdx::Actions::parallel({
            gdx::Actions::alpha(0.2f, 0.2f),
            gdx::Actions::scaleTo(0.05f, 0.05f, 0.2f)
        }),
        gdx::Actions::removeActor()
    }));
}

void UncivSlider::setEditable(bool onOff) {
    tipContainer_->setTouchable(gdx::Touchable::disabled);
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.clearTapActivation) {
        hooks.clearTapActivation(*tipContainer_);
    } else if (tipClickListener_) {
        tipContainer_->removeListener(tipClickListener_);
        tipClickListener_.reset();
    }

    if (!onOff || !editLabel_.has_value()) return;
    tipContainer_->setTouchable(gdx::Touchable::enabled);

    auto onActivate = [this]() {
        const RuntimeHooks curHooks = getRuntimeHooks();
        if (curHooks.openAskNumberPopup && editLabel_.has_value()) {
            curHooks.openAskNumberPopup(
                getStage(),
                *editLabel_,
                static_cast<int>(std::lround(getValue())),
                static_cast<int>(getMinValue()),
                static_cast<int>(getMaxValue()),
                [this](int entered) { setValueExact(static_cast<float>(entered)); });
        }
    };

    if (hooks.bindTapActivation) {
        hooks.bindTapActivation(*tipContainer_, models::UncivSound::Silent, std::move(onActivate));
    } else {
        tipClickListener_ = std::make_shared<gdx::ClickListener>(std::move(onActivate));
        tipContainer_->addListener(tipClickListener_);
    }
    setTipText();
}

bool UncivSlider::isEditable() const noexcept {
    return tipContainer_ && tipContainer_->getTouchable() == gdx::Touchable::enabled;
}

void UncivSlider::setValueExact(float newValue) {
    const float oldStep = getStepSize();
    slider_->setStepSizeValue(0.001f);
    try {
        setValue(newValue);
    } catch (...) {
        slider_->setStepSizeValue(oldStep);
        throw;
    }
    slider_->setStepSizeValue(oldStep);
}

float UncivSlider::getHalfTapSize(const gdx::Stage* st) const {
    if (st == nullptr || !gdx::Gdx::isInitialized()) return 2.0f;
    const int screenW = gdx::Gdx::graphics().getWidth();
    if (screenW <= 0) return 2.0f;
    return 4.0f * gdx::Gdx::graphics().getDensity() * st->getWidth() /
           static_cast<float>(screenW);
}

} // namespace unciv::ui::components::widgets
