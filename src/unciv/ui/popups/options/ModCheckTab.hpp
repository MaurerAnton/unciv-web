#pragma once

#include "gdx/KotlinCompat.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/validation/RulesetErrorList.hpp"
#include "unciv/ui/components/widgets/LoadingImage.hpp"
#include "unciv/ui/components/widgets/TabbedPager.hpp"
#include "unciv/ui/components/widgets/TranslatedSelectBox.hpp"
#include "unciv/ui/components/widgets/UncivTextField.hpp"
#include "unciv/ui/popups/options/OptionsPopup.hpp"
#include "unciv/ui/popups/options/OptionsPopupTab.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace unciv::ui::popups::options {

/**
 * The "Locate mod errors" (ModCheck) tab inside [OptionsPopup], validating installed
 * base and extension mods against declared or selected base rulesets with live filtering,
 * unique auto-updating, and unique builder navigation.
 *
 * Mirrors `com.unciv.ui.popups.options.ModCheckTab` 1:1.
 */
class ModCheckTab : public OptionsPopupTab {
public:
    static constexpr const char* MOD_CHECK_WITHOUT_BASE = "-none-";
    static constexpr const char* MOD_CHECK_DYNAMIC_BASE = "-declared requirements-";

    explicit ModCheckTab(OptionsPopup& optionsPopup);
    ~ModCheckTab() override = default;

    void subSelect(const std::optional<std::string>& select) override;
    std::shared_ptr<gdx::Actor> getFixedContent() override;

    void activated(int index,
                   const std::string& caption,
                   components::widgets::TabbedPager& pager) override;
    void deactivated(int index,
                     const std::string& caption,
                     components::widgets::TabbedPager& pager) override;

private:
    void runAction();
    void cancelJob();
    void endJob();
    void runModChecker(const std::string& base = MOD_CHECK_DYNAMIC_BASE);
    void changeSearch();
    bool filterApplies(std::string_view text) const;
    bool shouldCheckMod(const models::ruleset::Ruleset& mod, const std::string& base) const;
    std::optional<std::string> getBaseForMod(const models::ruleset::Ruleset& mod) const;
    void addResultCommon(const models::ruleset::Ruleset& mod, std::shared_ptr<gdx::Table> table);
    void addModResult(const models::ruleset::Ruleset& mod,
                      const models::ruleset::Ruleset& combinedRuleset,
                      const models::ruleset::validation::RulesetErrorList& modLinks,
                      bool startsOutOpened);
    void addDisabledPlaceholder(const models::ruleset::Ruleset& mod);
    void openUniqueBuilder(const models::ruleset::Ruleset& combinedRuleset);
    void autoUpdateUniques(screens::basescreen::BaseScreen* screen,
                           const models::ruleset::Ruleset& mod,
                           const gdx::OrderedMap<std::string, std::string>& replaceableUniques);

    std::shared_ptr<gdx::Table> fixedContent_;

    // Marker for automatic first run on selecting the tab.
    bool modCheckFirstRun_ = true;

    std::shared_ptr<components::widgets::TranslatedSelectBox> modCheckBaseSelect_;
    std::shared_ptr<components::widgets::UncivTextField> searchModsTextField_;
    std::shared_ptr<gdx::Table> modCheckResultTable_;
    std::shared_ptr<components::widgets::LoadingImage> loadingImage_;

    /** Used to repopulate modCheckResultTable_ when searching. */
    std::vector<std::shared_ptr<gdx::Table>> modResultTables_;
    mutable std::mutex resultTableMutex_;

    utils::Job runningCheck_;

    /** The search filter the check was started with. */
    std::string checkedFilter_;
    /** The current search filter, kept up to date in the TextField onChange event. */
    std::string currentFilter_;

    models::ruleset::Ruleset emptyRuleset_;
};

} // namespace unciv::ui::popups::options
