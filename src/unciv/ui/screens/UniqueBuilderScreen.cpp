#include "unciv/ui/screens/UniqueBuilderScreen.hpp"

#include "gdx/Gdx.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueParameterType.hpp"
#include "unciv/models/ruleset/validation/RulesetErrorList.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/components/widgets/WrappableLabel.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/popups/options/OptionsPopupHelpers.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace unciv::ui::screens {

/**
 * Builder row for either the main unique or one `<modifier>` clause.
 * Mirrors `private class UniqueTable(...) : Table()` in `UniqueBuilderScreen.kt` 1:1.
 */
class UniqueBuilderScreen::UniqueTable : public gdx::Table {
public:
    UniqueTable(bool isMainUnique,
                const models::ruleset::Ruleset& ruleset,
                gdx::Stage* stage,
                std::optional<models::ruleset::unique::UniqueTarget> selectTarget,
                std::string initialText,
                std::function<void()> onUniqueChange);
    ~UniqueTable() override = default;

    /** Ruleset object type chosen for this row. */
    models::ruleset::unique::UniqueTarget selectedTarget() const;

    /**
     * Needs to come AFTER the UniqueTable is registered in the UniqueBuilderScreen,
     * because it needs to update the final unique text.
     */
    void initialize();

    std::shared_ptr<gdx::TextField> uniqueTextField_;

private:
    void setUniqueSelectBoxItems();
    void onUniqueTargetChange();
    void onUniqueSelected();
    void updateUnique();

    const models::ruleset::Ruleset& ruleset_;
    gdx::Stage* stage_ = nullptr;
    std::string initialText_;
    std::function<void()> onUniqueChange_;

    // In order of presentation.
    std::shared_ptr<gdx::SelectBox<models::ruleset::unique::UniqueTarget>> uniqueTargetsSelectBox_;
    std::shared_ptr<gdx::SelectBox<models::ruleset::unique::UniqueType>> uniqueSelectBox_;
    std::shared_ptr<gdx::TextField> uniqueSearchTextField_;
    std::shared_ptr<components::widgets::WrappableLabel> documentationLabel_;
    /** While true, selection events from rebuilding the dropdown must not replace edited unique text. */
    bool rebuildingUniqueChoices_ = false;
    gdx::Cell* documentationCell_ = nullptr;
    std::shared_ptr<gdx::Table> parameterSelectBoxTable_;
    std::shared_ptr<gdx::Table> uniqueErrorTable_;
};

UniqueBuilderScreen::UniqueTable::UniqueTable(
    bool isMainUnique,
    const models::ruleset::Ruleset& ruleset,
    gdx::Stage* stage,
    std::optional<models::ruleset::unique::UniqueTarget> selectTarget,
    std::string initialText,
    std::function<void()> onUniqueChange)
    : ruleset_(ruleset),
      stage_(stage),
      initialText_(std::move(initialText)),
      onUniqueChange_(std::move(onUniqueChange)),
      uniqueTargetsSelectBox_(
          std::make_shared<gdx::SelectBox<models::ruleset::unique::UniqueTarget>>()),
      uniqueSelectBox_(std::make_shared<gdx::SelectBox<models::ruleset::unique::UniqueType>>()),
      uniqueSearchTextField_(std::make_shared<gdx::TextField>("")),
      documentationLabel_(std::make_shared<components::widgets::WrappableLabel>(
          "", stage != nullptr ? stage->getWidth() * 0.9f : 0.0f)),
      parameterSelectBoxTable_(std::make_shared<gdx::Table>()),
      uniqueErrorTable_(std::make_shared<gdx::Table>()) {
    // Required for width.
    setStage(stage_);
    uniqueSearchTextField_->setMessageText("Search");
    uniqueTextField_ = std::make_shared<gdx::TextField>("Unique");

    // Main unique should be non-modifier; additional ones should be modifiers.
    std::vector<models::ruleset::unique::UniqueTarget> uniqueTargets;
    for (models::ruleset::unique::UniqueTarget target :
         models::ruleset::unique::UniqueTargetUtil::entries()) {
        const models::ruleset::unique::ModifierType modifierType =
            models::ruleset::unique::UniqueTargetUtil::modifierType(target);
        if (isMainUnique) {
            if (modifierType == models::ruleset::unique::ModifierType::None) {
                uniqueTargets.push_back(target);
            }
        } else {
            if (modifierType != models::ruleset::unique::ModifierType::None) {
                uniqueTargets.push_back(target);
            }
        }
    }

    defaults().pad(10.0f);
    gdx::Color backgroundTint = images::ImageGetter::charcoal().cpy();
    backgroundTint.a = 0.3f;
    setBackground(images::ImageGetter::getWhiteDotDrawable()->tint(backgroundTint));

    auto uniqueTargetSelectBoxTable = std::make_shared<gdx::Table>();
    uniqueTargetSelectBoxTable->defaults().pad(5.0f);
    uniqueTargetsSelectBox_->setItems(std::move(uniqueTargets));
    uniqueTargetsSelectBox_->setSelected(
        selectTarget.has_value() ? *selectTarget : models::ruleset::unique::UniqueTarget::Global);
    uniqueTargetSelectBoxTable->add(uniqueTargetsSelectBox_);

    const float stageWidth = stage_ != nullptr ? stage_->getWidth() : 0.0f;
    uniqueTargetSelectBoxTable->add(uniqueSelectBox_).width(stageWidth * 0.5f).row();
    // Row 2: shift search to below uniques selectbox.
    uniqueTargetSelectBoxTable->add();
    uniqueTargetSelectBoxTable->add(uniqueSearchTextField_).center().row();
    add(uniqueTargetSelectBoxTable).row();

    components::input::onChange(*uniqueTargetsSelectBox_, [this](gdx::ChangeEvent*) {
        onUniqueTargetChange();
    });
    components::input::onChange(*uniqueSelectBox_, [this](gdx::ChangeEvent*) {
        onUniqueSelected();
    });
    // Unique search.
    uniqueSearchTextField_->setText(initialText_);
    components::input::onChange(*uniqueSearchTextField_, [this](gdx::ChangeEvent*) {
        setUniqueSelectBoxItems();
    });

    row();
    components::input::onChange(*uniqueTextField_, [this](gdx::ChangeEvent*) {
        updateUnique();
    });
    add(uniqueTextField_).width(stageWidth * 0.9f).row();

    documentationCell_ = &add().width(stageWidth * 0.9f).pad(0.0f);
    row();
    add(parameterSelectBoxTable_).row();

    uniqueErrorTable_->defaults().pad(5.0f);
    uniqueErrorTable_->setBackground(
        images::ImageGetter::getWhiteDotDrawable()->tint(gdx::Color::DARK_GRAY));
    add(uniqueErrorTable_).row();

    // After listeners and the documentation cell exist. initialize() runs again once the row is registered.
    if (!isMainUnique) {
        onUniqueTargetChange();
    }
}

models::ruleset::unique::UniqueTarget
UniqueBuilderScreen::UniqueTable::selectedTarget() const {
    return uniqueTargetsSelectBox_->getSelected().value_or(
        models::ruleset::unique::UniqueTarget::Global);
}

void UniqueBuilderScreen::UniqueTable::setUniqueSelectBoxItems() {
    const std::optional<models::ruleset::unique::UniqueType> oldType =
        uniqueSelectBox_->getSelected();
    rebuildingUniqueChoices_ = true;
    std::optional<models::ruleset::unique::UniqueType> keptType;
    try {
        uniqueSelectBox_->setItems({});
        const auto targetOpt = uniqueTargetsSelectBox_->getSelected();
        if (targetOpt.has_value()) {
            std::vector<models::ruleset::unique::UniqueType> uniquesFiltered;
            const std::string& query = uniqueSearchTextField_->getText();
            for (models::ruleset::unique::UniqueType type :
                 models::ruleset::unique::UniqueTypeUtil::entries()) {
                if (!models::ruleset::unique::UniqueTypeUtil::canAcceptUniqueTarget(
                        type, *targetOpt)) {
                    continue;
                }
                if (models::ruleset::unique::UniqueTypeUtil::getDeprecationAnnotation(type)
                        .has_value()) {
                    continue;
                }
                if (!gdx::str::contains(
                        models::ruleset::unique::UniqueTypeUtil::text(type),
                        query,
                        /*ignoreCase=*/true)) {
                    continue;
                }
                uniquesFiltered.push_back(type);
            }
            uniqueSelectBox_->setItems(std::move(uniquesFiltered));
            if (oldType.has_value() &&
                gdx::contains(uniqueSelectBox_->getItems(), *oldType)) {
                uniqueSelectBox_->setSelected(*oldType);
            }
        }
        keptType = uniqueSelectBox_->getSelected();
    } catch (...) {
        rebuildingUniqueChoices_ = false;
        throw;
    }
    rebuildingUniqueChoices_ = false;
    // Selecting a different unique replaces the text. The same unique keeps edited parameters.
    if (keptType != oldType) {
        onUniqueSelected();
    }
}

void UniqueBuilderScreen::UniqueTable::onUniqueTargetChange() {
    setUniqueSelectBoxItems();
    // Source target can change modifier acceptance while the selected unique and its text stay the same.
    if (onUniqueChange_) {
        onUniqueChange_();
    }
}

void UniqueBuilderScreen::UniqueTable::onUniqueSelected() {
    if (rebuildingUniqueChoices_) {
        return;
    }
    const auto uniqueTypeOpt = uniqueSelectBox_->getSelected();
    if (!uniqueTypeOpt.has_value()) {
        return;
    }
    const models::ruleset::unique::UniqueType uniqueType = *uniqueTypeOpt;
    const std::string& typeText =
        models::ruleset::unique::UniqueTypeUtil::text(uniqueType);

    uniqueTextField_->setText(typeText);
    updateUnique();

    const auto& docDescription =
        models::ruleset::unique::UniqueTypeUtil::docDescription(uniqueType);
    if (!docDescription.has_value() || docDescription->empty()) {
        if (documentationCell_->actor) {
            removeActor(documentationCell_->actor.get());
        }
        documentationCell_->setActor(std::shared_ptr<gdx::Actor>{});
        documentationCell_->pad(0.0f);
    } else {
        documentationLabel_->setText(*docDescription);
        documentationLabel_->optimizePrefWidth();
        if (documentationCell_->actor != documentationLabel_) {
            if (documentationCell_->actor) {
                removeActor(documentationCell_->actor.get());
            }
            documentationCell_->setActor(documentationLabel_);
            addActor(documentationLabel_);
        }
        documentationCell_->pad(10.0f);
    }

    parameterSelectBoxTable_->clearChildren();
    const std::vector<std::string> placeholderParams =
        models::translations::getPlaceholderParameters(typeText);
    const auto& parameterTypeMap =
        models::ruleset::unique::UniqueParameterTypeUtil::parameterTypeMap(uniqueType);
    for (std::size_t index = 0; index < placeholderParams.size(); ++index) {
        const std::string& parameter = placeholderParams[index];
        auto paramTable = std::make_shared<gdx::Table>();
        paramTable->defaults().pad(10.0f);
        paramTable->setBackground(
            images::ImageGetter::getWhiteDotDrawable()->tint(gdx::Color::DARK_GRAY));
        paramTable->add(components::extensions::toLabel(
            "Parameter " + std::to_string(index + 1) + ": " + parameter))
            .row();

        gdx::OrderedSet<std::string> knownParamValues;
        if (index < parameterTypeMap.size()) {
            for (models::ruleset::unique::UniqueParameterType paramType :
                 parameterTypeMap[index]) {
                const gdx::OrderedSet<std::string> values =
                    models::ruleset::unique::UniqueParameterTypeUtil::getKnownValuesForAutocomplete(
                        paramType, ruleset_);
                for (const std::string& value : values) {
                    knownParamValues.add(value);
                }
            }
        }

        if (!knownParamValues.empty()) {
            auto paramSelectBox = std::make_shared<gdx::SelectBox<std::string>>();
            paramSelectBox->setItems(knownParamValues.toVector());
            std::weak_ptr<gdx::SelectBox<std::string>> weakParamSelectBox = paramSelectBox;
            components::input::onChange(
                *paramSelectBox,
                [this, index, weakParamSelectBox, typeText](gdx::ChangeEvent*) {
                    std::vector<std::string> currentParams =
                        models::translations::getPlaceholderParameters(uniqueTextField_->getText());
                    if (index >= currentParams.size()) {
                        return;
                    }
                    const auto lockedSelectBox = weakParamSelectBox.lock();
                    if (!lockedSelectBox) {
                        return;
                    }
                    const auto selectedValue = lockedSelectBox->getSelected();
                    if (!selectedValue.has_value()) {
                        return;
                    }
                    currentParams[index] = *selectedValue;
                    const std::string newText =
                        models::translations::fillPlaceholders(typeText, currentParams);
                    uniqueTextField_->setText(newText);
                    updateUnique();
                });
            paramTable->add(paramSelectBox).row();

            auto paramSearchTable = std::make_shared<gdx::TextField>("");
            paramSearchTable->setMessageText("Search");
            std::weak_ptr<gdx::SelectBox<std::string>> weakSearchParamSelectBox = paramSelectBox;
            std::weak_ptr<gdx::TextField> weakParamSearchTable = paramSearchTable;
            components::input::onChange(
                *paramSearchTable,
                [knownParamValues, weakSearchParamSelectBox, weakParamSearchTable](
                    gdx::ChangeEvent*) {
                    const auto lockedSearch = weakParamSearchTable.lock();
                    const auto lockedSelectBox = weakSearchParamSelectBox.lock();
                    if (!lockedSearch || !lockedSelectBox) {
                        return;
                    }
                    std::vector<std::string> filteredValues;
                    const std::string& query = lockedSearch->getText();
                    for (const std::string& value : knownParamValues) {
                        if (gdx::str::contains(value, query, /*ignoreCase=*/true)) {
                            filteredValues.push_back(value);
                        }
                    }
                    lockedSelectBox->setItems(std::move(filteredValues));
                });
            paramTable->add(paramSearchTable).row();
        } else {
            paramTable->add(components::extensions::toLabel("No known values"));
        }

        parameterSelectBoxTable_->add(paramTable).fillY();
    }
}

void UniqueBuilderScreen::UniqueTable::updateUnique() {
    uniqueErrorTable_->clearChildren();
    uniqueErrorTable_->add(components::extensions::toLabel("Errors:")).row();

    models::ruleset::validation::UniqueValidator validator(ruleset_, /*tryFixUnknownUniques=*/true);
    const models::ruleset::unique::Unique uniqueObj(uniqueTextField_->getText());
    const models::ruleset::validation::RulesetErrorList uniqueErrors =
        validator.checkUnique(uniqueObj, nullptr);
    const float stageWidth = stage_ != nullptr ? stage_->getWidth() : 0.0f;
    for (const models::ruleset::validation::RulesetError& error : uniqueErrors) {
        auto label = components::extensions::toLabel(error.text);
        label->setWrap(true);
        uniqueErrorTable_->add(label).width(stageWidth / 2.0f).row();
    }
    if (uniqueErrors.isEmpty()) {
        uniqueErrorTable_->add(components::extensions::toLabel("No errors!"));
    }

    if (onUniqueChange_) {
        onUniqueChange_();
    }
}

void UniqueBuilderScreen::UniqueTable::initialize() {
    onUniqueTargetChange();
    if (initialText_.empty()) {
        return;
    }
    for (models::ruleset::unique::UniqueType type :
         models::ruleset::unique::UniqueTypeUtil::entries()) {
        if (gdx::str::startsWith(
                models::ruleset::unique::UniqueTypeUtil::text(type), initialText_)) {
            uniqueSelectBox_->setSelected(type);
            return;
        }
    }
}

UniqueBuilderScreen::UniqueBuilderScreen(
    models::ruleset::Ruleset ruleset,
    std::optional<models::ruleset::unique::UniqueTarget> selectTarget,
    std::string initialText,
    std::function<void(const std::string&)> onUniqueChosen)
    : BaseScreen(),
      ruleset_(std::move(ruleset)),
      onUniqueChosen_(std::move(onUniqueChosen)) {
    // Exists before mainUniqueTable.initialize() so target/text callbacks can fill it.
    uniqueValidator_ = std::make_unique<models::ruleset::validation::UniqueValidator>(
        ruleset_, /*tryFixUnknownUniques=*/true);
    wholeUniqueErrorTable_ = std::make_shared<gdx::Table>();
    wholeUniqueErrorTable_->defaults().pad(5.0f);

    buildPickerPane();
    setDefaultCloseAction();
    rightSideButton->setVisible(false);
    rightSideButton->setText(onUniqueChosen_ ? "OK" : "Copy to clipboard");
    components::input::onClick(*rightSideButton, [this]() {
        if (!onUniqueChosen_) {
            gdx::Gdx::app().getClipboard().setContents(currentUniqueText_);
        } else {
            onUniqueChosen_(currentUniqueText_);
            getGame().popScreen();
        }
    });
    topTable->defaults().pad(5.0f);

    wholeUniqueErrorTable_->setBackground(
        images::ImageGetter::getWhiteDotDrawable()->tint(gdx::Color::DARK_GRAY));
    descriptionWithPad_->add(wholeUniqueErrorTable_).pad(10.0f).top();
    wholeUniqueErrorTable_->add(components::extensions::toLabel("Whole unique:")).row();

    mainUniqueTable_ = std::make_shared<UniqueTable>(
        /*isMainUnique=*/true,
        ruleset_,
        stage.get(),
        selectTarget,
        std::move(initialText),
        [this]() { updateCurrentUniqueText(); });
    mainUniqueTable_->initialize();
    topTable->add(mainUniqueTable_).row();

    auto modifierTableHolder = std::make_shared<gdx::Table>();
    modifierTableHolder->defaults().pad(5.0f);
    topTable->add(modifierTableHolder).row();

    auto addModifierButton = components::extensions::toTextButton("Add Modifier");
    components::input::onClick(*addModifierButton, [this, modifierTableHolder]() {
        auto modifierTable = std::make_shared<UniqueTable>(
            /*isMainUnique=*/false,
            ruleset_,
            stage.get(),
            std::nullopt,
            std::string{},
            [this]() { updateCurrentUniqueText(); });
        modifierTables_.push_back(modifierTable);
        modifierTableHolder->add(modifierTable).row();
        modifierTable->initialize();
    });
    topTable->add(addModifierButton);
}

UniqueBuilderScreen::~UniqueBuilderScreen() = default;

void UniqueBuilderScreen::buildPickerPane() {
    pickerPane = std::make_shared<gdx::Table>();
    pickerPane->setFillParent(true);
    topTable = std::make_shared<gdx::Table>();
    bottomTable = std::make_shared<gdx::Table>();
    scrollPane = std::make_shared<components::widgets::AutoScrollPane>(topTable);
    closeButton = components::extensions::toTextButton(Constants::close);
    descriptionLabel = std::make_shared<gdx::Label>("");
    descriptionLabel->setWrap(true);
    descriptionWithPad_ = std::make_shared<gdx::Table>();
    descriptionWithPad_->add(descriptionLabel).pad(10.0f).grow();
    descriptionScroll = std::make_shared<components::widgets::AutoScrollPane>(descriptionWithPad_);
    rightSideGroup = std::make_shared<gdx::Group>();
    rightSideButton = components::extensions::toTextButton("");
    components::extensions::disable(*rightSideButton);
    rightSideGroup->addActor(rightSideButton);

    bottomTable->add(closeButton).pad(10.0f);
    bottomTable->add(descriptionScroll).grow();
    bottomTable->add(rightSideGroup).pad(10.0f).right();

    pickerPane->add(scrollPane).grow().row();
    pickerPane->add(bottomTable).growX().maxHeight(150.0f);

    stage->addActor(pickerPane);
    pickerPane->validate();
}

void UniqueBuilderScreen::setDefaultCloseAction() {
    components::input::onActivation(*closeButton, [this]() {
        getGame().popScreen();
    });
    components::input::keyShortcuts(*closeButton).add(components::input::KeyCharAndCode::BACK);
}

void UniqueBuilderScreen::setRightSideButtonEnabled(bool enabled) {
    if (rightSideButton) {
        components::extensions::setEnabled(*rightSideButton, enabled);
    }
}

void UniqueBuilderScreen::updateCurrentUniqueText() {
    std::string joinedModifiers;
    for (const auto& modifierTable : modifierTables_) {
        joinedModifiers += " <" + modifierTable->uniqueTextField_->getText() + ">";
    }
    currentUniqueText_ = mainUniqueTable_->uniqueTextField_->getText() + joinedModifiers;
    descriptionLabel->setText(currentUniqueText_);

    // Fragment tables only prove each piece is well-formed. The assembled unique is authoritative.
    wholeUniqueErrorTable_->clearChildren();
    wholeUniqueErrorTable_->add(components::extensions::toLabel("Whole unique:")).row();
    wholeUniqueErrorTable_->add(components::extensions::toLabel("Errors:")).row();
    const models::ruleset::unique::Unique assembledUnique(
        currentUniqueText_,
        mainUniqueTable_->selectedTarget(),
        std::nullopt);
    const models::ruleset::validation::RulesetErrorList uniqueErrors =
        uniqueValidator_->checkUnique(assembledUnique, nullptr);
    const float stageWidth = stage != nullptr ? stage->getWidth() : 0.0f;
    for (const models::ruleset::validation::RulesetError& error : uniqueErrors) {
        auto label = components::extensions::toLabel(error.text);
        label->setWrap(true);
        wholeUniqueErrorTable_->add(label).width(stageWidth / 2.0f).row();
    }
    if (uniqueErrors.isEmpty()) {
        wholeUniqueErrorTable_->add(components::extensions::toLabel("No errors!"));
    }

    rightSideButton->setVisible(true);
    components::extensions::enable(*rightSideButton);
}

void UniqueBuilderScreen::registerRuntimeHooks() {
    basescreen::BaseScreen::registerRuntimeHooks();

    auto optionsHooks = popups::options::OptionsPopupHelpers::getRuntimeHooks();
    if (!optionsHooks.openUniqueBuilderScreen) {
        optionsHooks.openUniqueBuilderScreen =
            [](const models::ruleset::Ruleset& combinedRuleset) {
                if (UncivGame::isCurrentInitialized()) {
                    UncivGame::current().pushScreen(
                        [rulesetCopy = combinedRuleset]()
                            -> std::shared_ptr<basescreen::BaseScreen> {
                            return std::make_shared<UniqueBuilderScreen>(rulesetCopy);
                        });
                }
            };
    }
    popups::options::OptionsPopupHelpers::setRuntimeHooks(std::move(optionsHooks));
}

} // namespace unciv::ui::screens
