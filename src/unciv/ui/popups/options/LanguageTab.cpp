#include "unciv/ui/popups/options/LanguageTab.hpp"

#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"

namespace unciv::ui::popups::options {

LanguageTab::LanguageTab(OptionsPopup& optionsPopup)
    : OptionsPopupTab(optionsPopup), chosenLanguage_(settings.language) {
    pad(0.0f);
    defaults().pad(0.0f);
}

const std::vector<std::shared_ptr<components::widgets::LanguageTable>>&
LanguageTab::getLanguageTables() {
    if (!languageTablesInitialized_) {
        languageTablesInitialized_ = true;
        const float tabsPrefWidth = optionsPopup.tabs ? optionsPopup.tabs->getPrefWidth() : 0.0f;
        languageTables_ = components::widgets::LanguageTable::addLanguageTables(
            *this, tabsPrefWidth * 0.9f - 10.0f);
    }
    return languageTables_;
}

void LanguageTab::lateInitialize() {
    const auto& tables = getLanguageTables();
    for (const auto& langTable : tables) {
        if (!langTable) {
            continue;
        }
        const std::string languageName = langTable->language;
        components::input::onClick(*langTable, [this, languageName]() {
            chosenLanguage_ = languageName;
            updateSelection();
        });
    }

    components::widgets::LanguageTable::addLanguageKeyShortcuts(
        *this,
        tables,
        [this]() { return chosenLanguage_; },
        [this](const std::string& languageName) {
            chosenLanguage_ = languageName;
            auto* pager =
                components::extensions::getAscendant<components::widgets::TabbedPager>(*this);
            if (pager == nullptr) {
                return;
            }
            activated(pager->getActivePage(), "", *pager);
        });

    OptionsPopupTab::lateInitialize();
}

void LanguageTab::selectLanguage() {
    settings.language = chosenLanguage_;
    settings.updateLocaleFromLanguage();
    game.translations.tryReadTranslationForCurrentLanguage();
    reloadWorldAndOptions();
}

void LanguageTab::updateSelection() {
    for (const auto& langTable : getLanguageTables()) {
        if (langTable) {
            langTable->update(chosenLanguage_);
        }
    }
    if (chosenLanguage_ != settings.language) {
        selectLanguage();
    }
}

void LanguageTab::activated(int index,
                            const std::string& caption,
                            components::widgets::TabbedPager& pager) {
    OptionsPopupTab::activated(index, caption, pager);
    updateSelection();

    const auto& tables = getLanguageTables();
    for (const auto& langTable : tables) {
        if (langTable && langTable->language == chosenLanguage_) {
            pager.pageScrollTo(*langTable, true);
            return;
        }
    }
}

} // namespace unciv::ui::popups::options
