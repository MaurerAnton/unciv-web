#include "unciv/ui/screens/civilopediascreen/CivilopediaSearchPopup.hpp"

#include "gdx/Gdx.hpp"
#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/models/ruleset/Belief.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/models/stats/INamed.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/components/widgets/UncivTextField.hpp"
#include "unciv/ui/popups/ToastPopup.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/civilopediascreen/CivilopediaScreen.hpp"
#include "unciv/ui/screens/civilopediascreen/FormattedLine.hpp"
#include "unciv/ui/screens/civilopediascreen/ICivilopediaText.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <regex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace unciv::ui::screens::civilopediascreen {

namespace {

/** Shorthand for the translation helper, keeping the ported code close to the Kotlin source. */
std::string tr(const std::string& text) {
    return models::translations::tr(text);
}

/** Shorthand for the icon-hiding translation. */
std::string trHideIcons(const std::string& text) {
    return models::translations::tr(text, /*hideIcons=*/true);
}

// --- UTF-8 helpers ---

/** Decodes a UTF-8 string into Unicode code points; invalid sequences are passed through. */
std::vector<char32_t> decodeUtf8(const std::string& text) {
    std::vector<char32_t> result;
    result.reserve(text.size());
    std::size_t i = 0;
    while (i < text.size()) {
        const auto lead = static_cast<unsigned char>(text[i]);
        std::size_t extra = 0;
        char32_t code = 0;
        if (lead < 0x80) {
            result.push_back(lead);
            ++i;
            continue;
        }
        if ((lead & 0xE0) == 0xC0) {
            code = lead & 0x1Fu;
            extra = 1;
        } else if ((lead & 0xF0) == 0xE0) {
            code = lead & 0x0Fu;
            extra = 2;
        } else if ((lead & 0xF8) == 0xF0) {
            code = lead & 0x07u;
            extra = 3;
        } else {
            // Invalid lead byte: keep it verbatim.
            result.push_back(lead);
            ++i;
            continue;
        }
        if (i + extra >= text.size()) {
            result.push_back(lead);
            ++i;
            continue;
        }
        bool valid = true;
        for (std::size_t k = 1; k <= extra; ++k) {
            const auto continuation = static_cast<unsigned char>(text[i + k]);
            if ((continuation & 0xC0u) != 0x80u) {
                valid = false;
                break;
            }
            code = (code << 6) | (continuation & 0x3Fu);
        }
        if (!valid) {
            result.push_back(lead);
            ++i;
            continue;
        }
        result.push_back(code);
        i += extra + 1;
    }
    return result;
}

/** Appends the UTF-8 encoding of [code] to [out]. */
void appendUtf8(std::string& out, char32_t code) {
    if (code < 0x80) {
        out.push_back(static_cast<char>(code));
    } else if (code < 0x800) {
        out.push_back(static_cast<char>(0xC0u | (code >> 6)));
        out.push_back(static_cast<char>(0x80u | (code & 0x3Fu)));
    } else if (code < 0x10000) {
        out.push_back(static_cast<char>(0xE0u | (code >> 12)));
        out.push_back(static_cast<char>(0x80u | ((code >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (code & 0x3Fu)));
    } else {
        out.push_back(static_cast<char>(0xF0u | (code >> 18)));
        out.push_back(static_cast<char>(0x80u | ((code >> 12) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | ((code >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (code & 0x3Fu)));
    }
}

/**
 * Approximates `CharCategory.NON_SPACING_MARK`, `COMBINING_SPACING_MARK` and
 * `ENCLOSING_MARK` - the combining marks a diacritic-insensitive search must skip.
 */
bool isCombiningMark(char32_t code) {
    return (code >= 0x0300 && code <= 0x036F) ||   // Combining Diacritical Marks
           (code >= 0x0483 && code <= 0x0489) ||   // Cyrillic combining marks
           (code >= 0x0591 && code <= 0x05BD) ||   // Hebrew points
           (code >= 0x0610 && code <= 0x061A) ||   // Arabic marks
           (code >= 0x064B && code <= 0x065F) ||   // Arabic combining marks
           (code >= 0x0E31 && code <= 0x0E3A) ||   // Thai marks
           (code >= 0x0E47 && code <= 0x0E4E) ||   // Thai marks
           (code >= 0x1AB0 && code <= 0x1AFF) ||   // Combining Diacritical Marks Extended
           (code >= 0x1DC0 && code <= 0x1DFF) ||   // Combining Diacritical Marks Supplement
           (code >= 0x20D0 && code <= 0x20FF) ||   // Combining Marks for Symbols
           (code >= 0xFE20 && code <= 0xFE2F);     // Combining Half Marks
}

/**
 * Precomposed accented Latin characters mapped to their base form for diacritic-insensitive
 * search. Mirrors the private `diacriticBaseMap` of CivilopediaSearchPopup.kt 1:1.
 */
const std::unordered_map<char32_t, char32_t>& diacriticBaseMap() {
    static const std::unordered_map<char32_t, char32_t> map = {
        // Latin-1 Supplement (U+00C0-U+00FF)
        {U'\u00C0', U'A'}, {U'\u00C1', U'A'}, {U'\u00C2', U'A'}, {U'\u00C3', U'A'},
        {U'\u00C4', U'A'}, {U'\u00C5', U'A'}, {U'\u00C7', U'C'},
        {U'\u00C8', U'E'}, {U'\u00C9', U'E'}, {U'\u00CA', U'E'}, {U'\u00CB', U'E'},
        {U'\u00CC', U'I'}, {U'\u00CD', U'I'}, {U'\u00CE', U'I'}, {U'\u00CF', U'I'},
        {U'\u00D1', U'N'},
        {U'\u00D2', U'O'}, {U'\u00D3', U'O'}, {U'\u00D4', U'O'}, {U'\u00D5', U'O'},
        {U'\u00D6', U'O'},
        {U'\u00D9', U'U'}, {U'\u00DA', U'U'}, {U'\u00DB', U'U'}, {U'\u00DC', U'U'},
        {U'\u00DD', U'Y'},
        {U'\u00E0', U'a'}, {U'\u00E1', U'a'}, {U'\u00E2', U'a'}, {U'\u00E3', U'a'},
        {U'\u00E4', U'a'}, {U'\u00E5', U'a'}, {U'\u00E7', U'c'},
        {U'\u00E8', U'e'}, {U'\u00E9', U'e'}, {U'\u00EA', U'e'}, {U'\u00EB', U'e'},
        {U'\u00EC', U'i'}, {U'\u00ED', U'i'}, {U'\u00EE', U'i'}, {U'\u00EF', U'i'},
        {U'\u00F1', U'n'},
        {U'\u00F2', U'o'}, {U'\u00F3', U'o'}, {U'\u00F4', U'o'}, {U'\u00F5', U'o'},
        {U'\u00F6', U'o'},
        {U'\u00F9', U'u'}, {U'\u00FA', U'u'}, {U'\u00FB', U'u'}, {U'\u00FC', U'u'},
        {U'\u00FD', U'y'}, {U'\u00FF', U'y'},
        // Latin Extended-A (U+0100-U+017F)
        {U'\u0100', U'A'}, {U'\u0101', U'a'}, {U'\u0102', U'A'}, {U'\u0103', U'a'},
        {U'\u0104', U'A'}, {U'\u0105', U'a'},
        {U'\u0106', U'C'}, {U'\u0107', U'c'}, {U'\u0108', U'C'}, {U'\u0109', U'c'},
        {U'\u010A', U'C'}, {U'\u010B', U'c'}, {U'\u010C', U'C'}, {U'\u010D', U'c'},
        {U'\u010E', U'D'}, {U'\u010F', U'd'}, {U'\u0110', U'D'}, {U'\u0111', U'd'},
        {U'\u0112', U'E'}, {U'\u0113', U'e'}, {U'\u0114', U'E'}, {U'\u0115', U'e'},
        {U'\u0116', U'E'}, {U'\u0117', U'e'}, {U'\u0118', U'E'}, {U'\u0119', U'e'},
        {U'\u011A', U'E'}, {U'\u011B', U'e'},
        {U'\u011C', U'G'}, {U'\u011D', U'g'}, {U'\u011E', U'G'}, {U'\u011F', U'g'},
        {U'\u0120', U'G'}, {U'\u0121', U'g'}, {U'\u0122', U'G'}, {U'\u0123', U'g'},
        {U'\u0124', U'H'}, {U'\u0125', U'h'}, {U'\u0126', U'H'}, {U'\u0127', U'h'},
        {U'\u0128', U'I'}, {U'\u0129', U'i'}, {U'\u012A', U'I'}, {U'\u012B', U'i'},
        {U'\u012C', U'I'}, {U'\u012D', U'i'}, {U'\u012E', U'I'}, {U'\u012F', U'i'},
        {U'\u0130', U'I'},
        {U'\u0134', U'J'}, {U'\u0135', U'j'},
        {U'\u0136', U'K'}, {U'\u0137', U'k'}, {U'\u0138', U'k'},
        {U'\u0139', U'L'}, {U'\u013A', U'l'}, {U'\u013B', U'L'}, {U'\u013C', U'l'},
        {U'\u013D', U'L'}, {U'\u013E', U'l'}, {U'\u013F', U'L'}, {U'\u0140', U'l'},
        {U'\u0141', U'L'}, {U'\u0142', U'l'},
        {U'\u0143', U'N'}, {U'\u0144', U'n'}, {U'\u0145', U'N'}, {U'\u0146', U'n'},
        {U'\u0147', U'N'}, {U'\u0148', U'n'}, {U'\u0149', U'n'},
        {U'\u014C', U'O'}, {U'\u014D', U'o'}, {U'\u014E', U'O'}, {U'\u014F', U'o'},
        {U'\u0150', U'O'}, {U'\u0151', U'o'},
        {U'\u0154', U'R'}, {U'\u0155', U'r'}, {U'\u0156', U'R'}, {U'\u0157', U'r'},
        {U'\u0158', U'R'}, {U'\u0159', U'r'},
        {U'\u015A', U'S'}, {U'\u015B', U's'}, {U'\u015C', U'S'}, {U'\u015D', U's'},
        {U'\u015E', U'S'}, {U'\u015F', U's'}, {U'\u0160', U'S'}, {U'\u0161', U's'},
        {U'\u0162', U'T'}, {U'\u0163', U't'}, {U'\u0164', U'T'}, {U'\u0165', U't'},
        {U'\u0166', U'T'}, {U'\u0167', U't'},
        {U'\u0168', U'U'}, {U'\u0169', U'u'}, {U'\u016A', U'U'}, {U'\u016B', U'u'},
        {U'\u016C', U'U'}, {U'\u016D', U'u'}, {U'\u016E', U'U'}, {U'\u016F', U'u'},
        {U'\u0170', U'U'}, {U'\u0171', U'u'}, {U'\u0172', U'U'}, {U'\u0173', U'u'},
        {U'\u0174', U'W'}, {U'\u0175', U'w'},
        {U'\u0176', U'Y'}, {U'\u0177', U'y'}, {U'\u0178', U'Y'},
        {U'\u0179', U'Z'}, {U'\u017A', U'z'}, {U'\u017B', U'Z'}, {U'\u017C', U'z'},
        {U'\u017D', U'Z'}, {U'\u017E', U'z'},
    };
    return map;
}

} // namespace

// --- ModSelectEntry ---

std::string CivilopediaSearchPopup::ModSelectEntry::toString() const {
    return translate ? tr(key) : key;
}

// --- ModSelectBox ---

/**
 * `private inner class ModSelectBox : SelectBox<ModSelectEntry>(BaseScreen.skin)`.
 *
 * The Kotlin `inner` relationship is expressed by holding a reference to the owning popup, since
 * C++ nested classes have no implicit outer instance.
 */
class CivilopediaSearchPopup::ModSelectBox : public gdx::SelectBox<ModSelectEntry> {
public:
    explicit ModSelectBox(CivilopediaSearchPopup& owner) : owner_(owner) {
        const gdx::OrderedSet<std::string>& mods = owner_.pediaScreen.ruleset.mods;
        std::vector<ModSelectEntry> entries;
        entries.reserve(mods.size() + 1);
        entries.emplace_back("-Combined-", true);
        // This intersect is needed when pedia was called from the MainMenuScreen with an
        // easter egg ruleset active - they are not in the cache and their elements are not
        // marked with originRuleset anyway.
        for (const std::string& mod : mods) {
            if (models::ruleset::RulesetCache::instance().containsKey(mod)) {
                entries.emplace_back(mod);
            }
        }
        setItems(std::move(entries));
        setSelectedIndex(0);
    }

    ~ModSelectBox() override = default;

    /**
     * Mirrors `fun selectedRuleset(): Ruleset`:
     * `if (selectedIndex == 0) pediaScreen.ruleset else RulesetCache[selected.key]!!`.
     */
    models::ruleset::Ruleset& selectedRuleset() {
        if (getSelectedIndex() == 0) {
            return owner_.pediaScreen.ruleset;
        }
        if (const auto selected = getSelected(); selected.has_value()) {
            if (auto* ruleset = models::ruleset::RulesetCache::instance().get(selected->key)) {
                return *ruleset;
            }
        }
        // `!!` guarded by the intersect above.
        return owner_.pediaScreen.ruleset;
    }

private:
    CivilopediaSearchPopup& owner_;
};

// --- CivilopediaSearchPopup ---

CivilopediaSearchPopup::CivilopediaSearchPopup(CivilopediaScreen& pediaScreenValue,
                                               std::function<void(const std::string&)> linkActionValue)
    : popups::Popup(pediaScreenValue),
      pediaScreen(pediaScreenValue),
      linkAction(std::move(linkActionValue)),
      ruleset(&pediaScreenValue.ruleset),
      aliveToken_(std::make_shared<std::atomic<bool>>(true)) {
    checkLine = [](const std::string&) { return false; };

    // Always focused, "hint" never seen
    searchText = std::make_shared<components::widgets::UncivTextField>(std::string());
    searchText->setMaxLength(100);
    modSelect = std::make_shared<ModSelectBox>(*this);

    add(components::extensions::toLabel("Search text:"));
    add(searchText).growX().row();
    add(components::extensions::toLabel("Mod filter:"));
    add(modSelect).growX().row();
    resultCellIndex = getTopTable()->getCells().size() - 1;
    row();

    // `searchButton = addButton("Search!", KeyCharAndCode.RETURN) { ... }.actor`
    gdx::Cell& searchButtonCell = addButton(
        "Search!", components::input::KeyCharAndCode::RETURN,
        [this]() { startSearch(searchText->getText()); });
    searchButton = std::dynamic_pointer_cast<gdx::TextButton>(searchButtonCell.actor);
    if (!searchButton) {
        // `addButton` always creates a TextButton; this is a defensive fallback only.
        searchButton = std::make_shared<gdx::TextButton>("Search!");
    }
    addCloseButton();

    showListeners.push_back([this]() {
        setKeyboardFocus(searchText.get());
        searchText->selectAll();
    });
    closeListeners.push_back([this]() {
        if (isSearchRunning()) searchJob.cancel();
    });
}

CivilopediaSearchPopup::~CivilopediaSearchPopup() {
    if (aliveToken_) aliveToken_->store(false);
    if (searchJob.isValid() && searchJob.isActive()) searchJob.cancel();
}

std::string CivilopediaSearchPopup::removeDiacritics(const std::string& text) {
    const auto& map = diacriticBaseMap();
    std::string out;
    out.reserve(text.size());
    for (char32_t code : decodeUtf8(text)) {
        if (const auto it = map.find(code); it != map.end()) {
            appendUtf8(out, it->second);
        } else if (!isCombiningMark(code)) {
            appendUtf8(out, code);
        }
    }
    return out;
}

bool CivilopediaSearchPopup::isSearchRunning() const {
    return searchJob.isValid() && searchJob.isActive();
}

models::ruleset::Ruleset& CivilopediaSearchPopup::selectedRuleset() {
    return modSelect->selectedRuleset();
}

gdx::Cell* CivilopediaSearchPopup::resultCell() {
    const std::shared_ptr<gdx::Table>& topTable = getTopTable();
    if (!topTable) return nullptr;
    const std::vector<std::unique_ptr<gdx::Cell>>& cells = topTable->getCells();
    if (resultCellIndex >= cells.size()) return nullptr;
    return cells[resultCellIndex].get();
}

void CivilopediaSearchPopup::startSearch(const std::string& text) {
    components::extensions::disable(*searchButton);
    if (gdx::Gdx::isInitialized()) {
        gdx::Gdx::input().setOnscreenKeyboardVisible(false);
    }

    const std::string normalizedText = removeDiacritics(text);

    if (normalizedText.empty()) {
        checkLine = [](const std::string&) { return true; };
    } else if (gdx::str::contains(normalizedText, ".*") ||
               normalizedText.find('\\') != std::string::npos ||
               normalizedText.find('|') != std::string::npos) {
        try {
            auto regex = std::make_shared<std::regex>(
                normalizedText, std::regex_constants::ECMAScript | std::regex_constants::icase);
            checkLine = [regex](const std::string& line) {
                return std::regex_search(line, *regex);
            };
        } catch (const std::exception&) {
            toast = popups::ToastPopup::create("Invalid regular expression", pediaScreen, 4000);
            components::extensions::enable(*searchButton);
            return;
        }
    } else {
        std::unordered_set<std::string> words;
        for (const std::string& word : gdx::str::split(normalizedText, ' ')) {
            words.insert(word);
        }
        checkLine = [words](const std::string& line) {
            for (const std::string& word : words) {
                if (!gdx::str::contains(line, word, /*ignoreCase=*/true)) return false;
            }
            return true;
        };
    }

    ruleset = &selectedRuleset();

    if (resultExpanderInitialized && resultExpander) {
        resultExpander->innerTable->clearChildren();
    } else {
        components::widgets::ExpanderTab::Config config;
        config.title = "Results";
        config.initContent = [](gdx::Table&) {};
        resultExpander = std::make_shared<components::widgets::ExpanderTab>(config);
        if (auto* cell = resultCell(); cell != nullptr) cell->setActor(resultExpander);
        resultExpander->innerTable->defaults().growX().pad(2.0f);
        resultExpanderInitialized = true;
    }

    const std::weak_ptr<std::atomic<bool>> weakAlive = aliveToken_;
    searchJob = utils::Concurrency::run(
        std::optional<std::string_view>("PediaSearch"),
        [this, weakAlive](utils::CoroutineScope& scope) {
            if (auto alive = weakAlive.lock(); !alive || !alive->load()) return;
            searchLoop(scope);
        });
    searchJob.invokeOnCompletion([this, weakAlive](std::optional<utils::CancellationException>) {
        // Mirrors `searchJob!!.invokeOnCompletion { searchJob = null; runOnGLThread { finishSearch() } }`
        const std::weak_ptr<std::atomic<bool>> innerAlive = weakAlive;
        utils::Concurrency::runOnGLThread([this, innerAlive]() {
            if (auto alive = innerAlive.lock(); !alive || !alive->load()) return;
            finishSearch();
        });
    });
}

void CivilopediaSearchPopup::searchLoop(utils::CoroutineScope& scope) {
    const auto gameInfo = UncivGame::getGameInfoOrNull();
    const logic::GameInfo* gameInfoPtr = gameInfo.get();
    const models::ruleset::Ruleset& activeRuleset = *ruleset;

    for (CivilopediaCategories category : CivilopediaCategoriesUtil::entries()) {
        if (!scope.isActive()) break;
        if (category == CivilopediaCategories::Personality) {
            // Personalities are not searchable because they contain the same text over and over.
            continue;
        }
        if (!activeRuleset.modOptions.isBaseRuleset &&
            category == CivilopediaCategories::Tutorial) {
            // Search tutorials only when the mod filter is a base ruleset.
            continue;
        }
        const CivilopediaCategoryIterator& iterator =
            CivilopediaCategoriesUtil::getCategoryIterator(category);
        if (!iterator) continue;
        for (const std::shared_ptr<ICivilopediaText>& entry :
             iterator(activeRuleset, gameInfoPtr)) {
            if (!scope.isActive()) break;
            if (entry == nullptr) continue;
            if (entry->asINamed() == nullptr) continue;
            if (!activeRuleset.modOptions.isBaseRuleset) {
                const int sort = entry->getSortGroup(activeRuleset);
                if (category == CivilopediaCategories::UnitType && sort < 2) {
                    // Search "Domain:" entries only when the mod filter is a base ruleset.
                    continue;
                }
                if (category == CivilopediaCategories::Belief &&
                    sort == models::ruleset::BeliefTypeUtil::ordinal(
                                models::ruleset::BeliefType::None)) {
                    // Search the synthesized "Beliefs" and "Religions" entries only when the
                    // mod filter is a base ruleset.
                    continue;
                }
            }
            if (entry->isHiddenFromCivilopedia(gameInfoPtr, activeRuleset)) continue;
            searchEntry(scope, *entry);
        }
    }
}

void CivilopediaSearchPopup::searchEntry(utils::CoroutineScope& scope, ICivilopediaText& entry) {
    std::vector<FormattedLine> lines;
    if (const auto header = entry.getCivilopediaTextHeader(); header.has_value()) {
        lines.push_back(*header);
    }
    const std::vector<FormattedLine>& declared = entry.getCivilopediaText();
    lines.insert(lines.end(), declared.begin(), declared.end());
    const std::vector<FormattedLine> generated = entry.getCivilopediaTextLines(*ruleset);
    lines.insert(lines.end(), generated.begin(), generated.end());

    for (const FormattedLine& line : lines) {
        if (!scope.isActive()) break;
        const std::string lineText = removeDiacritics(trHideIcons(line.text));
        if (!checkLine || !checkLine(lineText)) continue;
        addResult(scope, entry);
        break;
    }
}

void CivilopediaSearchPopup::addResult(utils::CoroutineScope& scope, ICivilopediaText& entry) {
    const std::weak_ptr<std::atomic<bool>> weakAlive = aliveToken_;
    ICivilopediaText* entryPtr = &entry;
    scope.launchOnGLThread([this, entryPtr, weakAlive]() {
        if (auto alive = weakAlive.lock(); !alive || !alive->load()) return;
        auto actor = components::extensions::toLabel(
            entryPtr->getIconName(), gdx::Color::WHITE, Constants::defaultFontSize,
            gdx::Align::left);
        const std::string link = entryPtr->makeLink();
        resultExpander->innerTable->add(actor).row();
        components::input::onClick(*actor, [this, link, weakAlive]() {
            if (auto alive = weakAlive.lock(); !alive || !alive->load()) return;
            if (linkAction) linkAction(link);
            close();
        });
    });
}

void CivilopediaSearchPopup::finishSearch() {
    components::extensions::enable(*searchButton);
    if (resultExpander && !resultExpander->innerTable->getCells().empty()) return;
    FormattedLine::Params params;
    params.text = "Nothing found!";
    params.color = "#f53";
    params.header = 3;
    params.centered = true;
    const FormattedLine nothingFoundLine(params);
    auto nothingFound = nothingFoundLine.render(0.0f);
    if (resultExpander) {
        resultExpander->innerTable->add(nothingFound);
    }
}

} // namespace unciv::ui::screens::civilopediascreen
