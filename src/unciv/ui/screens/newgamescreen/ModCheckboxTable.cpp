#include "unciv/ui/screens/newgamescreen/ModCheckboxTable.hpp"

#include "unciv/models/metadata/BaseRuleset.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/models/ruleset/validation/ModCompatibility.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/widgets/ExpanderTab.hpp"
#include "unciv/ui/components/widgets/UncivTextField.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <algorithm>
#include <mutex>
#include <utility>

namespace unciv::ui::screens::newgamescreen {

namespace {

std::mutex& modCheckboxHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

ModCheckboxTable::RuntimeHooks& modCheckboxHooksSlot() {
    static ModCheckboxTable::RuntimeHooks hooks;
    return hooks;
}

ModCheckboxTable::RuntimeHooks currentModCheckboxHooks() {
    std::lock_guard<std::mutex> lock(modCheckboxHooksMutex());
    return modCheckboxHooksSlot();
}

} // namespace

void ModCheckboxTable::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(modCheckboxHooksMutex());
    modCheckboxHooksSlot() = std::move(hooks);
}

ModCheckboxTable::RuntimeHooks ModCheckboxTable::getRuntimeHooks() {
    return currentModCheckboxHooks();
}

void ModCheckboxTable::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(modCheckboxHooksMutex());
    modCheckboxHooksSlot() = RuntimeHooks{};
}

std::string ModCheckboxTable::cleanModName(const std::string& modName) {
    const RuntimeHooks hooks = currentModCheckboxHooks();
    if (hooks.cleanModName) {
        return hooks.cleanModName(modName);
    }
    // Mirrors ModManagementScreen.cleanModName: modName.replace("   ", " - ")
    return gdx::str::replaceAll(modName, "   ", " - ");
}

void ModCheckboxTable::showWarnOrErrorToast(const models::ruleset::Ruleset::ErrorList& errorList,
                                            basescreen::BaseScreen* screen) {
    const RuntimeHooks hooks = currentModCheckboxHooks();
    if (hooks.showWarnOrErrorToast) {
        hooks.showWarnOrErrorToast(errorList, screen);
        return;
    }
    // Mirrors NewGameModCheckHelpers.kt: RulesetErrorList.showWarnOrErrorToast(screen)
    if (!errorList.isWarnUser()) {
        return;
    }
    const bool isErr = errorList.isError();
    const models::ruleset::Ruleset::ErrorList errorCopy = errorList;
    utils::Concurrency::run([isErr, errorCopy, screen, showToast = hooks.showToast]() {
        const std::string headerText =
            isErr
                ? std::string("The mod combination you selected is \xC2\xAB" "RED" "\xC2\xBB"
                              "incorrectly defined!\xC2\xAB\xC2\xBB")
                : std::string("{The mod combination you selected \xC2\xAB" "GOLD" "\xC2\xBB"
                              "has problems\xC2\xAB\xC2\xBB.}\n"
                              "{You can play it, but \xC2\xAB" "GOLDENROD" "\xC2\xBB"
                              "don't expect everything to work!\xC2\xAB\xC2\xBB}");
        const std::string toastMessage =
            models::translations::tr(headerText) + "\n\n{" + errorCopy.getErrorText() + "}";
        utils::Concurrency::runOnGLThread([toastMessage, screen, showToast]() {
            if (showToast) {
                showToast(toastMessage, screen, 5000LL);
            }
        });
    });
}

ModCheckboxTable::ModCheckboxTable(gdx::OrderedSet<std::string>& mods,
                                   const std::string& initialBaseRuleset,
                                   basescreen::BaseScreen* screen,
                                   bool isPortrait,
                                   std::function<void(const std::string&)> onUpdate)
    : gdx::Table(),
      mods_(&mods),
      screen_(screen),
      onUpdate_(std::move(onUpdate)),
      expanderPadTop_(isPortrait ? 0.0f : 16.0f) {
    auto& cache = models::ruleset::RulesetCache::instance();
    std::vector<const models::ruleset::Ruleset*> modRulesets;
    for (const auto& entry : cache) {
        if (models::ruleset::validation::ModCompatibility::isExtensionMod(entry.second)) {
            modRulesets.push_back(&entry.second);
        }
    }

    std::sort(modRulesets.begin(), modRulesets.end(),
              [](const models::ruleset::Ruleset* lhs, const models::ruleset::Ruleset* rhs) {
                  return lhs->name < rhs->name;
              });

    for (const models::ruleset::Ruleset* mod : modRulesets) {
        const bool initiallyChecked = (mods_ != nullptr) && mods_->contains(mod->name);
        auto checkBox = components::extensions::toCheckBox(mod->name, initiallyChecked);
        checkBox->setText(cleanModName(mod->name));
        std::weak_ptr<gdx::CheckBox> weakCheckBox = checkBox;
        components::input::onChange(
            *checkBox,
            [this, alive = alive_, weakCheckBox, mod](gdx::ChangeEvent*) {
                // Checks are run in parallel thread to avoid ANRs
                utils::Concurrency::run([this, alive, weakCheckBox, mod]() {
                    if (!alive->load()) {
                        return;
                    }
                    if (auto lockedBox = weakCheckBox.lock()) {
                        checkBoxChanged(lockedBox, mod);
                    }
                });
            });
        checkBox->left();
        modWidgets_.push_back(ModWithCheckBox{mod, std::move(checkBox)});
    }

    setBaseRuleset(initialBaseRuleset);
}

ModCheckboxTable::ModCheckboxTable(gdx::OrderedSet<std::string>& mods,
                                   const std::string& initialBaseRuleset,
                                   basescreen::BaseScreen& screen,
                                   bool isPortrait,
                                   std::function<void(const std::string&)> onUpdate)
    : ModCheckboxTable(mods, initialBaseRuleset, &screen, isPortrait, std::move(onUpdate)) {}

ModCheckboxTable::~ModCheckboxTable() {
    alive_->store(false);
}

void ModCheckboxTable::updateSelection() {
    savedModcheckResult.reset();
    disableChangeEvents_ = true;
    for (auto& mod : modWidgets_) {
        const bool checked = (mods_ != nullptr) && mods_->contains(mod.mod->name);
        mod.widget->setChecked(checked);
    }
    disableChangeEvents_ = false;
    deselectIncompatibleMods(nullptr);
}

void ModCheckboxTable::setBaseRuleset(const std::string& newBaseRulesetName) {
    const models::ruleset::Ruleset* newBaseRuleset =
        models::ruleset::RulesetCache::instance().get(newBaseRulesetName);
    if (newBaseRuleset == nullptr) {
        const std::string& fallbackName =
            models::metadata::fullName(models::metadata::BaseRuleset::Civ_V_GnK);
        if (newBaseRulesetName != fallbackName) {
            setBaseRuleset(fallbackName);
            return;
        }
        baseRulesetName_ = fallbackName;
        baseRuleset_ = nullptr;
        savedModcheckResult.reset();
        clearChildren();
        if (mods_ != nullptr) {
            mods_->clear();
        }
        return;
    }

    baseRulesetName_ = newBaseRulesetName;
    baseRuleset_ = newBaseRuleset;
    savedModcheckResult.reset();
    clearChildren();
    if (mods_ != nullptr) {
        mods_->clear(); // We'll regenerate this from checked widgets
    }

    std::vector<ModWithCheckBox> compatibleMods;
    for (const auto& modWidget : modWidgets_) {
        if (models::ruleset::validation::ModCompatibility::meetsBaseRequirements(
                *modWidget.mod, *baseRuleset_)) {
            compatibleMods.push_back(modWidget);
        }
    }

    if (compatibleMods.empty()) {
        return;
    }

    for (const auto& mod : compatibleMods) {
        if (mod.widget->isChecked() && mods_ != nullptr) {
            mods_->insert(mod.mod->name);
        }
    }

    auto modsIcon = images::ImageGetter::getImage("OtherIcons/Mods");
    if (modsIcon) {
        modsIcon->setSize(20.0f, 20.0f);
    }

    components::widgets::ExpanderTab::Config cfg;
    cfg.title = "Extension mods";
    cfg.icon = std::move(modsIcon);
    cfg.persistenceID = "NewGameExpansionMods";
    cfg.defaultPad = 0.0f;
    cfg.initContent = [compatibleMods](gdx::Table& contentTable) {
        components::extensions::pad(contentTable.defaults(), 5.0f, 0.0f);

        auto searchModsTextField =
            std::make_shared<components::widgets::UncivTextField>("Search mods");

        if (compatibleMods.size() > 10) {
            contentTable.add(searchModsTextField).row();
        }

        auto modsTable = std::make_shared<gdx::Table>();
        modsTable->defaults().pad(5.0f);
        contentTable.add(modsTable);

        auto populateModsTable = [modsTable, searchModsTextField, compatibleMods]() {
            modsTable->clearChildren();
            const std::string searchText = gdx::str::toLower(searchModsTextField->getText());
            for (const auto& mod : compatibleMods) {
                if (searchText.empty() ||
                    gdx::str::contains(gdx::str::toLower(mod.mod->name), searchText)) {
                    modsTable->add(mod.widget).left().row();
                }
            }
        };
        populateModsTable();
        components::input::onChange(
            *searchModsTextField,
            [populateModsTable](gdx::ChangeEvent*) { populateModsTable(); });
    };

    auto expander = std::make_shared<components::widgets::ExpanderTab>(std::move(cfg));
    add(std::move(expander)).padTop(expanderPadTop_).growX().row();

    disableIncompatibleMods();

    utils::Concurrency::run([this, alive = alive_]() {
        if (!alive->load()) {
            return;
        }
        complexModCheckReturnsErrors();
    });
}

void ModCheckboxTable::disableAllCheckboxes() {
    disableChangeEvents_ = true;
    for (auto& mod : modWidgets_) {
        mod.widget->setChecked(false);
    }
    if (mods_ != nullptr) {
        mods_->clear();
    }
    disableChangeEvents_ = false;

    savedModcheckResult.reset();
    disableIncompatibleMods();
    if (onUpdate_) {
        onUpdate_("-"); // should match no mod
    }
}

bool ModCheckboxTable::complexModCheckReturnsErrors() {
    if (mods_ == nullptr) {
        savedModcheckResult.reset();
        return false;
    }
    // Check over complete combination of selected mods
    const auto [ignoredRuleset, complexModLinkCheck] =
        models::ruleset::RulesetCache::instance().checkCombinedModLinks(*mods_, baseRulesetName_);
    (void)ignoredRuleset;
    if (!complexModLinkCheck.isWarnUser()) {
        savedModcheckResult.reset();
        return false;
    }
    savedModcheckResult = complexModLinkCheck.getErrorText();
    showWarnOrErrorToast(complexModLinkCheck, screen_);
    return complexModLinkCheck.isError();
}

void ModCheckboxTable::checkBoxChanged(const std::shared_ptr<gdx::CheckBox>& checkBox,
                                       const models::ruleset::Ruleset* mod) {
    if (disableChangeEvents_ || !checkBox || mod == nullptr || mods_ == nullptr) {
        return;
    }

    if (checkBox->isChecked()) {
        // First the quick standalone check
        const auto modLinkErrors = mod->getErrorList();
        if (modLinkErrors.isError()) {
            showWarnOrErrorToast(modLinkErrors, screen_);
            utils::Concurrency::runOnGLThread([checkBox]() {
                checkBox->setChecked(false); // Cancel event to reset to previous state
            });
            return;
        }

        mods_->insert(mod->name);

        // Check over complete combination of selected mods
        if (complexModCheckReturnsErrors()) {
            // Cancel event to reset to previous state
            utils::Concurrency::runOnGLThread([checkBox]() { checkBox->setChecked(false); });
            mods_->erase(mod->name);
            savedModcheckResult.reset(); // we just fixed it
            return;
        }
    } else {
        // Turns out we need to check ruleset when REMOVING a mod as well, since if mod A
        // references something in mod B (like a promotion), and then we remove mod B,
        // then the entire ruleset is now broken!
        mods_->erase(mod->name);

        if (complexModCheckReturnsErrors()) {
            // Cancel event to reset to previous state
            utils::Concurrency::runOnGLThread([checkBox]() { checkBox->setChecked(true); });
            mods_->insert(mod->name);
            savedModcheckResult.reset(); // we just fixed it
            return;
        }
    }

    const std::string modName = mod->name;
    utils::Concurrency::runOnGLThread([this, alive = alive_, modName]() {
        if (!alive->load()) {
            return;
        }
        disableIncompatibleMods();
        if (onUpdate_) {
            onUpdate_(modName); // Only run if we passed the checks and they succeeded
        }
    });
}

void ModCheckboxTable::deselectIncompatibleMods(const gdx::CheckBox* skipCheckBox) {
    if (baseRuleset_ == nullptr) {
        return;
    }
    disableChangeEvents_ = true;
    for (auto& modWidget : modWidgets_) {
        if (modWidget.widget.get() == skipCheckBox) {
            continue;
        }
        if (!models::ruleset::validation::ModCompatibility::meetsAllRequirements(
                *modWidget.mod, *baseRuleset_, getSelectedMods())) {
            modWidget.widget->setChecked(false);
            if (mods_ != nullptr) {
                mods_->erase(modWidget.mod->name);
            }
        }
    }
    disableChangeEvents_ = false;
}

void ModCheckboxTable::disableIncompatibleMods() {
    if (baseRuleset_ == nullptr) {
        return;
    }
    for (auto& modWidget : modWidgets_) {
        const bool enable = models::ruleset::validation::ModCompatibility::meetsAllRequirements(
            *modWidget.mod, *baseRuleset_, getSelectedMods());
        if (!enable && modWidget.widget->isChecked()) {
            // Mod widgets can't cause this themselves, but selecting a map can
            modWidget.widget->setChecked(false);
        }
        modWidget.widget->setDisabled(!enable); // isEnabled is only for TextButtons
    }
}

std::vector<const models::ruleset::Ruleset*> ModCheckboxTable::getSelectedMods() const {
    std::vector<const models::ruleset::Ruleset*> selected;
    for (const auto& modWidget : modWidgets_) {
        if (modWidget.widget && modWidget.widget->isChecked() && modWidget.mod != nullptr) {
            selected.push_back(modWidget.mod);
        }
    }
    return selected;
}

void ModCheckboxTable::changeGameParameters(models::metadata::GameParameters& newGameParameters) {
    mods_ = &newGameParameters.mods;
}

} // namespace unciv::ui::screens::newgamescreen
