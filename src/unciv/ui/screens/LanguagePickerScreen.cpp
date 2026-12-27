#include "unciv/ui/screens/LanguagePickerScreen.hpp"

#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/metadata/LocaleCode.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/models/translations/Translations.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/screens/mainmenuscreen/MainMenuScreen.hpp"

#include <memory>
#include <string>
#include <utility>

namespace unciv::ui::screens {

LanguagePickerScreen::LanguagePickerScreen() : BaseScreen() {
    buildPickerPane();

    chosenLanguage_ = models::metadata::getSystemLanguage();

    closeButton->setVisible(false);

    languageTables_ = components::widgets::LanguageTable::addLanguageTables(
        *topTable, stage->getWidth() - 60.0f);

    for (const auto& languageTable : languageTables_) {
        const std::string language = languageTable->language;
        components::input::onClick(*languageTable, [this, language]() {
            onChoice(language);
        });
    }

    components::widgets::LanguageTable::addLanguageKeyShortcuts(
        *topTable,
        languageTables_,
        [this]() { return chosenLanguage_; },
        [this](const std::string& language) {
            onChoice(language);
            for (const auto& table : languageTables_) {
                if (table->language == language) {
                    components::extensions::scrollTo(*scrollPane, *table, true);
                    return;
                }
            }
        });

    rightSideButton->setText(models::translations::tr("Pick language"));
    components::input::onActivation(*rightSideButton, [this]() {
        pickLanguage();
    });
    components::input::keyShortcuts(*rightSideButton).add(components::input::KeyCharAndCode::RETURN);
    if (!chosenLanguage_.empty()) {
        onChoice();
    }
}

void LanguagePickerScreen::buildPickerPane() {
    pickerPane = std::make_shared<gdx::Table>();
    pickerPane->setFillParent(true);
    topTable = std::make_shared<gdx::Table>();
    bottomTable = std::make_shared<gdx::Table>();
    scrollPane = std::make_shared<components::widgets::AutoScrollPane>(topTable);
    closeButton = components::extensions::toTextButton(Constants::close);
    descriptionLabel = std::make_shared<gdx::Label>("");
    descriptionLabel->setWrap(true);
    rightSideGroup = std::make_shared<gdx::Group>();
    rightSideButton = components::extensions::toTextButton("");
    components::extensions::disable(*rightSideButton);
    rightSideGroup->addActor(rightSideButton);

    auto descriptionWithPad = std::make_shared<gdx::Table>();
    descriptionWithPad->add(descriptionLabel).pad(10.0f).grow();
    descriptionScroll = std::make_shared<components::widgets::AutoScrollPane>(descriptionWithPad);

    bottomTable->add(closeButton).pad(10.0f);
    bottomTable->add(descriptionScroll).grow();
    bottomTable->add(rightSideGroup).pad(10.0f).right();

    pickerPane->add(scrollPane).grow().row();
    pickerPane->add(bottomTable).growX().maxHeight(150.0f);

    stage->addActor(pickerPane);
    pickerPane->validate();
}

void LanguagePickerScreen::setDefaultCloseAction() {
    components::input::onActivation(*closeButton, [this]() {
        getGame().popScreen();
    });
    components::input::keyShortcuts(*closeButton).add(components::input::KeyCharAndCode::BACK);
}

void LanguagePickerScreen::setRightSideButtonEnabled(bool enabled) {
    if (rightSideButton) {
        components::extensions::setEnabled(*rightSideButton, enabled);
    }
}

void LanguagePickerScreen::update() {
    for (const auto& languageTable : languageTables_) {
        languageTable->update(chosenLanguage_);
    }
}

void LanguagePickerScreen::onChoice(const std::string& choice) {
    chosenLanguage_ = choice;
    onChoice();
}

void LanguagePickerScreen::onChoice() {
    components::extensions::enable(*rightSideButton);
    update();
}

void LanguagePickerScreen::pickLanguage() {
    UncivGame& currentGame = getGame();
    currentGame.settings.language = chosenLanguage_;
    currentGame.settings.updateLocaleFromLanguage();
    // Mark so the picker isn't called on next launch.
    currentGame.settings.isFreshlyCreated = false;
    currentGame.settings.save();

    currentGame.translations.tryReadTranslationForCurrentLanguage();
    currentGame.replaceCurrentScreen([]() -> std::shared_ptr<basescreen::BaseScreen> {
        return std::make_shared<mainmenuscreen::MainMenuScreen>();
    });
}

void LanguagePickerScreen::registerRuntimeHooks() {
    basescreen::BaseScreen::registerRuntimeHooks();

    auto hooks = UncivGame::getRuntimeHooks();
    if (!hooks.createLanguagePickerScreen) {
        hooks.createLanguagePickerScreen = []() -> std::shared_ptr<basescreen::BaseScreen> {
            return std::make_shared<LanguagePickerScreen>();
        };
    }
    UncivGame::setRuntimeHooks(std::move(hooks));
}

} // namespace unciv::ui::screens
