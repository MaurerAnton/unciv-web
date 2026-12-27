#include "unciv/ui/screens/modmanager/ModManagementOptions.hpp"

#include "gdx/Graphics.hpp"
#include "unciv/Constants.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/UncivTooltip.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/fonts/Fonts.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/screens/modmanager/ModManagementScreen.hpp"

#include <algorithm>
#include <cctype>
#include <string_view>
#include <utility>
#include <vector>

namespace unciv::ui::screens::modmanager {

namespace {

int compareIgnoreCase(std::string_view a, std::string_view b) noexcept {
    const std::size_t minLen = (std::min)(a.size(), b.size());
    for (std::size_t i = 0; i < minLen; ++i) {
        const int ca = std::tolower(static_cast<unsigned char>(a[i]));
        const int cb = std::tolower(static_cast<unsigned char>(b[i]));
        if (ca != cb) {
            return ca - cb;
        }
    }
    if (a.size() < b.size()) {
        return -1;
    }
    if (a.size() > b.size()) {
        return 1;
    }
    return 0;
}

int intSign(int value) noexcept {
    if (value > 0) {
        return 1;
    }
    if (value < 0) {
        return -1;
    }
    return 0;
}

} // namespace

// ============================================================================
// Companion comparators
// ============================================================================

int ModManagementOptions::compareByName(const ModUIData& mod1, const ModUIData& mod2) {
    return compareIgnoreCase(mod1.name, mod2.name);
}

int ModManagementOptions::compareByNameDesc(const ModUIData& mod1, const ModUIData& mod2) {
    return compareIgnoreCase(mod2.name, mod1.name);
}

int ModManagementOptions::compareByDate(const ModUIData& mod1, const ModUIData& mod2) {
    // lastUpdated is compared as string, which is valid because it uses ISO format.
    return mod1.lastUpdated().compare(mod2.lastUpdated());
}

int ModManagementOptions::compareByDateDesc(const ModUIData& mod1, const ModUIData& mod2) {
    return mod2.lastUpdated().compare(mod1.lastUpdated());
}

int ModManagementOptions::compareByStars(const ModUIData& mod1, const ModUIData& mod2) {
    return 10 * (mod2.stargazers() - mod1.stargazers()) +
           intSign(compareIgnoreCase(mod1.name, mod2.name));
}

int ModManagementOptions::compareByStatus(const ModUIData& mod1, const ModUIData& mod2) {
    return 10 * (mod2.stateSortWeight() - mod1.stateSortWeight()) +
           intSign(compareIgnoreCase(mod1.name, mod2.name));
}

const ModManagementOptions::ModComparator ModManagementOptions::sortByName{
    &ModManagementOptions::compareByName};
const ModManagementOptions::ModComparator ModManagementOptions::sortByNameDesc{
    &ModManagementOptions::compareByNameDesc};
const ModManagementOptions::ModComparator ModManagementOptions::sortByDate{
    &ModManagementOptions::compareByDate};
const ModManagementOptions::ModComparator ModManagementOptions::sortByDateDesc{
    &ModManagementOptions::compareByDateDesc};
const ModManagementOptions::ModComparator ModManagementOptions::sortByStars{
    &ModManagementOptions::compareByStars};
const ModManagementOptions::ModComparator ModManagementOptions::sortByStatus{
    &ModManagementOptions::compareByStatus};

// ============================================================================
// SortType helpers
// ============================================================================

const std::array<ModManagementOptions::SortType, ModManagementOptions::kSortTypeCount>&
ModManagementOptions::sortTypeEntries() {
    static constexpr std::array<SortType, kSortTypeCount> kEntries = {
        SortType::Name,
        SortType::NameDesc,
        SortType::Date,
        SortType::DateDesc,
        SortType::Stars,
        SortType::Status
    };
    return kEntries;
}

std::string ModManagementOptions::sortTypeLabel(SortType type) {
    switch (type) {
        case SortType::Name:
            return std::string("Name ") + components::fonts::Fonts::sortUpArrowStr;
        case SortType::NameDesc:
            return std::string("Name ") + components::fonts::Fonts::sortDownArrowStr;
        case SortType::Date:
            return std::string("Date ") + components::fonts::Fonts::sortUpArrowStr;
        case SortType::DateDesc:
            return std::string("Date ") + components::fonts::Fonts::sortDownArrowStr;
        case SortType::Stars:
            return std::string("Stars ") + components::fonts::Fonts::sortDownArrowStr;
        case SortType::Status:
            return std::string("Status ") + components::fonts::Fonts::sortDownArrowStr;
    }
    return std::string("Name ") + components::fonts::Fonts::sortUpArrowStr;
}

std::string ModManagementOptions::sortTypeSymbols(SortType type) {
    switch (type) {
        case SortType::Name:
            return std::string(components::fonts::Fonts::sortUpArrowStr);
        case SortType::NameDesc:
            return std::string(components::fonts::Fonts::sortDownArrowStr);
        case SortType::Date:
            return std::string(components::fonts::Fonts::clockStr) +
                   components::fonts::Fonts::sortUpArrowStr;
        case SortType::DateDesc:
            return std::string(components::fonts::Fonts::clockStr) +
                   components::fonts::Fonts::sortDownArrowStr;
        case SortType::Stars:
            return std::string(components::fonts::Fonts::starStr) +
                   components::fonts::Fonts::sortDownArrowStr;
        case SortType::Status:
            return std::string(components::fonts::Fonts::statusStr) +
                   components::fonts::Fonts::sortDownArrowStr;
    }
    return std::string(components::fonts::Fonts::sortUpArrowStr);
}

ModManagementOptions::ModComparator ModManagementOptions::sortTypeComparator(SortType type) {
    switch (type) {
        case SortType::Name:
            return sortByName;
        case SortType::NameDesc:
            return sortByNameDesc;
        case SortType::Date:
            return sortByDate;
        case SortType::DateDesc:
            return sortByDateDesc;
        case SortType::Stars:
            return sortByStars;
        case SortType::Status:
            return sortByStatus;
    }
    return sortByName;
}

ModManagementOptions::SortType ModManagementOptions::nextSortType(SortType type) {
    const auto& entries = sortTypeEntries();
    const std::size_t ordinal = static_cast<std::size_t>(type);
    return entries[(ordinal + 1U) % entries.size()];
}

ModManagementOptions::SortType ModManagementOptions::sortTypeFromSelectBox(
    const components::widgets::TranslatedSelectBox& selectBox) {
    const auto selected = selectBox.getSelected();
    if (!selected.has_value()) {
        return SortType::Name;
    }
    for (const SortType entry : sortTypeEntries()) {
        if (sortTypeLabel(entry) == selected->value) {
            return entry;
        }
    }
    return SortType::Name;
}

// ============================================================================
// ModManagementOptions instance
// ============================================================================

ModManagementOptions::ModManagementOptions(ModManagementScreen& modManagementScreen)
    : category(models::metadata::ModCategories::defaultCategory()),
      modManagementScreen_(modManagementScreen),
      textField_(std::make_shared<components::widgets::UncivTextField>("Enter search text")) {
    searchIcon_ = components::extensions::surroundWithCircle(
        images::ImageGetter::getImage("OtherIcons/Search"),
        50.0f,
        /*resizeActor=*/true,
        gdx::Color::CLEAR);

    std::vector<std::string> installedSortLabels;
    std::vector<std::string> onlineSortLabels;
    installedSortLabels.reserve(kSortTypeCount - 1U);
    onlineSortLabels.reserve(kSortTypeCount);
    for (const SortType sort : sortTypeEntries()) {
        const std::string label = sortTypeLabel(sort);
        if (sort != SortType::Stars) {
            installedSortLabels.push_back(label);
        }
        onlineSortLabels.push_back(label);
    }

    sortInstalledSelect_ = std::make_shared<components::widgets::TranslatedSelectBox>(
        installedSortLabels, sortTypeLabel(sortInstalled));
    components::input::onChange(*sortInstalledSelect_, [this](gdx::ChangeEvent*) {
        sortInstalled = sortTypeFromSelectBox(*sortInstalledSelect_);
        modManagementScreen_.refreshInstalledModTable();
    });

    sortOnlineSelect_ = std::make_shared<components::widgets::TranslatedSelectBox>(
        onlineSortLabels, sortTypeLabel(sortOnline));
    components::input::onChange(*sortOnlineSelect_, [this](gdx::ChangeEvent*) {
        sortOnline = sortTypeFromSelectBox(*sortOnlineSelect_);
        modManagementScreen_.refreshOnlineModTable();
    });

    std::vector<std::string> categoryLabels;
    const auto visibleCategories = models::metadata::ModCategories::asSequence();
    categoryLabels.reserve(visibleCategories.size());
    for (const auto& cat : visibleCategories) {
        categoryLabels.push_back(cat.label);
    }
    categorySelect_ = std::make_shared<components::widgets::TranslatedSelectBox>(
        categoryLabels, category.label);
    components::input::onChange(*categorySelect_, [this](gdx::ChangeEvent*) {
        category = models::metadata::ModCategories::fromSelectBox(*categorySelect_);
        modManagementScreen_.refreshInstalledModTable();
        modManagementScreen_.refreshOnlineModTable();
    });

    components::widgets::ExpanderTab::Config expanderConfig;
    expanderConfig.title = "Sort and Filter";
    expanderConfig.fontSize = Constants::defaultFontSize;
    expanderConfig.startsOutOpened = false;
    expanderConfig.defaultPad = 2.5f;
    expanderConfig.headerPad = 15.0f;
    expanderConfig.expanderWidth = 360.0f;
    expanderConfig.onChange = [this]() {
        if (expanderChangeEvent) {
            expanderChangeEvent();
        }
    };
    expanderConfig.initContent = [this](gdx::Table& it) {
        it.setBackground(modManagementScreen_.getSkinStrings().getUiBackground(
            "ModManagementOptions/ExpanderTab",
            std::nullopt,
            gdx::Color(0x203050FFu)));
        it.pad(7.5f);

        auto filterRow = std::make_shared<gdx::Table>();
        filterRow->add(components::extensions::toLabel("Filter:")).left();
        filterRow->add(textField_).pad(0.0f, 5.0f, 0.0f, 5.0f).growX();
        filterRow->add(searchIcon_).right();
        it.add(std::move(filterRow)).colspan(2).growX().padBottom(7.5f).row();

        it.add(components::extensions::toLabel("Category:")).left();
        it.add(categorySelect_).right().padBottom(7.5f).row();
        it.add(components::extensions::toLabel("Sort Current:")).left();
        it.add(sortInstalledSelect_).right().padBottom(7.5f).row();
        it.add(components::extensions::toLabel("Sort Downloadable:")).left();
        it.add(sortOnlineSelect_).right().row();
    };
    expander = std::make_shared<components::widgets::ExpanderTab>(std::move(expanderConfig));

    searchIcon_->setTouchable(gdx::Touchable::enabled);
    components::input::onActivation(*searchIcon_, [this]() {
        if (expander->isOpen()) {
            modManagementScreen_.refreshInstalledModTable();
            modManagementScreen_.refreshOnlineModTable();
        } else {
            modManagementScreen_.getStage().setKeyboardFocus(textField_.get());
        }
        expander->toggle();
    });
    components::input::keyShortcuts(*searchIcon_).add(components::input::KeyCharAndCode::RETURN);
    components::addTooltip(*searchIcon_, components::input::KeyCharAndCode::RETURN, 18.0f);
}

ModManagementOptions::Filter ModManagementOptions::getFilter() const {
    return Filter(textField_->getText(), category.topic);
}

std::string ModManagementOptions::getInstalledHeader() const {
    return models::translations::tr(installedHeaderText) + " " + sortTypeSymbols(sortInstalled);
}

std::string ModManagementOptions::getOnlineHeader() const {
    return models::translations::tr(onlineHeaderText) + " " + sortTypeSymbols(sortOnline);
}

void ModManagementOptions::installedHeaderClicked() {
    do {
        sortInstalled = nextSortType(sortInstalled);
    } while (sortInstalled == SortType::Stars);
    sortInstalledSelect_->setSelected(
        components::widgets::TranslatedSelectBox::TranslatedString(sortTypeLabel(sortInstalled)));
    modManagementScreen_.refreshInstalledModTable();
}

void ModManagementOptions::onlineHeaderClicked() {
    sortOnline = nextSortType(sortOnline);
    sortOnlineSelect_->setSelected(
        components::widgets::TranslatedSelectBox::TranslatedString(sortTypeLabel(sortOnline)));
    modManagementScreen_.refreshOnlineModTable();
}

} // namespace unciv::ui::screens::modmanager
