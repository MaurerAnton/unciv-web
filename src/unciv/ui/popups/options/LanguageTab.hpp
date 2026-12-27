#pragma once

#include "unciv/ui/components/widgets/LanguageTable.hpp"
#include "unciv/ui/components/widgets/TabbedPager.hpp"
#include "unciv/ui/popups/options/OptionsPopup.hpp"
#include "unciv/ui/popups/options/OptionsPopupTab.hpp"

#include <memory>
#include <string>
#include <vector>

namespace unciv::ui::popups::options {

/**
 * The "Language" tab inside [OptionsPopup].
 *
 * Mirrors `com.unciv.ui.popups.options.LanguageTab` 1:1.
 */
class LanguageTab : public OptionsPopupTab {
public:
    explicit LanguageTab(OptionsPopup& optionsPopup);
    ~LanguageTab() override = default;

    void lateInitialize() override;

    void activated(int index,
                   const std::string& caption,
                   components::widgets::TabbedPager& pager) override;

private:
    const std::vector<std::shared_ptr<components::widgets::LanguageTable>>& getLanguageTables();
    void selectLanguage();
    void updateSelection();

    std::vector<std::shared_ptr<components::widgets::LanguageTable>> languageTables_;
    bool languageTablesInitialized_ = false;
    std::string chosenLanguage_;
};

} // namespace unciv::ui::popups::options
