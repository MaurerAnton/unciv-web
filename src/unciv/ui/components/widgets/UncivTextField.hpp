#pragma once

#include "gdx/Math.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/logic/event/Event.hpp"
#include "unciv/logic/event/EventBus.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/ui/components/widgets/TextFieldWithFixes.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace unciv::ui::components::widgets {

/**
 * Enhanced text field extending `TextFieldWithFixes` with:
 * - Automatic hint translation (`messageText = hint.tr()`)
 * - Keyboard focus change callback (`onFocusChange`)
 * - Automatic scrolling of an ascendant `gdx::ScrollPane` so the field stays visible
 * - Emergency popup fallback when obscured by an on-screen keyboard
 * - Specialized `Numeric` and `Integer` subclasses (defined after `UncivTextField`)
 *
 * Mirrors `com.unciv.ui.components.widgets.UncivTextField` 1:1.
 */
class UncivTextField : public TextFieldWithFixes {
public:
    class Numeric;
    class Integer;

    /** Optional hooks connecting `UncivTextField` to `BaseScreen.skin`, `UncivStage`, and `Popup`. */
    struct RuntimeHooks {
        /** Mirrors `BaseScreen.skin`. */
        std::function<const gdx::Skin*()> getSkin;
        /** Mirrors `(stage as? UncivStage)?.lastKnownVisibleArea`. */
        std::function<std::optional<gdx::Rectangle>(const gdx::Stage& stage)>
            getStageVisibleArea;
        /** Registers a callback for `UncivStage.VisibleAreaChanged` events. */
        std::function<void(logic::event::EventReceiver& receiver, std::function<void()> callback)>
            subscribeVisibleAreaChanged;
        /** Opens the emergency `TextfieldPopup` for `field`. */
        std::function<void(UncivTextField& field)> openEmergencyPopup;
    };

    UncivTextField(const std::string& hint,
                   const std::string& preEnteredText = "",
                   std::function<void(gdx::TextField&, bool)> onFocusChange = nullptr);
    ~UncivTextField() override = default;

    /**
     * Tries to scroll an ascendant `gdx::ScrollPane` so that this field is centered in the
     * visible area. Returns `true` if the field is visible after the operation.
     */
    bool scrollAscendantToTextField();

    /** Opens the fallback modal popup editing a cloned `TextFieldWithFixes`. */
    void openTextfieldPopup();

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    class UncivTextFieldFocusListener;
    class VisibleAreaChangedListener;

    static const gdx::Skin& activeSkin();

    bool isAndroid_ = false; // Mirrors upstream `private val isAndroid = false`
    std::function<void(gdx::TextField&, bool)> onFocusChange_;
};

/**
 * Specialization of `UncivTextField` for localized numbers (floating-point or integer).
 *
 * Defined after `UncivTextField`'s closing `};` for strict cross-platform C++20 compliance.
 * Mirrors `UncivTextField.Numeric` 1:1.
 */
class UncivTextField::Numeric : public UncivTextField {
public:
    Numeric(const std::string& hint,
            std::optional<double> initialValue,
            bool integerOnly = false,
            std::function<void(gdx::TextField&, bool)> onFocusChange = nullptr);
    ~Numeric() override = default;

    virtual std::optional<double> getValue() const;
    virtual void setValue(std::optional<double> value);

    /**
     * Deprecated direct text assignment mirroring Kotlin's `@Deprecated(..., DeprecationLevel.ERROR)`.
     * Kept functional because base construction may call `setText`.
     */
    [[deprecated("Don't assign text on a numeric UncivTextField! Use setValue() instead.")]]
    void setText(std::string str) override;

protected:
    void setNumericText(std::optional<double> value);

private:
    models::metadata::DecimalFormat formatter_;
    bool integerOnly_ = false;
    char thousandsChar_ = ',';
    char minusChar_ = '-';
    std::string allowedSymbols_;
};

/**
 * Specialization of `UncivTextField::Numeric` for 32-bit integers (`maxLength = 11`).
 *
 * Mirrors `UncivTextField.Integer` 1:1.
 */
class UncivTextField::Integer : public UncivTextField::Numeric {
public:
    Integer(const std::string& hint,
            std::optional<int> initialValue,
            std::function<void(gdx::TextField&, bool)> onFocusChange = nullptr);
    ~Integer() override = default;

    std::optional<int> getIntValue() const;
    void setIntValue(std::optional<int> value);
};

} // namespace unciv::ui::components::widgets
