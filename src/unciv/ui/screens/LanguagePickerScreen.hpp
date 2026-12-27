#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"
#include "unciv/ui/components/widgets/LanguageTable.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"

#include <memory>
#include <string>
#include <vector>

namespace unciv::ui::screens {

/**
 * Picker screen used once on the initial run after a fresh install to select the UI language.
 *
 * Mirrors `com.unciv.ui.screens.LanguagePickerScreen : PickerScreen()` 1:1, with the picker
 * pane layout from `PickerScreen` / `PickerPane` built inline until that base is translated.
 */
class LanguagePickerScreen : public basescreen::BaseScreen {
public:
    LanguagePickerScreen();
    ~LanguagePickerScreen() override = default;

    /** Updates all language row backgrounds to reflect `chosenLanguage_`. */
    void update();

    const std::string& getChosenLanguage() const noexcept { return chosenLanguage_; }

    /**
     * Registers the `LanguagePickerScreen` factory on `UncivGame::RuntimeHooks` while preserving
     * any already-registered hooks (idempotent).
     */
    static void registerRuntimeHooks();

    // PickerPane members mirroring PickerScreen / PickerPane.
    std::shared_ptr<gdx::Table> pickerPane;
    std::shared_ptr<gdx::Table> topTable;
    std::shared_ptr<gdx::Table> bottomTable;
    std::shared_ptr<components::widgets::AutoScrollPane> scrollPane;
    std::shared_ptr<gdx::TextButton> closeButton;
    std::shared_ptr<gdx::Label> descriptionLabel;
    std::shared_ptr<components::widgets::AutoScrollPane> descriptionScroll;
    std::shared_ptr<gdx::Group> rightSideGroup;
    std::shared_ptr<gdx::TextButton> rightSideButton;

    /** Wires the default close button action and BACK shortcut. */
    void setDefaultCloseAction();
    /** Enables or disables the right side confirmation button. */
    void setRightSideButtonEnabled(bool enabled);

private:
    void buildPickerPane();
    void onChoice(const std::string& choice);
    void onChoice();
    void pickLanguage();

    std::string chosenLanguage_;
    std::vector<std::shared_ptr<components::widgets::LanguageTable>> languageTables_;
};

} // namespace unciv::ui::screens
