#include "unciv/ui/screens/civilopediascreen/CivilopediaScreen.hpp"

#include "gdx/Gdx.hpp"
#include "gdx/Graphics.hpp"
#include "gdx/Input.hpp"
#include "gdx/KotlinCompat.hpp"
#include "gdx/Math.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/models/stats/INamed.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"
#include "unciv/ui/components/widgets/IconCircleButton.hpp"
#include "unciv/ui/images/IconTextButton.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/basescreen/UncivStage.hpp"
#include "unciv/ui/screens/civilopediascreen/CivilopediaCategories.hpp"
#include "unciv/ui/screens/civilopediascreen/CivilopediaHistory.hpp"
#include "unciv/ui/screens/civilopediascreen/CivilopediaHistoryMenu.hpp"
#include "unciv/ui/screens/civilopediascreen/CivilopediaSearchPopup.hpp"
#include "unciv/ui/screens/civilopediascreen/ICivilopediaText.hpp"
#include "unciv/ui/screens/civilopediascreen/SubCategoryTable.hpp"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace unciv::ui::screens::civilopediascreen {

namespace {

using models::translations::tr;

/** Translated key for alphabetical sorting: icons and stat symbols must not affect the order. */
std::string sortKey(const std::string& text) {
    return models::translations::tr(text, /*hideIcons=*/true, /*hideStats=*/true);
}

/** Shared empty string returned by `getCurrentEntry()` when nothing is selected yet. */
const std::string& emptyName() {
    static const std::string empty;
    return empty;
}

/** `Cell.prefWidth` approximated from the translated `gdx::Cell` field layout. */
float cellPrefWidth(const gdx::Cell& cell) {
    float width = cell.actor ? cell.actor->getPrefWidth() : 0.0f;
    if (cell.width_.has_value()) width = *cell.width_;
    if (cell.minWidth_.has_value()) width = std::max(width, *cell.minWidth_);
    if (cell.maxWidth_.has_value()) width = std::min(width, *cell.maxWidth_);
    return width + cell.padLeft_ + cell.padRight_;
}

/** Splits a `category/entry` link at the first separator, mirroring Kotlin's `split('/', 2)`. */
std::vector<std::string> splitLink(const std::string& link) {
    std::vector<std::string> parts;
    const std::size_t slash = link.find('/');
    if (slash == std::string::npos) {
        if (!link.empty()) parts.push_back(link);
        return parts;
    }
    parts.push_back(link.substr(0, slash));
    parts.push_back(link.substr(slash + 1));
    return parts;
}

} // namespace

// ============================================================================
// CivilopediaSplitPane
// ============================================================================

CivilopediaSplitPane::CivilopediaSplitPane(std::shared_ptr<gdx::Actor> first,
                                           std::shared_ptr<gdx::Actor> second,
                                           bool vertical)
    : first_(std::move(first)), second_(std::move(second)), vertical_(vertical) {
    setTransform(false);
    if (first_) addActor(first_);
    if (second_) addActor(second_);
    invalidateHierarchy();
}

void CivilopediaSplitPane::setSplitAmount(float value) {
    // LibGDX clamps the split amount into its valid range.
    splitAmount_ = std::max(0.0f, std::min(1.0f, value));
    invalidate();
}

float CivilopediaSplitPane::getPrefWidth() const {
    if (vertical_) {
        return std::max(first_ ? first_->getPrefWidth() : 0.0f,
                        second_ ? second_->getPrefWidth() : 0.0f);
    }
    return (first_ ? first_->getPrefWidth() : 0.0f) +
           (second_ ? second_->getPrefWidth() : 0.0f) + dividerThickness;
}

float CivilopediaSplitPane::getPrefHeight() const {
    if (vertical_) {
        return (first_ ? first_->getPrefHeight() : 0.0f) +
               (second_ ? second_->getPrefHeight() : 0.0f) + dividerThickness;
    }
    return std::max(first_ ? first_->getPrefHeight() : 0.0f,
                    second_ ? second_->getPrefHeight() : 0.0f);
}

void CivilopediaSplitPane::layout() {
    if (vertical_) {
        const float available = std::max(0.0f, getHeight() - dividerThickness);
        const float firstHeight = std::max(0.0f, available * splitAmount_);
        const float secondHeight = std::max(0.0f, available - firstHeight);
        // LibGDX places the second widget at the bottom of a vertical SplitPane.
        if (second_) {
            second_->setBounds(0.0f, 0.0f, getWidth(), secondHeight);
            second_->validate();
        }
        if (first_) {
            first_->setBounds(0.0f, secondHeight + dividerThickness, getWidth(), firstHeight);
            first_->validate();
        }
    } else {
        const float available = std::max(0.0f, getWidth() - dividerThickness);
        const float firstWidth = std::max(0.0f, available * splitAmount_);
        const float secondWidth = std::max(0.0f, available - firstWidth);
        if (first_) {
            first_->setBounds(0.0f, 0.0f, firstWidth, getHeight());
            first_->validate();
        }
        if (second_) {
            second_->setBounds(firstWidth + dividerThickness, 0.0f, secondWidth, getHeight());
            second_->validate();
        }
    }
}

// ============================================================================
// CivilopediaScreen::CivilopediaEntry
// ============================================================================

CivilopediaScreen::CivilopediaEntry::CivilopediaEntry(
    std::string nameValue,
    std::shared_ptr<gdx::Actor> imageValue,
    std::shared_ptr<ICivilopediaText> flavourValue,
    int sortByValue,
    std::optional<std::string> subCategoryValue)
    : name(std::move(nameValue)),
      image(std::move(imageValue)),
      flavour(std::move(flavourValue)),
      sortBy(sortByValue),
      subCategory(std::move(subCategoryValue)) {}

CivilopediaScreen::CivilopediaEntry::CivilopediaEntry(
    const models::ruleset::Ruleset& rulesetValue,
    std::shared_ptr<ICivilopediaText> item,
    CivilopediaCategories category,
    float imageSize)
    : flavour(std::move(item)) {
    const models::stats::INamed* named = flavour != nullptr ? flavour->asINamed() : nullptr;
    name = named != nullptr ? named->name : std::string();

    // category.getImage?.invoke(item.getIconName(), imageSize)
    const CivilopediaImageGetter& getImage = CivilopediaCategoriesUtil::getImage(category);
    if (getImage && flavour != nullptr) {
        image = getImage(flavour->getIconName(), imageSize);
    }
    if (flavour != nullptr) {
        sortBy = flavour->getSortGroup(rulesetValue);
        if (const auto sub = flavour->getSubCategory(rulesetValue); sub.has_value()) {
            subCategory = sub->label;
        }
    }
}

// ============================================================================
// CivilopediaScreen - construction
// ============================================================================

CivilopediaScreen::CivilopediaScreen(const models::ruleset::Ruleset& rulesetValue,
                                     CivilopediaCategories category,
                                     const std::string& link)
    : CivilopediaScreen(rulesetValue, std::nullopt) {
    navigateToDefault(category, link);
}

CivilopediaScreen::CivilopediaScreen(const models::ruleset::Ruleset& rulesetValue,
                                     std::optional<CivilopediaHistory::Entry> historyEntry)
    : basescreen::BaseScreen(), ruleset(rulesetValue) {
    entrySelectTable = std::make_shared<gdx::Table>();
    flavourTable = std::make_shared<gdx::Table>();
    initialize();
    navigateToHistoryEntry(historyEntry);
}

CivilopediaScreen::~CivilopediaScreen() = default;

std::shared_ptr<CivilopediaScreen> CivilopediaScreen::create(
    const models::ruleset::Ruleset& rulesetValue,
    CivilopediaCategories category,
    const std::string& link) {
    // The protected constructor is reachable from a static member, which keeps the public
    // factory cheap while still allowing `BaseScreen::shared_from_this()` usage later on.
    std::shared_ptr<CivilopediaScreen> screen(
        new CivilopediaScreen(rulesetValue, std::nullopt));
    screen->navigateToDefault(category, link);
    return screen;
}

std::shared_ptr<basescreen::BaseScreen> CivilopediaScreen::createForRuleset(
    const models::ruleset::Ruleset& rulesetValue,
    const std::string& link) {
    return create(rulesetValue, CivilopediaCategories::Tutorial, link);
}

std::shared_ptr<basescreen::BaseScreen> CivilopediaScreen::recreate() {
    updateCurrentHistoryScrollY();
    // Mirrors `CivilopediaScreen(ruleset, CivilopediaHistory.current())`.
    return std::shared_ptr<basescreen::BaseScreen>(
        new CivilopediaScreen(ruleset, CivilopediaHistory::current()));
}

void CivilopediaScreen::initialize() {
    CivilopediaHistory::setContext(ruleset);
    constexpr float imageSize = 50.0f;

    // To filter the Belief category only.
    const bool religionEnabled = showReligionInCivilopedia(&ruleset);

    // Do not confuse with IConstruction.shouldBeDisplayed - that one tests all prerequisites.
    auto shouldBeDisplayed = [this](const std::shared_ptr<ICivilopediaText>& object) {
        if (object == nullptr) return false;
        const logic::GameInfo* gameInfo = game != nullptr ? game->gameInfo.get() : nullptr;
        return !object->isHiddenFromCivilopedia(gameInfo, ruleset);
    };

    for (CivilopediaCategories loopCategory : CivilopediaCategoriesUtil::entries()) {
        if (!religionEnabled && loopCategory == CivilopediaCategories::Belief) continue;
        std::vector<CivilopediaEntry> entries;
        if (const CivilopediaCategoryIterator& iterator =
                CivilopediaCategoriesUtil::getCategoryIterator(loopCategory);
            iterator) {
            const logic::GameInfo* gameInfo = game != nullptr ? game->gameInfo.get() : nullptr;
            for (const auto& item : iterator(ruleset, gameInfo)) {
                if (!shouldBeDisplayed(item)) continue;
                entries.emplace_back(ruleset, item, loopCategory, imageSize);
            }
        }
        categoryToEntries.emplace_back(loopCategory, std::move(entries));
    }

    auto buttonTable = std::make_shared<gdx::Table>();
    buttonTable->pad(15.0f);
    buttonTable->defaults().pad(10.0f);

    float currentX = 10.0f; // = padLeft
    for (const auto& [categoryKey, entries] : categoryToEntries) {
        if (entries.empty()) continue;
        std::shared_ptr<gdx::Actor> icon;
        const std::string& headerIcon = CivilopediaCategoriesUtil::headerIcon(categoryKey);
        if (!headerIcon.empty()) {
            icon = images::ImageGetter::getImage(headerIcon);
        }
        auto button = std::make_shared<images::IconTextButton>(
            CivilopediaCategoriesUtil::label(categoryKey), icon);
        components::input::onActivation(
            *button,
            CivilopediaCategoriesUtil::binding(categoryKey),
            [this, categoryKey]() { navigateCategory(categoryKey); });
        gdx::Cell& cell = buttonTable->add(button);
        const float width = cellPrefWidth(cell);
        categoryToButtons.emplace_back(categoryKey, CategoryButtonInfo(button, currentX, width));
        currentX += width + 20.0f;
    }

    buttonTable->pack();
    buttonTableScroll = std::make_shared<gdx::ScrollPane>(buttonTable);
    buttonTableScroll->setScrollingDisabled(/*x=*/false, /*y=*/true);

    // `"OtherIcons/ArrowLeft".toImageButton(imageSize - 16f, imageSize, baseColor, Color.ROYAL)`
    backButton = std::make_shared<components::widgets::IconCircleButton>(
        "OtherIcons/ArrowLeft", imageSize - 16.0f, imageSize,
        skinStrings.skinConfig.baseColor, gdx::Color::ROYAL);
    components::input::onActivation(
        *backButton,
        components::input::KeyboardBinding::PediaBack,
        [this]() {
            CivilopediaHistory::back(
                [this](const CivilopediaHistory::Entry& entry) {
                    return isValidHistoryEntry(entry);
                },
                [this](const CivilopediaHistory::Entry& entry) {
                    navigateToHistoryEntry(entry);
                });
        });
    components::input::onActivation(
        *backButton,
        components::input::ActivationTypes::RightClick,
        [this]() { openHistory(); });
    components::input::keyShortcuts(*backButton)
        .add(components::input::KeyboardBinding::PediaHistory, [this]() { openHistory(); });
    updateNavigationState();

    auto searchButton = std::make_shared<components::widgets::IconCircleButton>(
        "OtherIcons/Search", imageSize - 16.0f, imageSize,
        skinStrings.skinConfig.baseColor, gdx::Color::GOLD);
    components::input::onActivation(
        *searchButton,
        components::input::KeyboardBinding::PediaSearch,
        [this]() { getSearchPopup().open(true); });

    std::shared_ptr<components::widgets::IconCircleButton> closeButton =
        components::widgets::IconCircleButton::getCloseButton(
            imageSize, imageSize - 16.0f, skinStrings.skinConfig.baseColor, gdx::Color::RED,
            [this]() {
                updateCurrentHistoryScrollY();
                if (game != nullptr) game->popScreen();
            });

    auto topTable = std::make_shared<gdx::Table>();
    topTable->add(buttonTableScroll).growX();
    topTable->add(backButton).padLeft(10.0f);
    topTable->add(searchButton).padLeft(10.0f);
    topTable->add(closeButton).padLeft(10.0f).padRight(10.0f);
    topTable->setWidth(stage->getWidth());
    topTable->layout();

    auto entryTable = std::make_shared<gdx::Table>();
    auto splitPane = std::make_shared<CivilopediaSplitPane>(topTable, entryTable, true);
    splitPane->setSplitAmount(stage->getHeight() > 0.0f
                                  ? topTable->getPrefHeight() / stage->getHeight()
                                  : 0.0f);
    entryTable->setHeight(stage->getHeight() - topTable->getPrefHeight());
    splitPane->setFillParent(true);

    stage->addActor(splitPane);

    entrySelectScroll = std::make_shared<gdx::ScrollPane>(entrySelectTable);
    entrySelectTable->top();
    entrySelectScroll->setOverscroll(false, false);
    auto descriptionTable = std::make_shared<gdx::Table>();
    // 2f of that 7f is used up by Portrait painting e.g. a Nation's outer border *outside its
    // bounds*
    descriptionTable->add(flavourTable).padTop(7.0f).padBottom(5.0f).row();
    flavourScroll = std::make_shared<gdx::ScrollPane>(descriptionTable);
    auto entrySplitPane =
        std::make_shared<CivilopediaSplitPane>(entrySelectScroll, flavourScroll, false);
    entrySplitPane->setSplitAmount(0.3f);
    entryTable->addActor(entrySplitPane);
    entrySplitPane->setFillParent(true);
    entrySplitPane->pack(); // ensure selectEntry has correct entrySelectScroll height and maxY

    globalShortcuts.add(gdx::Input::Keys::LEFT, [this]() { navigateCategories(-1); });
    globalShortcuts.add(gdx::Input::Keys::RIGHT, [this]() { navigateCategories(1); });
    globalShortcuts.add(gdx::Input::Keys::UP, [this]() { navigateEntries(-1); });
    globalShortcuts.add(gdx::Input::Keys::DOWN, [this]() { navigateEntries(1); });
    globalShortcuts.add(gdx::Input::Keys::PAGE_UP, [this]() { navigateEntries(-10); });
    globalShortcuts.add(gdx::Input::Keys::PAGE_DOWN, [this]() { navigateEntries(10); });
    globalShortcuts.add(gdx::Input::Keys::HOME,
                        [this]() { navigateEntries((std::numeric_limits<int>::min)()); });
    globalShortcuts.add(gdx::Input::Keys::END,
                        [this]() { navigateEntries((std::numeric_limits<int>::max)()); });

    splitPane->validate();
    entrySplitPane->validate();
}

// ============================================================================
// Accessors
// ============================================================================

const std::string& CivilopediaScreen::getCurrentEntry() const {
    const auto it = currentEntryPerCategory.find(currentCategory);
    if (it == currentEntryPerCategory.end()) return emptyName();
    return it->second;
}

CivilopediaSearchPopup& CivilopediaScreen::getSearchPopup() {
    if (!searchPopup) {
        searchPopup = std::make_shared<CivilopediaSearchPopup>(
            *this, [this](const std::string& id) { navigateToLink(id); });
    }
    return *searchPopup;
}

// ============================================================================
// Navigation helpers
// ============================================================================

const std::vector<CivilopediaScreen::CivilopediaEntry>*
CivilopediaScreen::findCategoryEntries(CivilopediaCategories category) const {
    for (const auto& [key, entries] : categoryToEntries) {
        if (key == category) return &entries;
    }
    return nullptr;
}

bool CivilopediaScreen::isValidHistoryEntry(const CivilopediaHistory::Entry& entry) const {
    const std::vector<CivilopediaEntry>* entries = findCategoryEntries(entry.category);
    if (entries == nullptr) return false;
    return std::any_of(entries->begin(), entries->end(),
                       [&entry](const CivilopediaEntry& candidate) {
                           return candidate.name == entry.entry;
                       });
}

void CivilopediaScreen::updateNavigationState() {
    if (!backButton) return;
    backButton->setDisabled(!CivilopediaHistory::hasBack(
        [this](const CivilopediaHistory::Entry& entry) { return isValidHistoryEntry(entry); }));
}

bool CivilopediaScreen::navigateToHistoryEntry(
    const std::optional<CivilopediaHistory::Entry>& historyEntry) {
    if (!historyEntry.has_value()) return false;
    return navigateTo(historyEntry->category, historyEntry->entry, historyEntry->scroll,
                      /*updateHistory=*/false);
}

void CivilopediaScreen::navigateToDefault(CivilopediaCategories category,
                                          const std::string& link) {
    if (link.find('/') != std::string::npos) {
        navigateToLink(link);
        return;
    }
    std::string entry = link;
    if (entry.empty()) {
        // Generic open (e.g. keyboard shortcut, menu button) - resume where we left off
        const auto resume = CivilopediaHistory::current();
        if (resume.has_value() && navigateToHistoryEntry(resume)) return;
        if (CivilopediaHistory::back(
                [this](const CivilopediaHistory::Entry& candidate) {
                    return isValidHistoryEntry(candidate);
                },
                [this](const CivilopediaHistory::Entry& candidate) {
                    navigateToHistoryEntry(candidate);
                })) {
            return;
        }
        entry = category == CivilopediaCategories::Tutorial ? chooseDefaultTutorial()
                                                            : std::string();
    }
    navigateTo(category, entry, 0.0f, /*updateHistory=*/true);
}

std::string CivilopediaScreen::chooseDefaultTutorial() {
    const std::vector<CivilopediaEntry>* entries =
        findCategoryEntries(CivilopediaCategories::Tutorial);
    if (entries == nullptr) return "";

    std::vector<std::string> keys;
    keys.reserve(entries->size());
    for (const CivilopediaEntry& entry : *entries) {
        if (std::find(keys.begin(), keys.end(), entry.name) == keys.end()) {
            keys.push_back(entry.name);
        }
    }

    // ruleset.mods.asSequence()
    //   .filter { RulesetCache[it]?.modOptions?.isBaseRuleset == true }
    //   .plus("Civilopedia").firstOrNull { it in keys } ?: return ""
    std::vector<std::string> candidates;
    for (const std::string& mod : ruleset.mods) {
        if (const auto* cached = models::ruleset::RulesetCache::instance().get(mod);
            cached != nullptr && cached->modOptions.isBaseRuleset) {
            candidates.push_back(mod);
        }
    }
    candidates.emplace_back("Civilopedia");
    for (const std::string& candidate : candidates) {
        if (std::find(keys.begin(), keys.end(), candidate) != keys.end()) {
            return candidate;
        }
    }
    return "";
}

void CivilopediaScreen::navigateToLink(const std::string& link) {
    const auto parts = splitLink(link);
    if (parts.empty()) return;
    const auto category = CivilopediaCategoriesUtil::fromLink(parts[0]);
    if (!category.has_value()) return; // silently ignore unknown category names in links
    const std::string entry = parts.size() >= 2 ? parts[1] : std::string();
    navigateTo(*category, entry, 0.0f, /*updateHistory=*/true);
}

bool CivilopediaScreen::navigateTo(CivilopediaCategories category,
                                   const std::string& entryName,
                                   float scrollY,
                                   bool updateHistory) {
    updateCurrentHistoryScrollY();
    // defense, allowing buggy panes to remain empty while others work
    const std::vector<CivilopediaEntry>* categoryEntries = findCategoryEntries(category);
    if (categoryEntries == nullptr) return false;
    if (categoryEntries->empty()) return false;
    if (!entryName.empty() &&
        std::none_of(categoryEntries->begin(), categoryEntries->end(),
                     [&entryName](const CivilopediaEntry& candidate) {
                         return candidate.name == entryName;
                     })) {
        return false;
    }

    const bool noEntryScrollAnimation = category != currentCategory;
    const bool noFlavourScrollAnimation =
        noEntryScrollAnimation || getCurrentEntry() != entryName;
    updateCategory(category);

    // Select the first entry if an entry hasn't already been selected - needs entryIndex, which
    // updateCategory has just built
    std::string entry = entryName;
    if (entry.empty()) {
        const auto it = currentEntryPerCategory.find(category);
        if (it != currentEntryPerCategory.end()) {
            entry = it->second;
        } else if (const auto firstKey = entryIndex.firstKey(); firstKey.has_value()) {
            entry = *firstKey;
        }
    }

    selectEntry(entry, noEntryScrollAnimation);
    flavourScroll->validate();
    flavourScroll->setScrollY(scrollY);
    if (noFlavourScrollAnimation) {
        flavourScroll->updateVisualScroll();
    }

    if (updateHistory) {
        // scrollY may have been clamped
        CivilopediaHistory::push(category, entry, flavourScroll->getScrollY());
    }
    updateNavigationState();
    return true;
}
void CivilopediaScreen::updateCategory(CivilopediaCategories category) {
    currentCategory = category;
    entrySelectTable->clearChildren();
    IndexedMap<std::string, CivilopediaEntry> newEntryIndex;
    flavourTable->clearChildren();

    for (auto& [key, info] : categoryToButtons) {
        (void)key;
        if (info.button) info.button->setColor(gdx::Color::WHITE);
    }
    CategoryButtonInfo* buttonInfo = nullptr;
    for (auto& [key, info] : categoryToButtons) {
        if (key == category) {
            buttonInfo = &info;
            break;
        }
    }
    if (buttonInfo == nullptr) return; // defense against being passed a bad selector
    if (buttonInfo->button) buttonInfo->button->setColor(gdx::Color::BLUE);
    if (buttonTableScroll) {
        buttonTableScroll->setScrollX(buttonInfo->x +
                                      (buttonInfo->width - buttonTableScroll->getWidth()) / 2.0f);
    }

    const std::vector<CivilopediaEntry>* entriesPtr = findCategoryEntries(category);
    if (entriesPtr == nullptr) return;
    std::vector<CivilopediaEntry> entries = *entriesPtr;

    // Sort by CivilopediaEntry.sortBy, then alphabetical order of localized names, using the
    // system default locale. Categories that should not sort alphabetically, e.g. Difficulties,
    // will override `getSortGroup`.
    const models::metadata::LocaleCollator collator =
        UncivGame::isCurrentInitialized()
            ? UncivGame::current().settings.getCollatorFromLocale()
            : models::metadata::LocaleCollator();
    std::stable_sort(entries.begin(), entries.end(),
                     [&collator](const CivilopediaEntry& a, const CivilopediaEntry& b) {
                         if (a.sortBy != b.sortBy) return a.sortBy < b.sortBy;
                         return collator.compare(sortKey(a.name), sortKey(b.name)) < 0;
                     });

    std::optional<std::string> currentSubCategory;

    for (const CivilopediaEntry& entry : entries) {
        auto entryButton = std::make_shared<gdx::Table>();
        entryButton->setBackground(skinStrings.getUiBackground(
            "CivilopediaScreen/EntryButton", std::nullopt,
            components::extensions::colorFromRGB(50, 75, 125)));
        entryButton->setTouchable(gdx::Touchable::enabled);

        if (entry.image) {
            if (category == CivilopediaCategories::Terrain) {
                entryButton->add(entry.image).padLeft(20.0f).padRight(10.0f);
            } else {
                entryButton->add(entry.image).padLeft(10.0f);
            }
        }
        entryButton->left();
        entryButton
            ->add(components::extensions::toLabel(entry.name, gdx::Color::WHITE, 25,
                                                 gdx::Align::left, /*hideIcons=*/true))
            .pad(10.0f);
        components::input::onClick(*entryButton, [this, entry]() { navigateEntry(entry); });
        // mark button so updateEntry can color the selected one
        entryButton->setName(entry.name);

        if (currentSubCategory != entry.subCategory) {
            if (entry.subCategory.has_value()) {
                entrySelectTable->add(std::make_shared<SubCategoryTable>(*entry.subCategory))
                    .fillX()
                    .row();
            }
            currentSubCategory = entry.subCategory;
        }

        entrySelectTable->add(entryButton).height(75.0f).growX();
        entrySelectTable->row();
        newEntryIndex.insertOrAssign(entry.name, entry);
    }

    entryIndex = std::move(newEntryIndex);
    entrySelectScroll->layout();
}

void CivilopediaScreen::selectEntry(const std::string& name, bool noScrollAnimation) {
    const CivilopediaEntry* entry = entryIndex.get(name);
    if (entry == nullptr) return;
    entrySelectScroll->validate();
    entrySelectTable->validate();
    std::shared_ptr<gdx::Actor> row;
    for (const auto& child : entrySelectTable->getChildren()) {
        if (child && child->getName() == name) {
            row = child;
            break;
        }
    }
    if (row) {
        components::extensions::scrollTo(*entrySelectScroll, *row, /*center=*/true);
    }
    entrySelectScroll->setScrollX(0.0f);
    if (noScrollAnimation) {
        // snap without animation on fresh pedia open
        entrySelectScroll->updateVisualScroll();
    }
    updateEntry(*entry);
}

void CivilopediaScreen::updateEntry(const CivilopediaEntry& entry) {
    currentEntryPerCategory[currentCategory] = entry.name;
    flavourTable->clearChildren();
    if (entry.flavour != nullptr) {
        flavourTable->setVisible(true);
        flavourTable->add(entry.flavour->assembleCivilopediaText(ruleset)->renderCivilopediaText(
            stage ? stage->getWidth() * 0.5f : 0.0f,
            [this](const std::string& id) { navigateToLink(id); }));
    } else {
        flavourTable->setVisible(false);
    }
    for (const auto& child : entrySelectTable->getChildren()) {
        if (!child) continue;
        child->setColor(child->getName() == entry.name ? gdx::Color::BLUE : gdx::Color::WHITE);
    }
}

void CivilopediaScreen::navigateCategory(CivilopediaCategories category) {
    navigateTo(category, "", 0.0f, /*updateHistory=*/true);
}

void CivilopediaScreen::navigateCategories(int direction) {
    std::vector<CivilopediaCategories> categoryKeys;
    categoryKeys.reserve(categoryToButtons.size());
    for (const auto& [key, info] : categoryToButtons) {
        (void)info;
        categoryKeys.push_back(key);
    }
    const int size = static_cast<int>(categoryKeys.size());
    if (size == 0) return;
    int currentIndex = -1;
    for (int i = 0; i < size; ++i) {
        if (categoryKeys[static_cast<std::size_t>(i)] == currentCategory) {
            currentIndex = i;
            break;
        }
    }
    // (currentIndex + categoryKeys.size + direction) % categoryKeys.size
    int newIndex = (currentIndex + size + direction) % size;
    if (newIndex < 0) newIndex += size;
    navigateCategory(categoryKeys[static_cast<std::size_t>(newIndex)]);
}

void CivilopediaScreen::navigateEntry(const CivilopediaEntry& entry, bool noScrollAnimation) {
    if (entry.name == getCurrentEntry()) return;
    updateCurrentHistoryScrollY();
    selectEntry(entry.name, noScrollAnimation);
    flavourScroll->validate();
    flavourScroll->setScrollY(0.0f);
    flavourScroll->updateVisualScroll();
    CivilopediaHistory::push(currentCategory, entry.name, flavourScroll->getScrollY());
    updateNavigationState();
}

void CivilopediaScreen::navigateEntries(int direction) {
    if (entryIndex.isEmpty()) return;
    const int index = entryIndex.indexOfKey(getCurrentEntry());
    if (index < 0) {
        if (!entryIndex.values().empty()) {
            navigateEntry(entryIndex.values().front(), /*noScrollAnimation=*/true);
        }
        return;
    }
    const int size = static_cast<int>(entryIndex.size());
    int newIndex = 0;
    if (direction == (std::numeric_limits<int>::min)()) {
        newIndex = 0;
    } else if (direction == (std::numeric_limits<int>::max)()) {
        newIndex = size - 1;
    } else {
        newIndex = (index + direction) % size;
        if (newIndex < 0) newIndex += size;
    }
    if (newIndex < 0 || newIndex >= size) return;
    navigateEntry(entryIndex.valueAt(newIndex));
}

void CivilopediaScreen::updateCurrentHistoryScrollY() {
    if (!flavourScroll) return;
    CivilopediaHistory::updateScroll(currentCategory, getCurrentEntry(),
                                    flavourScroll->getScrollY());
}

void CivilopediaScreen::openHistory() {
    if (!stage || !backButton) return;
    // The menu shows itself; the stage keeps it alive while open.
    auto menu = std::make_shared<CivilopediaHistoryMenu>(
        *stage,
        *backButton,
        [this](const CivilopediaHistory::Entry& entry) { return isValidHistoryEntry(entry); },
        [this](const CivilopediaHistory::Entry& entry) { navigateToHistoryEntry(entry); });
    // The menu is owned by the stage once open; keep the reference until then.
    historyMenu = menu;
    menu->showMenu();
}

// ============================================================================
// Companion helpers
// ============================================================================

bool CivilopediaScreen::showReligionInCivilopedia(const models::ruleset::Ruleset* rulesetValue) {
    const auto gameInfo = UncivGame::getGameInfoOrNull();
    if (gameInfo != nullptr) return gameInfo->isReligionEnabled();
    if (rulesetValue != nullptr) return !rulesetValue->beliefs.empty();
    return true;
}

} // namespace unciv::ui::screens::civilopediascreen
