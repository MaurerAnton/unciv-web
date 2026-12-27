#include "unciv/ui/screens/mapeditorscreen/tabs/MapEditorModsTab.hpp"

#include "gdx/Graphics.hpp"
#include "unciv/Constants.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/logic/map/tile/TileNormalizer.hpp"
#include "unciv/models/metadata/BaseRuleset.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/models/ruleset/validation/ModCompatibility.hpp"
#include "unciv/ui/components/UncivTooltip.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/components/widgets/ExpanderTab.hpp"
#include "unciv/ui/components/widgets/UncivTextField.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <algorithm>
#include <mutex>
#include <unordered_set>
#include <utility>

namespace unciv::ui::screens::mapeditorscreen::tabs {

namespace {

std::mutex& modsTabHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

MapEditorModsTab::RuntimeHooks& modsTabHooksSlot() {
    static MapEditorModsTab::RuntimeHooks hooks;
    return hooks;
}

MapEditorModsTab::RuntimeHooks currentModsTabHooks() {
    std::lock_guard<std::mutex> lock(modsTabHooksMutex());
    return modsTabHooksSlot();
}

/**
 * Mirrors `ModManagementScreen.cleanModName` for standalone fallback display.
 */
std::string cleanModNameFallback(const std::string& modName) {
    std::string result = gdx::str::replaceAll(modName, "-", " ");
    return result;
}

/**
 * Standalone fallback mirroring `ModCheckboxTable` until `ui::screens::newgamescreen` is translated.
 */
class FallbackModCheckboxTable : public gdx::Table {
public:
    struct ModWithCheckBox {
        const models::ruleset::Ruleset* mod = nullptr;
        std::shared_ptr<gdx::CheckBox> widget;
    };

    FallbackModCheckboxTable(gdx::OrderedSet<std::string>& modsRef,
                             const std::string& initialBaseRuleset,
                             MapEditorScreen* editorScreen,
                             bool isPortrait,
                             std::function<void(const std::string&)> onUpdate)
        : mods_(&modsRef),
          editorScreen_(editorScreen),
          onUpdate_(std::move(onUpdate)),
          expanderPadTop_(isPortrait ? 0.0f : 16.0f) {
        std::vector<const models::ruleset::Ruleset*> modRulesets;
        const auto& cache = models::ruleset::RulesetCache::instance();
        for (const auto& [name, rs] : cache) {
            (void)name;
            if (models::ruleset::validation::ModCompatibility::isExtensionMod(rs)) {
                modRulesets.push_back(&rs);
            }
        }
        std::sort(modRulesets.begin(),
                  modRulesets.end(),
                  [](const models::ruleset::Ruleset* a, const models::ruleset::Ruleset* b) {
                      return a->name < b->name;
                  });

        for (const auto* mod : modRulesets) {
            auto checkBox = components::extensions::toCheckBox(
                mod->name, mods_->contains(mod->name));
            checkBox->setText(cleanModNameFallback(mod->name));
            checkBox->left();
            const models::ruleset::Ruleset* modPtr = mod;
            std::weak_ptr<gdx::CheckBox> weakCheckBox = checkBox;
            components::input::onChange(*checkBox, [this, weakCheckBox, modPtr](gdx::ChangeEvent*) {
                if (auto locked = weakCheckBox.lock()) {
                    utils::Concurrency::run(
                        [this, locked, modPtr]() { checkBoxChanged(locked, *modPtr); });
                }
            });
            modWidgets_.push_back(ModWithCheckBox{mod, std::move(checkBox)});
        }

        setBaseRuleset(initialBaseRuleset);
    }

    void setBaseRuleset(const std::string& newBaseRulesetName) {
        const auto& cache = models::ruleset::RulesetCache::instance();
        const auto* newBaseRuleset = cache.get(newBaseRulesetName);
        if (newBaseRuleset == nullptr) {
            const std::string gnkName =
                models::metadata::fullName(models::metadata::BaseRuleset::Civ_V_GnK);
            if (newBaseRulesetName != gnkName && cache.get(gnkName) != nullptr) {
                setBaseRuleset(gnkName);
            }
            return;
        }

        baseRulesetName_ = newBaseRulesetName;
        baseRuleset_ = newBaseRuleset;
        savedModcheckResult_.reset();
        clearChildren();
        clearActions();
        mods_->clear(); // Regenerate from checked widgets

        std::vector<ModWithCheckBox> compatibleMods;
        for (const auto& entry : modWidgets_) {
            if (entry.mod != nullptr &&
                models::ruleset::validation::ModCompatibility::meetsBaseRequirements(
                    *entry.mod, *baseRuleset_)) {
                compatibleMods.push_back(entry);
            }
        }

        if (compatibleMods.empty()) return;

        for (const auto& entry : compatibleMods) {
            if (entry.widget && entry.widget->isChecked() && entry.mod != nullptr) {
                mods_->insert(entry.mod->name);
            }
        }

        auto icon = images::ImageGetter::getImage("OtherIcons/Mods");
        if (icon) {
            icon->setSize(20.0f, 20.0f);
        }

        components::widgets::ExpanderTab::Config cfg;
        cfg.title = "Extension mods";
        cfg.icon = icon;
        cfg.persistenceID = "NewGameExpansionMods";
        cfg.defaultPad = 0.0f;
        cfg.initContent = [compatibleMods](gdx::Table& inner) {
            components::extensions::pad(inner.defaults(), 5.0f, 0.0f);

            auto searchModsTextField =
                std::make_shared<components::widgets::UncivTextField>("Search mods");
            if (compatibleMods.size() > 10) {
                inner.add(searchModsTextField).row();
            }

            auto modsListTable = std::make_shared<gdx::Table>();
            modsListTable->defaults().pad(5.0f);
            inner.add(modsListTable);

            auto populateModsTable = [modsListTable, searchModsTextField, compatibleMods]() {
                modsListTable->clearChildren();
                modsListTable->clearActions();
                const std::string searchText = gdx::str::toLower(searchModsTextField->getText());
                for (const auto& mod : compatibleMods) {
                    if (mod.mod == nullptr || !mod.widget) continue;
                    if (searchText.empty() ||
                        gdx::str::contains(gdx::str::toLower(mod.mod->name), searchText)) {
                        modsListTable->add(mod.widget).left().row();
                    }
                }
            };
            populateModsTable();
            components::input::onChange(
                *searchModsTextField, [populateModsTable](gdx::ChangeEvent*) { populateModsTable(); });
        };

        auto expander = std::make_shared<components::widgets::ExpanderTab>(std::move(cfg));
        add(expander).padTop(expanderPadTop_).growX().row();

        disableIncompatibleMods();
        utils::Concurrency::run([this]() { complexModCheckReturnsErrors(); });
    }

    void disableAllCheckboxes() {
        disableChangeEvents_ = true;
        for (const auto& entry : modWidgets_) {
            if (entry.widget) {
                entry.widget->setChecked(false);
            }
        }
        mods_->clear();
        disableChangeEvents_ = false;

        savedModcheckResult_.reset();
        disableIncompatibleMods();
        if (onUpdate_) {
            onUpdate_("-"); // should match no mod
        }
    }

private:
    bool complexModCheckReturnsErrors() {
        const auto [combined, linkCheck] =
            models::ruleset::RulesetCache::instance().checkCombinedModLinks(*mods_, baseRulesetName_);
        (void)combined;
        if (!linkCheck.isWarnUser()) {
            savedModcheckResult_.reset();
            return false;
        }
        savedModcheckResult_ = linkCheck.getErrorText();
        const auto hooks = currentModsTabHooks();
        if (editorScreen_ != nullptr && hooks.showToast) {
            const std::string msg = *savedModcheckResult_;
            utils::Concurrency::runOnGLThread(
                [hooks, screen = editorScreen_, msg]() { hooks.showToast(msg, *screen); });
        }
        return linkCheck.isError();
    }

    void checkBoxChanged(const std::shared_ptr<gdx::CheckBox>& checkBox,
                         const models::ruleset::Ruleset& mod) {
        if (disableChangeEvents_ || !checkBox) return;

        if (checkBox->isChecked()) {
            const auto modLinkErrors = mod.getErrorList();
            if (modLinkErrors.isError()) {
                const auto hooks = currentModsTabHooks();
                if (editorScreen_ != nullptr && hooks.showToast) {
                    const std::string msg = modLinkErrors.getErrorText();
                    utils::Concurrency::runOnGLThread([hooks, screen = editorScreen_, msg]() {
                        hooks.showToast(msg, *screen);
                    });
                }
                utils::Concurrency::runOnGLThread([checkBox]() { checkBox->setChecked(false); });
                return;
            }

            mods_->insert(mod.name);
            if (complexModCheckReturnsErrors()) {
                utils::Concurrency::runOnGLThread([checkBox]() { checkBox->setChecked(false); });
                mods_->erase(mod.name);
                savedModcheckResult_.reset();
                return;
            }
        } else {
            mods_->erase(mod.name);
            if (complexModCheckReturnsErrors()) {
                utils::Concurrency::runOnGLThread([checkBox]() { checkBox->setChecked(true); });
                mods_->insert(mod.name);
                savedModcheckResult_.reset();
                return;
            }
        }

        const std::string modName = mod.name;
        utils::Concurrency::runOnGLThread([this, modName]() {
            disableIncompatibleMods();
            if (onUpdate_) {
                onUpdate_(modName);
            }
        });
    }

    std::vector<const models::ruleset::Ruleset*> getSelectedMods() const {
        std::vector<const models::ruleset::Ruleset*> selected;
        for (const auto& entry : modWidgets_) {
            if (entry.mod != nullptr && entry.widget && entry.widget->isChecked()) {
                selected.push_back(entry.mod);
            }
        }
        return selected;
    }

    void disableIncompatibleMods() {
        if (baseRuleset_ == nullptr) return;
        const auto selectedMods = getSelectedMods();
        for (const auto& entry : modWidgets_) {
            if (entry.mod == nullptr || !entry.widget) continue;
            const bool enable =
                models::ruleset::validation::ModCompatibility::meetsAllRequirements(
                    *entry.mod, *baseRuleset_, selectedMods);
            if (!enable && entry.widget->isChecked()) {
                entry.widget->setChecked(false);
            }
            entry.widget->setDisabled(!enable);
        }
    }

    gdx::OrderedSet<std::string>* mods_ = nullptr;
    MapEditorScreen* editorScreen_ = nullptr;
    std::function<void(const std::string&)> onUpdate_;
    float expanderPadTop_ = 16.0f;
    std::string baseRulesetName_;
    const models::ruleset::Ruleset* baseRuleset_ = nullptr;
    std::vector<ModWithCheckBox> modWidgets_;
    std::optional<std::string> savedModcheckResult_;
    bool disableChangeEvents_ = false;
};

} // namespace

MapEditorModsTab::MapEditorModsTab(MapEditorScreen* editorScreen)
    : editorScreen_(editorScreen),
      applyButton_(components::extensions::toTextButton("Change map ruleset")),
      revertButton_(components::extensions::toTextButton("Revert to map ruleset")) {
    const std::string rulesetName = resolveNewMapParameters().baseRuleset;

    // Our dirty flag `modsTabNeedsRefresh` will be true on first activation,
    // so this will be replaced and can initially be minimal.
    modsTable_ = createModCheckboxTable(initialDummyMods_, rulesetName, [](const std::string&) {});

    const std::vector<std::string> baseRulesets =
        models::ruleset::RulesetCache::instance().getSortedBaseRulesets();
    baseRulesetSelectBox_ =
        std::make_shared<components::widgets::TranslatedSelectBox>(baseRulesets, rulesetName);
    components::input::onChange(*baseRulesetSelectBox_, [this](gdx::ChangeEvent*) {
        const auto selected = baseRulesetSelectBox_->getSelected();
        if (!selected.has_value()) return;
        const std::string newBaseRuleset = selected->value;
        resolveNewMapParameters().baseRuleset = newBaseRuleset;
        if (modsTable_.setBaseRuleset) {
            modsTable_.setBaseRuleset(newBaseRuleset);
        }
        if (modsTable_.disableAllCheckboxes) {
            modsTable_.disableAllCheckboxes();
        }
        enableApplyButton();
    });

    top();
    pad(5.0f);

    auto baseRulesetTable = std::make_shared<gdx::Table>();
    baseRulesetTable->add(components::extensions::toLabel("{Base Ruleset}:"));
    baseRulesetTable->add(baseRulesetSelectBox_).fillX();
    add(baseRulesetTable).fillX().padBottom(10.0f).row();

    auto buttonRow = std::make_shared<gdx::Table>();
    buttonRow->add(applyButton_).padRight(10.0f);
    buttonRow->add(revertButton_);
    add(buttonRow).fillX().pad(10.0f).row();

    modsTableCell_ = &add(modsTable_.table);
    row();

    components::input::onClick(*applyButton_, [this]() { applyControls(); });
    components::UncivTooltipBase::addTooltip(
        *applyButton_,
        "Change the map to use the ruleset selected on this page",
        21.0f,
        /*always=*/false,
        /*targetAlign=*/gdx::Align::bottom);

    components::input::onClick(*revertButton_, [this]() { revertControls(); });
    components::UncivTooltipBase::addTooltip(
        *revertButton_,
        "Reset the controls to reflect the current map ruleset",
        21.0f,
        /*always=*/false,
        /*targetAlign=*/gdx::Align::bottom);
}

gdx::OrderedSet<std::string>& MapEditorModsTab::mods() {
    return resolveNewMapParameters().mods;
}

const gdx::OrderedSet<std::string>& MapEditorModsTab::mods() const {
    return resolveNewMapParameters().mods;
}

void MapEditorModsTab::enableApplyButton() {
    bool enabled = false;
    if (const auto* tileMap = resolveTileMap()) {
        const auto& currentParameters = tileMap->mapParameters;
        const std::string selectedBase =
            (baseRulesetSelectBox_ && baseRulesetSelectBox_->getSelected().has_value())
                ? baseRulesetSelectBox_->getSelected()->value
                : std::string{};
        enabled = (currentParameters.mods != mods()) ||
                  (currentParameters.baseRuleset != selectedBase);
    }
    if (applyButton_) {
        components::extensions::setEnabled(*applyButton_, enabled);
    }
    if (revertButton_) {
        components::extensions::setEnabled(*revertButton_, enabled);
    }
}

void MapEditorModsTab::revertControls() {
    if (const auto* tileMap = resolveTileMap()) {
        updateControlsFrom(tileMap->mapParameters);
    }
}

void MapEditorModsTab::updateControls() {
    updateControlsFrom(resolveNewMapParameters());
}

void MapEditorModsTab::updateControlsFrom(const logic::map::MapParameters& parameters) {
    // baseRulesetSelectBox.onChange clears the mod set, so keep a copy until the table is rebuilt
    const gdx::OrderedSet<std::string> savedMods = parameters.mods;
    if (baseRulesetSelectBox_) {
        baseRulesetSelectBox_->setSelected(parameters.baseRuleset);
    }
    auto& activeMods = mods();
    activeMods.clear();
    for (const auto& modName : savedMods) {
        activeMods.insert(modName); // clone "into" editorScreen.newMapParameters.mods
    }
    modsTable_ = createModCheckboxTable(
        activeMods, parameters.baseRuleset, [this](const std::string&) { enableApplyButton(); });
    replaceTableCellActor(*this, modsTableCell_, modsTable_.table);
    enableApplyButton();
}

void MapEditorModsTab::applyControls() {
    const std::string baseRulesetName = resolveNewMapParameters().baseRuleset;
    auto newRuleset = std::make_shared<models::ruleset::Ruleset>(
        models::ruleset::RulesetCache::instance().getComplexRuleset(mods(), baseRulesetName));
    const std::vector<std::string> incompatibilities = getIncompatibilities(*newRuleset);
    const RuntimeHooks hooks = currentModsTabHooks();

    if (incompatibilities.empty()) {
        if (editorScreen_ != nullptr && hooks.applyRuleset) {
            hooks.applyRuleset(*editorScreen_, std::move(*newRuleset), baseRulesetName, mods());
        }
        enableApplyButton();
    } else {
        auto onConfirm = [this, newRuleset]() {
            fitMapToRuleset(*newRuleset);
            const RuntimeHooks confirmHooks = currentModsTabHooks();
            if (editorScreen_ != nullptr && confirmHooks.applyRuleset) {
                confirmHooks.applyRuleset(
                    *editorScreen_,
                    std::move(*newRuleset),
                    resolveNewMapParameters().baseRuleset,
                    mods());
            }
            enableApplyButton();
        };

        if (editorScreen_ != nullptr && hooks.openFitMapToRulesetPopup) {
            hooks.openFitMapToRulesetPopup(*editorScreen_, incompatibilities, std::move(onConfirm));
        } else {
            auto popup = std::make_shared<AskFitMapToRulesetPopup>(
                resolveStage(), incompatibilities, std::move(onConfirm));
            popup->open(/*force=*/true);
        }
    }
}

void MapEditorModsTab::activated(int /*index*/,
                                 const std::string& /*caption*/,
                                 components::widgets::TabbedPager& /*pager*/) {
    enableApplyButton();
    const RuntimeHooks hooks = currentModsTabHooks();
    if (editorScreen_ == nullptr || !hooks.getModsTabNeedsRefresh ||
        !hooks.getModsTabNeedsRefresh(*editorScreen_)) {
        return;
    }
    if (hooks.setModsTabNeedsRefresh) {
        hooks.setModsTabNeedsRefresh(*editorScreen_, false);
    }
    revertControls();
}

std::vector<std::string> MapEditorModsTab::getIncompatibilities(
    const models::ruleset::Ruleset& newRuleset) const {
    std::unordered_set<std::string> incompatibilities;
    if (const auto* tileMap = resolveTileMap()) {
        for (const auto& tilePtr : tileMap->values()) {
            if (!tilePtr) continue;
            const auto tileIncompat = tilePtr->getRulesetIncompatibility(newRuleset);
            for (const auto& msg : tileIncompat) {
                incompatibilities.insert(msg);
            }
        }
    }
    incompatibilities.erase("");
    std::vector<std::string> sorted(incompatibilities.begin(), incompatibilities.end());
    std::sort(sorted.begin(), sorted.end());
    return sorted;
}

void MapEditorModsTab::fitMapToRuleset(const models::ruleset::Ruleset& newRuleset) {
    if (auto* tileMap = resolveTileMap()) {
        for (const auto& tilePtr : tileMap->values()) {
            if (!tilePtr) continue;
            logic::map::tile::TileNormalizer::normalizeToRuleset(*tilePtr, newRuleset);
        }
    }
}

logic::map::MapParameters& MapEditorModsTab::resolveNewMapParameters() {
    const RuntimeHooks hooks = currentModsTabHooks();
    if (editorScreen_ != nullptr && hooks.getNewMapParameters) {
        if (auto* params = hooks.getNewMapParameters(*editorScreen_)) {
            return *params;
        }
    }
    return fallbackNewMapParameters_;
}

const logic::map::MapParameters& MapEditorModsTab::resolveNewMapParameters() const {
    const RuntimeHooks hooks = currentModsTabHooks();
    if (editorScreen_ != nullptr && hooks.getNewMapParameters) {
        if (const auto* params = hooks.getNewMapParameters(*editorScreen_)) {
            return *params;
        }
    }
    return fallbackNewMapParameters_;
}

logic::map::TileMap* MapEditorModsTab::resolveTileMap() const {
    const RuntimeHooks hooks = currentModsTabHooks();
    if (editorScreen_ != nullptr && hooks.getTileMap) {
        return hooks.getTileMap(*editorScreen_);
    }
    return nullptr;
}

gdx::Stage* MapEditorModsTab::resolveStage() const {
    const RuntimeHooks hooks = currentModsTabHooks();
    if (editorScreen_ != nullptr && hooks.getStage) {
        return hooks.getStage(*editorScreen_);
    }
    return getStage();
}

ModCheckboxTableHandle MapEditorModsTab::createModCheckboxTable(
    gdx::OrderedSet<std::string>& modSet,
    const std::string& initialBaseRuleset,
    std::function<void(const std::string&)> onUpdate) {
    const RuntimeHooks hooks = currentModsTabHooks();
    if (hooks.createModCheckboxTable) {
        return hooks.createModCheckboxTable(
            modSet, initialBaseRuleset, editorScreen_, /*isPortrait=*/false, std::move(onUpdate));
    }
    auto fallback = std::make_shared<FallbackModCheckboxTable>(
        modSet, initialBaseRuleset, editorScreen_, /*isPortrait=*/false, std::move(onUpdate));
    ModCheckboxTableHandle handle;
    handle.table = fallback;
    handle.setBaseRuleset = [fallback](const std::string& name) { fallback->setBaseRuleset(name); };
    handle.disableAllCheckboxes = [fallback]() { fallback->disableAllCheckboxes(); };
    return handle;
}

void MapEditorModsTab::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(modsTabHooksMutex());
    modsTabHooksSlot() = std::move(hooks);
}

MapEditorModsTab::RuntimeHooks MapEditorModsTab::getRuntimeHooks() {
    return currentModsTabHooks();
}

void MapEditorModsTab::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(modsTabHooksMutex());
    modsTabHooksSlot() = RuntimeHooks{};
}

// ============================================================================
// MapEditorModsTab::AskFitMapToRulesetPopup
// ============================================================================

MapEditorModsTab::AskFitMapToRulesetPopup::AskFitMapToRulesetPopup(
    gdx::Stage* stageToShowOn,
    const std::vector<std::string>& incompatibilities,
    std::function<void()> onOK)
    : stageToShowOn_(stageToShowOn) {
    auto incompatibilityTable = std::make_shared<gdx::Table>();
    for (const auto& inc : incompatibilities) {
        incompatibilityTable->add(components::extensions::toLabel(inc)).row();
    }

    const float stageHeight = stageToShowOn_ != nullptr ? stageToShowOn_->getHeight() : 720.0f;
    auto scrollPane = std::make_shared<gdx::ScrollPane>(incompatibilityTable);
    add(scrollPane).colspan(2).maxHeight(stageHeight * 0.8f).row();

    add(components::extensions::toLabel(
            "Change map to fit selected ruleset?", gdx::Color::WHITE, 24))
        .colspan(2)
        .row();

    yesButton_ = components::extensions::toTextButton(Constants::yes);
    components::input::onActivation(*yesButton_, [this, onOK = std::move(onOK)]() {
        if (onOK) onOK();
        close();
    });
    components::input::keyShortcuts(*yesButton_).add('y');

    noButton_ = components::extensions::toTextButton(Constants::no);
    components::input::onActivation(*noButton_, [this]() { close(); });
    components::input::keyShortcuts(*noButton_).add('n');

    const float maxButtonWidth =
        (std::max)(yesButton_->getPrefWidth(), noButton_->getPrefWidth());
    add(yesButton_).minWidth(maxButtonWidth).pad(10.0f);
    add(noButton_).minWidth(maxButtonWidth).pad(10.0f).row();
}

void MapEditorModsTab::AskFitMapToRulesetPopup::open(bool /*force*/) {
    pack();
    if (stageToShowOn_ != nullptr) {
        components::extensions::center(*this, *stageToShowOn_);
        stageToShowOn_->addActor(shared_from_this());
    }
}

void MapEditorModsTab::AskFitMapToRulesetPopup::close() {
    remove();
}

} // namespace unciv::ui::screens::mapeditorscreen::tabs
