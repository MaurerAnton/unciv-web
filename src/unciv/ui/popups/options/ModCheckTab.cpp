#include "unciv/ui/popups/options/ModCheckTab.hpp"

#include "gdx/Gdx.hpp"
#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/models/ruleset/unique/UniqueParameterType.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/validation/ModCompatibility.hpp"
#include "unciv/models/ruleset/validation/RulesetErrorList.hpp"
#include "unciv/models/ruleset/validation/UniqueAutoUpdater.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/UncivTooltip.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/widgets/ExpanderTab.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/popups/options/OptionsPopupHelpers.hpp"

#include <algorithm>
#include <cctype>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

namespace unciv::ui::popups::options {

namespace {

bool containsIgnoreCase(std::string_view haystack, std::string_view needle) {
    if (needle.empty()) {
        return true;
    }
    if (needle.size() > haystack.size()) {
        return false;
    }
    auto lowerChar = [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    };
    const std::size_t limit = haystack.size() - needle.size();
    for (std::size_t i = 0; i <= limit; ++i) {
        bool match = true;
        for (std::size_t j = 0; j < needle.size(); ++j) {
            if (lowerChar(static_cast<unsigned char>(haystack[i + j])) !=
                lowerChar(static_cast<unsigned char>(needle[j]))) {
                match = false;
                break;
            }
        }
        if (match) {
            return true;
        }
    }
    return false;
}

models::ruleset::validation::RulesetErrorSeverity toValidationSeverity(
    models::ruleset::Ruleset::ErrorSeverity severity) {
    using Src = models::ruleset::Ruleset::ErrorSeverity;
    using Dst = models::ruleset::validation::RulesetErrorSeverity;
    switch (severity) {
        case Src::OK:
            return Dst::OK;
        case Src::WarningOptionsOnly:
            return Dst::WarningOptionsOnly;
        case Src::Warning:
            return Dst::Warning;
        case Src::ErrorOptionsOnly:
            return Dst::ErrorOptionsOnly;
        case Src::Error:
            return Dst::Error;
    }
    return Dst::Error;
}

models::ruleset::validation::RulesetErrorList toValidationErrorList(
    const models::ruleset::Ruleset::ErrorList& source) {
    using models::ruleset::validation::RulesetError;
    using models::ruleset::validation::RulesetErrorList;

    std::vector<RulesetError> converted;
    converted.reserve(source.size());
    for (const auto& err : source) {
        converted.emplace_back(err.text, toValidationSeverity(err.errorSeverityToReport));
    }
    RulesetErrorList result;
    result.addAll(converted);
    return result;
}

} // namespace

ModCheckTab::ModCheckTab(OptionsPopup& optionsPopup)
    : OptionsPopupTab(optionsPopup),
      fixedContent_(std::make_shared<gdx::Table>()),
      modCheckResultTable_(std::make_shared<gdx::Table>()) {
    modCheckResultTable_->defaults().fillX().top();

    components::widgets::LoadingImage::Style loadingStyle;
    loadingStyle.loadingColor = gdx::Color::SCARLET;
    loadingImage_ = std::make_shared<components::widgets::LoadingImage>(48.0f, loadingStyle);

    top();
    defaults().pad(10.0f).top();

    fixedContent_->defaults().pad(10.0f).align(gdx::Align::top);
    auto reloadModsButton = components::extensions::toTextButton("Reload mods");
    components::input::onClick(*reloadModsButton, [this]() { runAction(); });

    fixedContent_->add().width(48.0f); // Placeholder to balance out loadingImage_.
    fixedContent_->add(reloadModsButton).center().expandX();
    fixedContent_->add(loadingImage_).row();

    searchModsTextField_ = std::make_shared<components::widgets::UncivTextField>("Search mods");
    components::input::onChange(*searchModsTextField_, [this](gdx::ChangeEvent*) {
        changeSearch();
    });

    if (models::ruleset::RulesetCache::instance().size() > 10) {
        fixedContent_->add(searchModsTextField_).colspan(3).fillX().row();
    }

    auto labeledBaseSelect = std::make_shared<gdx::Table>();
    labeledBaseSelect->add(components::extensions::toLabel("Check extension mods based on:"))
        .padRight(10.0f);

    std::vector<std::string> baseMods;
    baseMods.emplace_back(MOD_CHECK_WITHOUT_BASE);
    baseMods.emplace_back(MOD_CHECK_DYNAMIC_BASE);
    const std::vector<std::string> sortedBases =
        models::ruleset::RulesetCache::instance().getSortedBaseRulesets();
    baseMods.insert(baseMods.end(), sortedBases.begin(), sortedBases.end());

    modCheckBaseSelect_ = std::make_shared<components::widgets::TranslatedSelectBox>(
        baseMods, MOD_CHECK_DYNAMIC_BASE);
    modCheckBaseSelect_->setSelectedIndex(1);
    components::input::onChange(*modCheckBaseSelect_, [this](gdx::ChangeEvent*) { runAction(); });
    labeledBaseSelect->add(modCheckBaseSelect_);

    fixedContent_->add(labeledBaseSelect).colspan(3).row();

    add(modCheckResultTable_);
}

void ModCheckTab::subSelect(const std::optional<std::string>& select) {
    if (searchModsTextField_) {
        searchModsTextField_->setText(select.value_or(""));
    }
}

void ModCheckTab::runAction() {
    if (modCheckFirstRun_) {
        runModChecker();
    } else if (modCheckBaseSelect_) {
        const auto selectedOpt = modCheckBaseSelect_->getSelected();
        runModChecker(selectedOpt.has_value() ? selectedOpt->value
                                              : std::string(MOD_CHECK_DYNAMIC_BASE));
    }
}

std::shared_ptr<gdx::Actor> ModCheckTab::getFixedContent() {
    return fixedContent_;
}

void ModCheckTab::activated(int /*index*/,
                            const std::string& /*caption*/,
                            components::widgets::TabbedPager& /*pager*/) {
    runAction();
}

void ModCheckTab::deactivated(int /*index*/,
                              const std::string& /*caption*/,
                              components::widgets::TabbedPager& /*pager*/) {
    cancelJob();
}

void ModCheckTab::cancelJob() {
    if (!runningCheck_.isValid()) {
        return;
    }
    utils::Job job = runningCheck_;
    endJob();
    job.cancel();
}

void ModCheckTab::endJob() {
    runningCheck_ = utils::Job{};
    if (loadingImage_) {
        loadingImage_->hide();
    }
}

void ModCheckTab::runModChecker(const std::string& base) {
    cancelJob();

    modCheckFirstRun_ = false;
    if (!modCheckBaseSelect_) {
        return;
    }

    if (loadingImage_) {
        loadingImage_->show();
    }

    std::unordered_set<std::string> openedExpanderTitles;
    {
        std::lock_guard<std::mutex> lock(resultTableMutex_);
        for (const auto& table : modResultTables_) {
            if (auto expander = std::dynamic_pointer_cast<components::widgets::ExpanderTab>(table)) {
                if (expander->isOpen()) {
                    openedExpanderTitles.insert(expander->title);
                }
            }
        }
        const std::string searchText =
            searchModsTextField_ ? searchModsTextField_->getText() : std::string{};
        if (models::ruleset::RulesetCache::instance().containsKey(searchText)) {
            openedExpanderTitles.insert(searchText);
        }

        modCheckResultTable_->clearChildren();
        modResultTables_.clear();
    }

    const std::vector<std::string> loadingErrors =
        models::ruleset::RulesetCache::instance().loadRulesets();
    if (!loadingErrors.empty()) {
        auto errorTable = std::make_shared<gdx::Table>();
        errorTable->defaults().pad(2.0f);
        const float halfWidth =
            getStage() != nullptr
                ? getStage()->getWidth() / 2.0f
                : (optionsPopup.stageToShowOn != nullptr
                       ? optionsPopup.stageToShowOn->getWidth() / 2.0f
                       : 400.0f);
        for (const std::string& loadingError : loadingErrors) {
            errorTable->add(components::extensions::toLabel(loadingError)).width(halfWidth).row();
        }
        std::lock_guard<std::mutex> lock(resultTableMutex_);
        modCheckResultTable_->add(errorTable).row();
    }

    runningCheck_ = utils::Concurrency::run(
        "ModChecker",
        [this, base, openedExpanderTitles = std::move(openedExpanderTitles)](
            utils::CoroutineScope& scope) {
            checkedFilter_ =
                searchModsTextField_ ? searchModsTextField_->getText() : std::string{};
            currentFilter_ = checkedFilter_;

            std::vector<models::ruleset::Ruleset> modsToCheck;
            for (const auto& [modName, ruleset] : models::ruleset::RulesetCache::instance()) {
                (void)modName;
                if (filterApplies(ruleset.name)) {
                    modsToCheck.push_back(ruleset);
                }
            }

            std::sort(modsToCheck.begin(), modsToCheck.end(),
                      [&openedExpanderTitles](const models::ruleset::Ruleset& a,
                                              const models::ruleset::Ruleset& b) {
                          const bool aOpen = openedExpanderTitles.contains(a.name);
                          const bool bOpen = openedExpanderTitles.contains(b.name);
                          if (aOpen != bOpen) {
                              return aOpen; // Opened expanders first (descending by boolean).
                          }
                          return a.name < b.name;
                      });

            for (const auto& mod : modsToCheck) {
                const bool dynamicBase = (base == MOD_CHECK_DYNAMIC_BASE);
                const std::optional<std::string> baseForThisMod =
                    dynamicBase ? getBaseForMod(mod) : std::optional<std::string>(base);
                const bool shouldCheck =
                    baseForThisMod.has_value() ? shouldCheckMod(mod, *baseForThisMod) : false;

                if (!baseForThisMod.has_value() || (dynamicBase && !shouldCheck)) {
                    // Do not check, but show greyed-out placeholder so users can locate their mods.
                    scope.launchOnGLThread([this, mod]() { addDisabledPlaceholder(mod); });
                    continue;
                }
                if (!shouldCheck) {
                    continue;
                }
                if (!scope.isActive()) {
                    break;
                }

                models::ruleset::Ruleset combinedRuleset = mod;
                models::ruleset::validation::RulesetErrorList modLinks;
                if (*baseForThisMod == MOD_CHECK_WITHOUT_BASE) {
                    modLinks = toValidationErrorList(
                        mod.getErrorList(/*tryFixUnknownUniques=*/true));
                } else {
                    gdx::OrderedSet<std::string> singleModSet;
                    singleModSet.insert(mod.name);
                    auto [rulesetOpt, errors] =
                        models::ruleset::RulesetCache::instance().checkCombinedModLinks(
                            singleModSet, *baseForThisMod);
                    if (rulesetOpt.has_value()) {
                        combinedRuleset = std::move(*rulesetOpt);
                    }
                    modLinks = toValidationErrorList(errors);
                }

                if (!scope.isActive()) {
                    break;
                }

                std::stable_sort(
                    modLinks.begin(), modLinks.end(),
                    [](const models::ruleset::validation::RulesetError& a,
                       const models::ruleset::validation::RulesetError& b) {
                        return static_cast<int>(a.errorSeverityToReport) >
                               static_cast<int>(b.errorSeverityToReport);
                    });

                if (modLinks.isNotEmpty()) {
                    modLinks.add("", models::ruleset::validation::RulesetErrorSeverity::OK,
                                 nullptr);
                }
                if (!modLinks.isNotOK()) {
                    modLinks.add(models::translations::tr("No problems found."),
                                 models::ruleset::validation::RulesetErrorSeverity::OK,
                                 nullptr);
                }

                const bool startsOpened = openedExpanderTitles.contains(mod.name);
                scope.launchOnGLThread(
                    [this, mod, combinedRuleset = std::move(combinedRuleset),
                     modLinks = std::move(modLinks), startsOpened]() {
                        addModResult(mod, combinedRuleset, modLinks, startsOpened);
                    });
            }

            // Done checking all mods.
            scope.launchOnGLThread([this]() { endJob(); });
        });
}

void ModCheckTab::changeSearch() {
    currentFilter_ = searchModsTextField_ ? searchModsTextField_->getText() : std::string{};
    if (containsIgnoreCase(currentFilter_, checkedFilter_)) {
        // The last check, whether finished or not, included all mods we want to filter.
        std::lock_guard<std::mutex> lock(resultTableMutex_);
        modCheckResultTable_->clearChildren();
        for (const auto& expanderTab : modResultTables_) {
            if (expanderTab && filterApplies(expanderTab->getName())) {
                modCheckResultTable_->add(expanderTab).row();
            }
        }
    } else {
        // The filter is wider than the last check - rerun.
        runAction();
    }
}

bool ModCheckTab::filterApplies(std::string_view text) const {
    return containsIgnoreCase(text, currentFilter_);
}

bool ModCheckTab::shouldCheckMod(const models::ruleset::Ruleset& mod,
                                 const std::string& base) const {
    using models::ruleset::unique::UniqueParameterType;
    using models::ruleset::unique::UniqueParameterTypeUtil;
    using models::ruleset::unique::UniqueType;
    using models::ruleset::validation::ModCompatibility;

    if (mod.modOptions.isBaseRuleset) {
        return base == MOD_CHECK_WITHOUT_BASE;
    }
    if (ModCompatibility::isAudioVisualMod(mod)) {
        return true;
    }
    // Check mods with invalid requirements as well.
    for (const auto* unique : mod.modOptions.getMatchingUniques(UniqueType::ModRequires)) {
        if (unique != nullptr && !unique->params.empty() &&
            UniqueParameterTypeUtil::getErrorSeverity(UniqueParameterType::ModName,
                                                      unique->params[0], mod)
                .has_value()) {
            return true;
        }
    }
    const auto* baseRuleset = models::ruleset::RulesetCache::instance().get(base);
    return ModCompatibility::meetsBaseRequirements(
        mod, baseRuleset != nullptr ? *baseRuleset : emptyRuleset_);
}

std::optional<std::string> ModCheckTab::getBaseForMod(
    const models::ruleset::Ruleset& mod) const {
    using models::ruleset::unique::UniqueType;
    using models::ruleset::validation::ModCompatibility;

    if (mod.modOptions.isBaseRuleset || ModCompatibility::isAudioVisualMod(mod) ||
        ModCompatibility::isConstantsOnly(mod)) {
        return std::string(MOD_CHECK_WITHOUT_BASE);
    }
    if (!mod.modOptions.hasUnique(UniqueType::ModRequires)) {
        return std::nullopt;
    }
    for (const auto& [name, candidate] : models::ruleset::RulesetCache::instance()) {
        (void)name;
        if (candidate.modOptions.isBaseRuleset &&
            ModCompatibility::meetsBaseRequirements(mod, candidate)) {
            return candidate.name;
        }
    }
    return std::nullopt;
}

void ModCheckTab::addResultCommon(const models::ruleset::Ruleset& mod,
                                  std::shared_ptr<gdx::Table> table) {
    if (!table) {
        return;
    }
    table->setName(mod.name); // Used when searching.

    std::lock_guard<std::mutex> lock(resultTableMutex_);
    modResultTables_.push_back(table);
    if (filterApplies(mod.name)) {
        modCheckResultTable_->add(table).row();
    }
}

void ModCheckTab::addModResult(const models::ruleset::Ruleset& mod,
                               const models::ruleset::Ruleset& combinedRuleset,
                               const models::ruleset::validation::RulesetErrorList& modLinks,
                               bool startsOutOpened) {
    using models::ruleset::validation::RulesetErrorSeverity;
    using models::ruleset::validation::RulesetErrorSeverityUtil;
    using models::ruleset::validation::UniqueAutoUpdater;

    // Guard against options popup having already been closed before this GL runnable executes.
    gdx::Stage* currentStage = getStage();
    if (currentStage == nullptr) {
        return;
    }

    const RulesetErrorSeverity severity = modLinks.getFinalSeverity();
    auto rawIcon = images::ImageGetter::getImage(RulesetErrorSeverityUtil::iconName(severity));
    if (rawIcon) {
        rawIcon->setColor(images::ImageGetter::charcoal());
    }
    auto icon = components::extensions::surroundWithCircle(
        rawIcon, 30.0f, /*resizeActor=*/true, RulesetErrorSeverityUtil::color(severity));

    const float halfStageWidth = currentStage->getWidth() / 2.0f;

    components::widgets::ExpanderTab::Config config;
    config.title = mod.name;
    config.icon = icon;
    config.startsOutOpened = startsOutOpened;
    config.initContent = [this, mod, combinedRuleset, modLinks, severity,
                          halfStageWidth](gdx::Table& inner) {
        inner.defaults().align(gdx::Align::left);
        inner.defaults().pad(10.0f);

        auto openUniqueBuilderButton =
            components::extensions::toTextButton("Open unique builder");
        components::input::onClick(*openUniqueBuilderButton, [this, combinedRuleset]() {
            openUniqueBuilder(combinedRuleset);
        });
        inner.add(openUniqueBuilderButton).row();

        auto activeScreen = game.getScreen();
        if (activeScreen && severity != RulesetErrorSeverity::OK && mod.folderLocation.has_value()) {
            auto replaceableUniques =
                UniqueAutoUpdater::getDeprecatedReplaceableUniques(mod, combinedRuleset);
            if (!replaceableUniques.empty()) {
                auto autoUpdateButton =
                    components::extensions::toTextButton("Autoupdate mod uniques");
                components::input::onClick(
                    *autoUpdateButton,
                    [this, activeScreen, mod,
                     replaceableUniques = std::move(replaceableUniques)]() {
                        autoUpdateUniques(activeScreen.get(), mod, replaceableUniques);
                    });
                inner.add(autoUpdateButton).row();
            }
        }

        // Construct Labels directly without tr() to avoid re-translating or reordering conditionals
        // in mod error / replacement messages.
        const gdx::Skin& activeSkin = OptionsPopupHelpers::resolveSkin();
        for (const auto& line : modLinks) {
            gdx::Label::LabelStyle style;
            style.font = activeSkin.defaultFont;
            style.fontColor = gdx::Color::WHITE;
            auto label = std::make_shared<gdx::Label>(line.text, style);
            label->setColor(RulesetErrorSeverityUtil::color(line.errorSeverityToReport));
            label->setWrap(true);
            inner.add(label).width(halfStageWidth).row();
        }

        if (severity != RulesetErrorSeverity::OK) {
            auto copyButton = components::extensions::toTextButton("Copy to clipboard");
            components::input::onClick(*copyButton, [modLinks]() {
                if (!gdx::Gdx::isInitialized()) {
                    return;
                }
                std::string joined;
                for (std::size_t i = 0; i < modLinks.size(); ++i) {
                    if (i > 0) {
                        joined.push_back('\n');
                    }
                    joined += modLinks[i].text;
                }
                gdx::Gdx::app().getClipboard().setContents(joined);
            });
            inner.add(copyButton).row();
        }
    };

    auto expanderTab = std::make_shared<components::widgets::ExpanderTab>(std::move(config));
    if (expanderTab->header) {
        expanderTab->header->left();
    }
    addResultCommon(mod, expanderTab);
}

void ModCheckTab::addDisabledPlaceholder(const models::ruleset::Ruleset& mod) {
    if (getStage() == nullptr) {
        return;
    }

    auto table = std::make_shared<gdx::Table>();
    table->defaults().pad(8.0f);
    table->setBackground(OptionsPopupHelpers::resolveSkinStrings().getUiBackground(
        "General/DisabledBox", std::nullopt, gdx::Color::DARK_GRAY));

    auto questionImage = images::ImageGetter::getImage("OtherIcons/Question");
    if (questionImage) {
        components::extensions::setSize(*questionImage, 33.0f);
        table->add(questionImage).padRight(10.0f).growY();
    }

    table->add(components::extensions::toLabel(mod.name, gdx::Color::LIGHT_GRAY,
                                               Constants::headingFontSize, gdx::Align::left))
        .left()
        .grow();

    components::addTooltip(
        *table,
        "Requirements could not be determined.\nChoose a base to check this Mod.",
        16.0f,
        /*always=*/false,
        gdx::Align::top);

    addResultCommon(mod, table);
}

void ModCheckTab::openUniqueBuilder(const models::ruleset::Ruleset& combinedRuleset) {
    const auto hooks = OptionsPopupHelpers::getRuntimeHooks();
    if (hooks.openUniqueBuilderScreen) {
        hooks.openUniqueBuilderScreen(combinedRuleset);
    }
}

void ModCheckTab::autoUpdateUniques(
    screens::basescreen::BaseScreen* screen,
    const models::ruleset::Ruleset& mod,
    const gdx::OrderedMap<std::string, std::string>& replaceableUniques) {
    models::ruleset::validation::UniqueAutoUpdater::autoupdateUniques(mod, replaceableUniques);
    OptionsPopupHelpers::openToastPopup("Uniques updated!", getStage(), screen);
    runAction();
}

} // namespace unciv::ui::popups::options
