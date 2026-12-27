#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/ui/popups/Popup.hpp"

#include <functional>
#include <memory>
#include <string>

namespace unciv::ui::popups {

/**
 * Simple class for showing a prompt for a string to the user.
 *
 * Mirrors `com.unciv.ui.popups.AskTextPopup` 1:1.
 */
class AskTextPopup : public Popup {
public:
    /** Characters filtered out by the embedded text field filter. */
    const std::string illegalChars = "[]{}\"\\<>";

    /**
     * Constructs an `AskTextPopup` on [screen].
     *
     * @param screen     The previous screen the user was on.
     * @param label      A line of text shown to the user.
     * @param icon       Icon at the top (should have size 80f); if `nullptr`, defaults to pencil icon in 80f circle.
     * @param defaultText The text that should be in the prompt at the start.
     * @param errorText  Text shown when an error is detected.
     * @param maxLength  The maximal amount of characters the user may input.
     * @param validate   Function returning `true` when valid input is entered, `false` otherwise.
     * @param actionOnOk Lambda executed after pressing 'OK' with the entered text.
     */
    explicit AskTextPopup(
        screens::basescreen::BaseScreen& screen,
        const std::string& label = "Please enter some text",
        std::shared_ptr<gdx::Group> icon = nullptr,
        const std::string& defaultText = "",
        const std::string& errorText = "Invalid input! Please enter a different string.",
        int maxLength = 32,
        std::function<bool(const std::string&)> validate = {},
        std::function<void(const std::string&)> actionOnOk = {});

    /** Stage-based overload mirroring the `BaseScreen` constructor directly on a `gdx::Stage`. */
    explicit AskTextPopup(
        gdx::Stage& stageToShowOn,
        const std::string& label = "Please enter some text",
        std::shared_ptr<gdx::Group> icon = nullptr,
        const std::string& defaultText = "",
        const std::string& errorText = "Invalid input! Please enter a different string.",
        int maxLength = 32,
        std::function<bool(const std::string&)> validate = {},
        std::function<void(const std::string&)> actionOnOk = {});

    ~AskTextPopup() override = default;

    /** Creates the default 80f circled charcoal pencil icon. */
    static std::shared_ptr<gdx::Group> defaultIcon();

private:
    void initialize(const std::string& label,
                    std::shared_ptr<gdx::Group> icon,
                    const std::string& defaultText,
                    const std::string& errorText,
                    int maxLength,
                    std::function<bool(const std::string&)> validate,
                    std::function<void(const std::string&)> actionOnOk);
};

} // namespace unciv::ui::popups
