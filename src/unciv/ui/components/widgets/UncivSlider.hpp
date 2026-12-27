#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/Constants.hpp"
#include "unciv/models/UncivSound.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/ui/components/widgets/IconCircleGroup.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace unciv::ui::components::widgets {

/**
 * Extended `gdx::Slider` with step +/- buttons, animated value tip, scroll-pane focus guard,
 * snap-to values with long-press toggle, and manual numeric entry via popup.
 *
 * Mirrors `com.unciv.ui.components.widgets.UncivSlider` 1:1.
 */
class UncivSlider : public gdx::Table {
public:
    enum class TipType {
        None,
        Auto,
        Permanent
    };

    /**
     * Runtime hooks decoupling `UncivSlider` from `BaseScreen.skin`, `SoundPlayer`,
     * `ActivationExtensions`, and `AskNumberPopup`.
     */
    struct RuntimeHooks {
        /** Mirrors `BaseScreen.skin`. */
        std::function<const gdx::Skin*()> getSkin;
        /** Mirrors `SoundPlayer.play(sound)`. */
        std::function<void(const models::UncivSound& sound)> playSound;
        /** Mirrors `actor.onActivation(Longpress, noEquivalence=true, allowEventPropagation=false, halfTapSquareSize, action)`. */
        std::function<void(gdx::Actor& actor, float halfTapSquareSize, std::function<void()> action)>
            bindLongPress;
        /** Mirrors `actor.onActivation(sound, action)`. */
        std::function<void(gdx::Actor& actor, const models::UncivSound& sound, std::function<void()> action)>
            bindTapActivation;
        /** Mirrors `actor.clearActivationActions(ActivationTypes.Tap)`. */
        std::function<void(gdx::Actor& actor)> clearTapActivation;
        /** Mirrors `AskNumberPopup(stage, editLabel, defaultValue, bounds, onOk).open(true)`. */
        std::function<void(gdx::Stage* stage,
                           const std::string& label,
                           int defaultValue,
                           int minBound,
                           int maxBound,
                           std::function<void(int)> onOk)>
            openAskNumberPopup;
    };

    // Geometry and timing constants matching upstream companion object.
    static constexpr int plusMinusFontSize = Constants::defaultFontSize;
    static constexpr float plusMinusCircleSize = 20.0f;
    static constexpr float padding = 5.0f;
    static constexpr float hideDelay = 3.0f;
    static constexpr float tipAnimationDuration = 0.2f;

    /** Formats a `[0..1]` fraction as an integer percentage string (for `getTipText`). */
    static std::string formatPercent(float value);

    /**
     * Internal Slider subclass tracking `stepSize`, `isDragging`, and snap-to values
     * (extending `gdx::Slider` without modifying `src/gdx/Scene2D.hpp`).
     */
    class SnappingSlider : public gdx::Slider {
    public:
        SnappingSlider(float minVal, float maxVal, float stepSize, bool vertical);

        float getStepSizeValue() const noexcept { return stepSize_; }
        void setStepSizeValue(float newStep);

        bool isDragging() const noexcept { return dragging_; }
        void setDragging(bool dragging) noexcept { dragging_ = dragging; }

        void setSnapToValues(float threshold, const std::vector<float>& values);
        void clearSnapToValues();

        /** Sets value applying snap-to-values (unless Shift is pressed) and step quantization. */
        bool setValueWithSnap(float newValue);

    private:
        float applySnap(float rawValue) const;

        float stepSize_ = 0.1f;
        bool dragging_ = false;
        std::vector<float> snapValues_;
        float snapThreshold_ = 0.0f;
    };

    UncivSlider(float minVal,
                float maxVal,
                float step,
                bool vertical = false,
                bool plusMinus = true,
                float initial = 0.0f,
                models::UncivSound sound = models::UncivSound::Slider,
                TipType tipType = TipType::Permanent,
                std::function<std::string(float)> getTipText = nullptr,
                std::function<void(float)> onChange = nullptr);
    ~UncivSlider() override = default;

    // Snap-to-values API
    bool isSnapEnabled() const noexcept;
    void setSnapEnabled(bool value);
    void setSnapToValues(float threshold,
                         const std::vector<float>& values,
                         std::optional<std::string> editLabel = std::nullopt);

    // Compatibility with LibGDX Slider API
    float getMinValue() const noexcept { return slider_->getMinValue(); }
    float getMaxValue() const noexcept { return slider_->getMaxValue(); }

    float getValue() const noexcept { return slider_->getValue(); }
    void setValue(float newValue);

    float getStepSize() const noexcept { return slider_->getStepSizeValue(); }
    void setStepSize(float newStep);

    bool isDragging() const noexcept { return slider_->isDragging(); }

    bool isDisabled() const noexcept { return slider_->isDisabled(); }
    void setDisabled(bool value);

    /** Sets the range of this slider and updates +/- button enabled state. */
    void setRange(float minVal, float maxVal);

    void act(float delta) override;

    const std::shared_ptr<SnappingSlider>& getSlider() const noexcept { return slider_; }
    const std::shared_ptr<IconCircleGroup<gdx::Label>>& getMinusButton() const noexcept {
        return minusButton_;
    }
    const std::shared_ptr<IconCircleGroup<gdx::Label>>& getPlusButton() const noexcept {
        return plusButton_;
    }
    const std::shared_ptr<gdx::Label>& getTipLabel() const noexcept { return tipLabel_; }
    const std::shared_ptr<gdx::Container>& getTipContainer() const noexcept { return tipContainer_; }

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    class SliderChangeListener;
    class SliderDragListener;

    void addToValue(float delta);
    void valueChanged();
    std::string formatDefaultTip(float value) const;
    void setTipText();
    bool showSnapDisabled() const noexcept;
    void setButtonEnabled(IconCircleGroup<gdx::Label>& button, bool enabled);
    void setPlusMinusEnabled();
    void stepChanged();

    void killScrollPanes();
    void resurrectScrollPanes();

    void showTip();
    void hideTip();
    void setEditable(bool onOff);
    bool isEditable() const noexcept;
    void setValueExact(float newValue);
    float getHalfTapSize(const gdx::Stage* st) const;
    static gdx::Color getSkinColor(const std::string& name, const gdx::Color& fallback);

    TipType tipType_ = TipType::Permanent;
    std::function<std::string(float)> getTipText_;
    std::function<void(float)> onChange_;
    models::UncivSound sound_;

    std::shared_ptr<SnappingSlider> slider_;
    std::shared_ptr<IconCircleGroup<gdx::Label>> minusButton_;
    std::shared_ptr<IconCircleGroup<gdx::Label>> plusButton_;
    std::shared_ptr<gdx::Label> tipLabel_;
    std::shared_ptr<gdx::Container> tipContainer_;

    // Frame-driven timer replacing LibGDX Timer.Task for cross-platform deterministic timing.
    bool tipHideScheduled_ = false;
    float tipHideRemaining_ = 0.0f;

    std::optional<std::vector<float>> snapToValues_;
    float snapThreshold_ = 0.0f;
    bool snapEnabledField_ = true;

    models::metadata::DecimalFormat tipFormat_;
    bool hasFocus_ = false;
    bool blockListener_ = false;

    gdx::Color buttonCircleColorDefault_;
    gdx::Color buttonCircleColorDisabled_;
    gdx::Color buttonCircleColorSnapDisabled_;

    std::optional<std::string> editLabel_;
    std::shared_ptr<gdx::EventListener> tipClickListener_;

    std::unordered_map<gdx::ScrollPane*, std::vector<std::shared_ptr<gdx::EventListener>>>
        killedListeners_;
};

} // namespace unciv::ui::components::widgets
