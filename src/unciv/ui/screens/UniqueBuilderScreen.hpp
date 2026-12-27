#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/validation/UniqueValidator.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace unciv::ui::screens {

/**
 * Picker screen to build valid Uniques, accessible from `ModCheckTab`.
 *
 * Mirrors `com.unciv.ui.screens.UniqueBuilderScreen : PickerScreen()` 1:1, with the picker pane
 * layout from `PickerScreen` / `PickerPane` built inline until that base is translated.
 */
class UniqueBuilderScreen : public basescreen::BaseScreen {
public:
    class UniqueTable;

    explicit UniqueBuilderScreen(
        models::ruleset::Ruleset ruleset,
        std::optional<models::ruleset::unique::UniqueTarget> selectTarget = std::nullopt,
        std::string initialText = "",
        std::function<void(const std::string&)> onUniqueChosen = nullptr);
    ~UniqueBuilderScreen() override;

    /**
     * Registers the `UniqueBuilderScreen` factory on
     * `OptionsPopupHelpers::RuntimeHooks::openUniqueBuilderScreen` while preserving any
     * already-registered hooks (idempotent).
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
    void updateCurrentUniqueText();

    models::ruleset::Ruleset ruleset_;
    std::shared_ptr<UniqueTable> mainUniqueTable_;
    std::vector<std::shared_ptr<UniqueTable>> modifierTables_;
    std::string currentUniqueText_;
    // Exists before mainUniqueTable.initialize() so target/text callbacks can fill it.
    std::unique_ptr<models::ruleset::validation::UniqueValidator> uniqueValidator_;
    std::shared_ptr<gdx::Table> wholeUniqueErrorTable_;
    std::shared_ptr<gdx::Table> descriptionWithPad_;
    std::function<void(const std::string&)> onUniqueChosen_;
};

} // namespace unciv::ui::screens
