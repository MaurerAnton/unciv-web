#include "unciv/ui/popups/options/OptionsPopupPages.hpp"

#include "gdx/Gdx.hpp"
#include "unciv/GUI.hpp"
#include "unciv/models/metadata/BaseRuleset.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/popups/options/AboutTab.hpp"
#include "unciv/ui/popups/options/AdvancedTab.hpp"
#include "unciv/ui/popups/options/AutomationTab.hpp"
#include "unciv/ui/popups/options/DebugTab.hpp"
#include "unciv/ui/popups/options/DisplayTab.hpp"
#include "unciv/ui/popups/options/GameplayTab.hpp"
#include "unciv/ui/popups/options/KeyBindingsTab.hpp"
#include "unciv/ui/popups/options/LanguageTab.hpp"
#include "unciv/ui/popups/options/ModCheckTab.hpp"
#include "unciv/ui/popups/options/MultiplayerTab.hpp"
#include "unciv/ui/popups/options/OptionsPopup.hpp"
#include "unciv/ui/popups/options/OptionsPopupTab.hpp"
#include "unciv/ui/popups/options/SoundTab.hpp"

#include <ostream>
#include <stdexcept>

namespace unciv::ui::popups::options {

namespace {

struct PageMeta {
    OptionsPopupPages page;
    std::string name;
    std::string label;
    std::string iconPath;
};

const std::array<PageMeta, OPTIONS_POPUP_PAGES_COUNT>& pageMetadataTable() {
    static const std::array<PageMeta, OPTIONS_POPUP_PAGES_COUNT> kTable = {{
        {OptionsPopupPages::About, "About", "About", "Icons/Unciv128.png"},
        {OptionsPopupPages::Display, "Display", "Display", "UnitPromotionIcons/Scouting"},
        {OptionsPopupPages::Gameplay, "Gameplay", "Gameplay", "OtherIcons/Options"},
        {OptionsPopupPages::Automation, "Automation", "Automation", "OtherIcons/NationSwap"},
        {OptionsPopupPages::Language, "Language", "Language", "FlagIcons/"},
        {OptionsPopupPages::Sound, "Sound", "Sound", "OtherIcons/Speaker"},
        {OptionsPopupPages::Multiplayer, "Multiplayer", "Multiplayer", "OtherIcons/Multiplayer"},
        {OptionsPopupPages::Keys, "Keys", "Keys", "OtherIcons/Keyboard"},
        {OptionsPopupPages::Advanced, "Advanced", "Advanced", "OtherIcons/Settings"},
        {OptionsPopupPages::ModCheck, "ModCheck", "Locate mod errors", "OtherIcons/Mods"},
        {OptionsPopupPages::Debug, "Debug", "Debug", "OtherIcons/SecretOptions"}
    }};
    return kTable;
}

const PageMeta& metadataFor(OptionsPopupPages page) {
    const auto idx = static_cast<std::size_t>(page);
    if (idx < OPTIONS_POPUP_PAGES_COUNT) {
        return pageMetadataTable()[idx];
    }
    return pageMetadataTable()[0];
}

} // namespace

const std::array<OptionsPopupPages, OPTIONS_POPUP_PAGES_COUNT>& OptionsPopupPagesUtil::entries() {
    static constexpr std::array<OptionsPopupPages, OPTIONS_POPUP_PAGES_COUNT> kEntries = {
        OptionsPopupPages::About,
        OptionsPopupPages::Display,
        OptionsPopupPages::Gameplay,
        OptionsPopupPages::Automation,
        OptionsPopupPages::Language,
        OptionsPopupPages::Sound,
        OptionsPopupPages::Multiplayer,
        OptionsPopupPages::Keys,
        OptionsPopupPages::Advanced,
        OptionsPopupPages::ModCheck,
        OptionsPopupPages::Debug
    };
    return kEntries;
}

const std::array<OptionsPopupPages, OPTIONS_POPUP_PAGES_COUNT>& OptionsPopupPagesUtil::values() {
    return entries();
}

const std::string& OptionsPopupPagesUtil::name(OptionsPopupPages page) {
    return metadataFor(page).name;
}

const std::string& OptionsPopupPagesUtil::label(OptionsPopupPages page) {
    return metadataFor(page).label;
}

const std::string& OptionsPopupPagesUtil::iconPath(OptionsPopupPages page) {
    return metadataFor(page).iconPath;
}

int OptionsPopupPagesUtil::ordinal(OptionsPopupPages page) noexcept {
    return static_cast<int>(page);
}

bool OptionsPopupPagesUtil::visible(OptionsPopupPages page, bool withDebug) {
    switch (page) {
        case OptionsPopupPages::Keys:
            return GUI::keyboardAvailable();
        case OptionsPopupPages::ModCheck:
            return models::ruleset::RulesetCache::instance().size() >
                   models::metadata::allBaseRulesets().size();
        case OptionsPopupPages::Debug:
            return withDebug ||
                   (gdx::Gdx::isInitialized() &&
                    components::extensions::areSecretKeysPressed(gdx::Gdx::input()));
        case OptionsPopupPages::About:
        case OptionsPopupPages::Display:
        case OptionsPopupPages::Gameplay:
        case OptionsPopupPages::Automation:
        case OptionsPopupPages::Language:
        case OptionsPopupPages::Sound:
        case OptionsPopupPages::Multiplayer:
        case OptionsPopupPages::Advanced:
            return true;
    }
    return true;
}

std::shared_ptr<gdx::Image> OptionsPopupPagesUtil::getIcon(OptionsPopupPages page,
                                                           const std::string& language) {
    const std::string& path = iconPath(page);
    if (page == OptionsPopupPages::Language) {
        const std::string flagPath = path + language;
        if (images::ImageGetter::imageExists(flagPath)) {
            return images::ImageGetter::getImage(flagPath);
        }
        return images::ImageGetter::getImage("OtherIcons/ExclamationMark");
    }
    if (gdx::str::endsWith(path, ".png")) {
        return images::ImageGetter::getExternalImage(path);
    }
    return images::ImageGetter::getImage(path);
}

std::shared_ptr<OptionsPopupTab> OptionsPopupPagesUtil::getContent(OptionsPopupPages page,
                                                                   OptionsPopup& optionsPopup) {
    switch (page) {
        case OptionsPopupPages::About:
            return std::make_shared<AboutTab>(optionsPopup);
        case OptionsPopupPages::Display:
            return std::make_shared<DisplayTab>(optionsPopup);
        case OptionsPopupPages::Gameplay:
            return std::make_shared<GameplayTab>(optionsPopup);
        case OptionsPopupPages::Automation:
            return std::make_shared<AutomationTab>(optionsPopup);
        case OptionsPopupPages::Language:
            return std::make_shared<LanguageTab>(optionsPopup);
        case OptionsPopupPages::Sound:
            return std::make_shared<SoundTab>(optionsPopup);
        case OptionsPopupPages::Multiplayer:
            return std::make_shared<MultiplayerTab>(optionsPopup);
        case OptionsPopupPages::Keys:
            // 40 = padding
            return std::make_shared<KeyBindingsTab>(optionsPopup, optionsPopup.tabMinWidth - 40.0f);
        case OptionsPopupPages::Advanced:
            return std::make_shared<AdvancedTab>(optionsPopup);
        case OptionsPopupPages::ModCheck:
            return std::make_shared<ModCheckTab>(optionsPopup);
        case OptionsPopupPages::Debug:
            return std::make_shared<DebugTab>(optionsPopup);
    }
    return std::make_shared<GameplayTab>(optionsPopup);
}

OptionsPopupPages OptionsPopupPagesUtil::get(int ordinalValue) {
    for (OptionsPopupPages page : entries()) {
        if (ordinal(page) == ordinalValue) {
            return page;
        }
    }
    throw std::out_of_range("OptionsPopupPages ordinal out of range: " +
                            std::to_string(ordinalValue));
}

OptionsPopupPages OptionsPopupPagesUtil::valueOf(std::string_view pageName) {
    if (auto found = safeValueOf(pageName)) {
        return *found;
    }
    throw std::invalid_argument("Unknown OptionsPopupPages constant: " + std::string(pageName));
}

std::optional<OptionsPopupPages> OptionsPopupPagesUtil::safeValueOf(std::string_view pageName) {
    for (const auto& meta : pageMetadataTable()) {
        if (meta.name == pageName) {
            return meta.page;
        }
    }
    return std::nullopt;
}

bool OptionsPopupPagesUtil::isValid(std::string_view pageName) {
    return safeValueOf(pageName).has_value();
}

const gdx::OrderedSet<std::string>& OptionsPopupPagesUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = []() {
        gdx::OrderedSet<std::string> set;
        for (const auto& meta : pageMetadataTable()) {
            set.insert(meta.name);
        }
        return set;
    }();
    return kNames;
}

nlohmann::json OptionsPopupPagesUtil::toJson(OptionsPopupPages page) {
    return name(page);
}

OptionsPopupPages OptionsPopupPagesUtil::fromJson(const nlohmann::json& j) {
    if (j.is_string()) {
        return valueOf(j.get<std::string>());
    }
    if (j.is_number_integer()) {
        return get(j.get<int>());
    }
    throw std::invalid_argument("Invalid JSON value for OptionsPopupPages");
}

const std::string& optionsPopupPageName(OptionsPopupPages page) {
    return OptionsPopupPagesUtil::name(page);
}

const std::string& optionsPopupPageLabel(OptionsPopupPages page) {
    return OptionsPopupPagesUtil::label(page);
}

const std::string& optionsPopupPageIconPath(OptionsPopupPages page) {
    return OptionsPopupPagesUtil::iconPath(page);
}

int optionsPopupPageOrdinal(OptionsPopupPages page) noexcept {
    return OptionsPopupPagesUtil::ordinal(page);
}

std::ostream& operator<<(std::ostream& os, OptionsPopupPages page) {
    return os << OptionsPopupPagesUtil::name(page);
}

void to_json(nlohmann::json& j, OptionsPopupPages page) {
    j = OptionsPopupPagesUtil::toJson(page);
}

void from_json(const nlohmann::json& j, OptionsPopupPages& page) {
    page = OptionsPopupPagesUtil::fromJson(j);
}

} // namespace unciv::ui::popups::options
