#include "unciv/ui/components/widgets/LanguageTable.hpp"

#include "gdx/Gdx.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/models/metadata/LocaleCode.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/models/translations/Translations.hpp"

#include <algorithm>
#include <cctype>
#include <mutex>
#include <set>
#include <utility>

namespace unciv::ui::components::widgets {

namespace {

std::mutex& languageTableHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

LanguageTable::RuntimeHooks& languageTableHooksSlot() {
    static LanguageTable::RuntimeHooks hooks;
    return hooks;
}

LanguageTable::RuntimeHooks currentLanguageTableHooks() {
    std::lock_guard<std::mutex> lock(languageTableHooksMutex());
    return languageTableHooksSlot();
}

// Fallback key listener handling single-letter round-robin language cycling when
// KeyShortcutDispatcher hook is not installed.
class LetterCycleKeyListener : public gdx::InputListener {
public:
    LetterCycleKeyListener(char targetLetter, std::function<void()> callback)
        : targetUpper_(static_cast<char>(
              std::toupper(static_cast<unsigned char>(targetLetter)))),
          targetKeyCode_(gdx::Input::Keys::valueOf(std::string(1, targetUpper_))),
          callback_(std::move(callback)) {}

    bool keyDown(gdx::InputEvent& event, int keycode) override {
        (void)event;
        if (targetKeyCode_ != -1 && targetKeyCode_ != gdx::Input::Keys::UNKNOWN &&
            keycode == targetKeyCode_) {
            if (callback_) {
                callback_();
            }
            return true;
        }
        return false;
    }

    bool keyTyped(gdx::InputEvent& event, char character) override {
        (void)event;
        if (targetKeyCode_ == -1 || targetKeyCode_ == gdx::Input::Keys::UNKNOWN) {
            const char upper = static_cast<char>(
                std::toupper(static_cast<unsigned char>(character)));
            if (upper == targetUpper_) {
                if (callback_) {
                    callback_();
                }
                return true;
            }
        }
        return false;
    }

private:
    char targetUpper_ = '\0';
    int targetKeyCode_ = gdx::Input::Keys::UNKNOWN;
    std::function<void()> callback_;
};

} // namespace

void LanguageTable::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(languageTableHooksMutex());
    languageTableHooksSlot() = std::move(hooks);
}

LanguageTable::RuntimeHooks LanguageTable::getRuntimeHooks() {
    return currentLanguageTableHooks();
}

void LanguageTable::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(languageTableHooksMutex());
    languageTableHooksSlot() = RuntimeHooks{};
}

const models::skins::SkinStrings& LanguageTable::resolveSkinStrings() {
    const RuntimeHooks hooks = currentLanguageTableHooks();
    if (hooks.getSkinStrings) {
        if (const auto* skinStrings = hooks.getSkinStrings()) {
            return *skinStrings;
        }
    }
    static const models::skins::SkinStrings fallbackSkinStrings;
    return fallbackSkinStrings;
}

gdx::Color LanguageTable::darkenColor(const gdx::Color& color, float amount) {
    gdx::Color copy = color.cpy();
    copy.lerp(gdx::Color::BLACK, amount);
    return copy;
}

std::shared_ptr<gdx::Label> LanguageTable::makeLabel(const std::string& text,
                                                     const gdx::Color& color) {
    const RuntimeHooks hooks = currentLanguageTableHooks();
    if (hooks.createLabel) {
        if (auto lbl = hooks.createLabel(text, color)) {
            return lbl;
        }
    }
    gdx::Label::LabelStyle style;
    style.fontColor = color;
    return std::make_shared<gdx::Label>(models::translations::tr(text), style);
}

LanguageTable::LanguageTable(std::string languageName,
                             models::translations::CompletionPercentage percentCompleteValue,
                             const DiacriticRemapper& diacriticRemapper)
    : language(std::move(languageName)),
      percentComplete(percentCompleteValue) {
    const auto& skinStrings = resolveSkinStrings();
    baseColor_ = skinStrings.skinConfig.baseColor;
    darkBaseColor_ = darkenColor(baseColor_, 0.5f);

    pad(10.0f);
    defaults().pad(10.0f);
    left();

    const RuntimeHooks hooks = currentLanguageTableHooks();
    const std::string flagPath = "FlagIcons/" + language;
    const bool hasFlag = hooks.imageExists ? hooks.imageExists(flagPath) : false;
    if (hasFlag) {
        std::shared_ptr<gdx::Image> flagImage =
            hooks.getImage ? hooks.getImage(flagPath) : std::make_shared<gdx::Image>();
        const float descenderHeight =
            hooks.getDescenderHeight
                ? hooks.getDescenderHeight(Constants::defaultFontSize)
                : (0.2f * static_cast<float>(Constants::defaultFontSize) + 2.25f);
        add(flagImage).size(40.0f).padBottom(10.0f + descenderHeight);
    } else {
        add(std::make_shared<gdx::Actor>()).minWidth(40.0f);
    }

    const std::string englishExonym = gdx::str::replaceAll(language, "_", " ");
    const auto withPercentLabel = [this](const std::string& name) {
        return makeLabel(name + " ({" + percentComplete.toDisplayString() + "}%)");
    };
    const auto secondaryLabel = [](const std::string& name) {
        return makeLabel(name + "{}", gdx::Color::LIGHT_GRAY);
    };

    std::optional<std::string> endonym;
    if (const auto localeCode = models::metadata::findLocaleCode(language); localeCode.has_value()) {
        const std::string& candidate = models::metadata::localeCodeEndonym(*localeCode);
        if (candidate != language) {
            endonym = candidate;
        }
    }

    if (!endonym.has_value()) {
        add(withPercentLabel(englishExonym));
    } else {
        const std::string endonymTranslated =
            diacriticRemapper ? diacriticRemapper(*endonym) : *endonym;
        auto inner = std::make_shared<gdx::Table>();
        inner->add(withPercentLabel(endonymTranslated)).growX().row();
        inner->add(secondaryLabel(englishExonym)).growX();
        add(inner);
    }

    update("");
    setTouchable(gdx::Touchable::enabled);
    pack();
}

void LanguageTable::update(const std::string& chosenLanguage) {
    const auto& skinStrings = resolveSkinStrings();
    setBackground(skinStrings.getUiBackground(
        "LanguagePickerScreen/LanguageTable",
        std::nullopt,
        chosenLanguage == language ? baseColor_ : darkBaseColor_));
}

std::vector<std::shared_ptr<LanguageTable>> LanguageTable::addLanguageTables(
    gdx::Table& targetTable, float expectedWidth) {
    std::vector<std::shared_ptr<LanguageTable>> languageTables;

    const RuntimeHooks hooks = currentLanguageTableHooks();
    DiacriticRemapper diacriticRemapper;
    if (hooks.createDiacriticRemapper) {
        diacriticRemapper = hooks.createDiacriticRemapper();
    }

    const std::string disclaimerText =
        "Please note that translations are a community-based work in progress and are"
        " INCOMPLETE! The percentage shown is how much of the language is translated in-game."
        " If you want to help translating the game into your language, click here.";
    const std::string disclaimerLink =
        std::string(Constants::wikiURL) + "Translating/Translating/";

    if (hooks.renderDisclaimer) {
        auto disclaimerActor = hooks.renderDisclaimer(
            disclaimerText, disclaimerLink, 15, expectedWidth);
        targetTable.add(disclaimerActor).pad(5.0f).row();
    } else {
        auto disclaimerTable = std::make_shared<gdx::Table>();
        auto lbl = makeLabel(disclaimerText, gdx::Color::WHITE);
        lbl->setWrap(true);
        lbl->setFontScale(15.0f / 100.0f);
        lbl->addListener(std::make_shared<gdx::ClickListener>(
            [disclaimerLink]() { gdx::Gdx::net().openURI(disclaimerLink); }));
        if (expectedWidth > 0.0f) {
            disclaimerTable->add(lbl).width(expectedWidth).align(gdx::Align::left).row();
        } else {
            disclaimerTable->add(lbl).align(gdx::Align::left).row();
        }
        disclaimerTable->pack();
        targetTable.add(disclaimerTable).pad(5.0f).row();
    }

    auto tableLanguages = std::make_shared<gdx::Table>();
    tableLanguages->defaults().fillX().pad(10.0f);

    const std::string systemLanguage = models::metadata::getSystemLanguage();

    const auto& translations = UncivGame::isCurrentInitialized()
                                   ? UncivGame::current().translations
                                   : models::translations::Translations::current();
    const auto& languageCompletionPercentage = translations.percentCompleteOfLanguages;

    languageTables.reserve(languageCompletionPercentage.size());
    for (const auto& [langName, completion] : languageCompletionPercentage) {
        const auto resolvedPct =
            (langName == Constants::english)
                ? models::translations::CompletionPercentage::COMPLETE
                : completion;
        std::shared_ptr<LanguageTable> rowTable(
            new LanguageTable(langName, resolvedPct, diacriticRemapper));
        languageTables.push_back(std::move(rowTable));
    }

    // Mirrors:
    // compareBy<LanguageTable> { it.language != Constants.english }
    //     .thenBy { it.language != systemLanguage }
    //     .thenByDescending { it.percentComplete }
    std::stable_sort(
        languageTables.begin(),
        languageTables.end(),
        [&systemLanguage](const std::shared_ptr<LanguageTable>& a,
                          const std::shared_ptr<LanguageTable>& b) {
            const bool aNotEnglish = (a->language != Constants::english);
            const bool bNotEnglish = (b->language != Constants::english);
            if (aNotEnglish != bNotEnglish) {
                return aNotEnglish < bNotEnglish;
            }
            const bool aNotSystem = (a->language != systemLanguage);
            const bool bNotSystem = (b->language != systemLanguage);
            if (aNotSystem != bNotSystem) {
                return aNotSystem < bNotSystem;
            }
            return a->percentComplete > b->percentComplete;
        });

    for (const auto& langTable : languageTables) {
        tableLanguages->add(langTable).row();
    }
    targetTable.add(tableLanguages).row();

    return languageTables;
}

void LanguageTable::addLanguageKeyShortcuts(
    gdx::Actor& actor,
    const std::vector<std::shared_ptr<LanguageTable>>& languageTables,
    std::function<std::string()> getSelection,
    std::function<void(const std::string&)> action) {
    // Share language names snapshot and callbacks across all installed letter handlers.
    auto languageNames = std::make_shared<std::vector<std::string>>();
    languageNames->reserve(languageTables.size());
    std::set<char> letters;
    for (const auto& tbl : languageTables) {
        if (!tbl || tbl->language.empty()) {
            continue;
        }
        languageNames->push_back(tbl->language);
        letters.insert(tbl->language.front());
    }

    auto getSelectionPtr = std::make_shared<std::function<std::string()>>(std::move(getSelection));
    auto actionPtr =
        std::make_shared<std::function<void(const std::string&)>>(std::move(action));

    const RuntimeHooks hooks = currentLanguageTableHooks();
    for (char letter : letters) {
        auto activation = [languageNames, getSelectionPtr, actionPtr, letter]() {
            std::vector<std::string> candidates;
            for (const auto& lang : *languageNames) {
                if (!lang.empty() && lang.front() == letter) {
                    candidates.push_back(lang);
                }
            }
            if (candidates.empty()) {
                return;
            }
            if (candidates.size() == 1) {
                if (*actionPtr) {
                    (*actionPtr)(candidates.front());
                }
                return;
            }
            const std::string currentSelection = (*getSelectionPtr) ? (*getSelectionPtr)() : "";
            int currentIndex = -1;
            for (int i = 0; i < static_cast<int>(candidates.size()); ++i) {
                if (candidates[static_cast<std::size_t>(i)] == currentSelection) {
                    currentIndex = i;
                    break;
                }
            }
            const std::size_t nextIndex =
                static_cast<std::size_t>((currentIndex + 1) % static_cast<int>(candidates.size()));
            if (*actionPtr) {
                (*actionPtr)(candidates[nextIndex]);
            }
        };

        if (hooks.addLetterKeyShortcut) {
            hooks.addLetterKeyShortcut(actor, letter, std::move(activation));
        } else {
            actor.addListener(
                std::make_shared<LetterCycleKeyListener>(letter, std::move(activation)));
        }
    }
}

} // namespace unciv::ui::components::widgets
