#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/ui/popups/Popup.hpp"

#include <functional>
#include <memory>
#include <string>

namespace unciv::ui::popups {

/**
 * Variant of `Popup` pre-populated with one label, plus confirm and cancel buttons.
 *
 * Mirrors `com.unciv.ui.popups.ConfirmPopup` 1:1.
 */
class ConfirmPopup : public Popup {
public:
    /**
     * @param stageToShowOn     Parent `Stage`, see `Popup::stageToShowOn`.
     * @param question          The text for the label.
     * @param confirmText       The text for the "Confirm" button.
     * @param isConfirmPositive If the action is positive (e.g. buy) vs negative (e.g. delete), default false.
     * @param restoreDefault    Lambda executed when "Cancel" is chosen.
     * @param action            Lambda executed when "Confirm" is chosen.
     */
    ConfirmPopup(gdx::Stage& stageToShowOn,
                 const std::string& question,
                 const std::string& confirmText,
                 bool isConfirmPositive = false,
                 std::function<void()> restoreDefault = {},
                 std::function<void()> action = {});

    ConfirmPopup(gdx::Stage& stageToShowOn,
                 const std::string& question,
                 const std::string& confirmText,
                 std::function<void()> action);

    ConfirmPopup(screens::basescreen::BaseScreen& screen,
                 const std::string& question,
                 const std::string& confirmText,
                 bool isConfirmPositive = false,
                 std::function<void()> restoreDefault = {},
                 std::function<void()> action = {});

    ConfirmPopup(screens::basescreen::BaseScreen& screen,
                 const std::string& question,
                 const std::string& confirmText,
                 std::function<void()> action);

    ~ConfirmPopup() override = default;

    /** The `Label` created for parameter `question`, exposed for optional layout tweaking. */
    const std::shared_ptr<gdx::Label>& getPromptLabel() const noexcept { return promptLabel_; }

private:
    std::shared_ptr<gdx::Label> promptLabel_;
};

} // namespace unciv::ui::popups
