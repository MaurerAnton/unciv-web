#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/ui/components/widgets/IconCircleGroup.hpp"
#include "unciv/ui/popups/Popup.hpp"

#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace unciv::ui::popups {

/** Inclusive integer range mirroring Kotlin `IntRange(first, last)`. */
struct AskNumberPopupIntRange {
    int first = (std::numeric_limits<int>::min)();
    int last = (std::numeric_limits<int>::max)();

    constexpr AskNumberPopupIntRange() = default;
    constexpr AskNumberPopupIntRange(int startInclusive, int endInclusive)
        : first(startInclusive), last(endInclusive) {}

    constexpr bool isEmpty() const noexcept { return first > last; }
    constexpr bool contains(int value) const noexcept { return value >= first && value <= last; }
    int coerceIn(int value) const;
    int coerceIn64(std::int64_t value) const;
};

/**
 * Simple class for showing a prompt for an integer to the user.
 *
 * Mirrors `com.unciv.ui.popups.AskNumberPopup` 1:1.
 */
class AskNumberPopup : public Popup {
public:
    using IntRange = AskNumberPopupIntRange;

    /**
     * Constructs an `AskNumberPopup` on [stageToShowOn].
     *
     * @param stageToShowOn The stage of the previous screen the user was on.
     * @param label         A line of text shown to the user.
     * @param icon          Icon at the top (should have size 80f); if `nullptr`, defaults to 80f circled charcoal pencil.
     * @param defaultValue  The number in the prompt at the start.
     * @param amountButtons Buttons that when clicked add/subtract these amounts to the number.
     * @param bounds        The inclusive bounds in which the number must lie. Defaults to `[INT_MIN, INT_MAX]`.
     * @param errorText     Text shown when an error is detected.
     * @param validate      Function returning `true` when a valid input is detected.
     * @param actionOnOk    Lambda executed after pressing 'OK' with the entered integer.
     */
    AskNumberPopup(
        gdx::Stage& stageToShowOn,
        const std::string& label,
        std::shared_ptr<components::widgets::IconCircleGroup<gdx::Image>> icon = nullptr,
        std::optional<int> defaultValue = std::nullopt,
        std::vector<int> amountButtons = {},
        IntRange bounds = IntRange{},
        const std::string& errorText = "Invalid input! Please enter a valid number.",
        std::function<bool(int)> validate = {},
        std::function<void(int)> actionOnOk = {});

    AskNumberPopup(
        screens::basescreen::BaseScreen& screen,
        const std::string& label,
        std::shared_ptr<components::widgets::IconCircleGroup<gdx::Image>> icon = nullptr,
        std::optional<int> defaultValue = std::nullopt,
        std::vector<int> amountButtons = {},
        IntRange bounds = IntRange{},
        const std::string& errorText = "Invalid input! Please enter a valid number.",
        std::function<bool(int)> validate = {},
        std::function<void(int)> actionOnOk = {});

    ~AskNumberPopup() override = default;

    /** Creates the default 80f circled charcoal pencil icon. */
    static std::shared_ptr<components::widgets::IconCircleGroup<gdx::Image>> defaultIcon();

private:
    void initialize(const std::string& label,
                    std::shared_ptr<components::widgets::IconCircleGroup<gdx::Image>> icon,
                    std::optional<int> defaultValue,
                    const std::vector<int>& amountButtons,
                    IntRange bounds,
                    const std::string& errorText,
                    std::function<bool(int)> validate,
                    std::function<void(int)> actionOnOk);
};

} // namespace unciv::ui::popups
