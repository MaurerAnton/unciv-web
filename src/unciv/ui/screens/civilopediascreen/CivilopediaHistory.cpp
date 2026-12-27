#include "unciv/ui/screens/civilopediascreen/CivilopediaHistory.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"

#include <algorithm>
#include <deque>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace unciv::ui::screens::civilopediascreen {

namespace {

/** Mutable state of the history singleton (mirrors the Kotlin `object` fields). */
struct HistoryState {
    std::deque<CivilopediaHistory::Entry> stack;
    int position = 0;
    int navigatingAwayFrom = -1;
    std::optional<std::vector<std::string>> context;
};

HistoryState& state() {
    static HistoryState instance;
    return instance;
}

/**
 * Recursive on purpose: navigation callbacks re-enter the history via `updateScroll` and
 * `hasBack`, mirroring the single-threaded Kotlin object semantics.
 */
std::recursive_mutex& historyMutex() {
    static std::recursive_mutex mtx;
    return mtx;
}

} // namespace

// --- Accessors ---

const std::deque<CivilopediaHistory::Entry>& CivilopediaHistory::stack() {
    return state().stack;
}

int CivilopediaHistory::position() { return state().position; }

// --- Context handling ---

void CivilopediaHistory::setContext(const models::ruleset::Ruleset& ruleset) {
    // setContext(ruleset.mods.toList().ifEmpty { listOf(ruleset.name) })
    std::vector<std::string> rulesets = ruleset.mods.toVector();
    if (rulesets.empty()) {
        rulesets.push_back(ruleset.name);
    }
    setContext(rulesets);
}

void CivilopediaHistory::setContext(const std::vector<std::string>& rulesets) {
    std::lock_guard<std::recursive_mutex> lock(historyMutex());
    HistoryState& s = state();
    if (s.context.has_value() && *s.context == rulesets) return;
    clear();
    s.context = rulesets;
}

void CivilopediaHistory::clear() {
    std::lock_guard<std::recursive_mutex> lock(historyMutex());
    HistoryState& s = state();
    s.stack.clear();
    s.position = 0;
    s.navigatingAwayFrom = -1;
    s.context = std::nullopt;
}

// --- Recording ---

void CivilopediaHistory::push(CivilopediaCategories category,
                              const std::string& entry,
                              float scroll) {
    std::lock_guard<std::recursive_mutex> lock(historyMutex());
    HistoryState& s = state();
    if (s.navigatingAwayFrom != -1) {
        throw std::logic_error("CivilopediaHistory.push called while navigating inside history");
    }
    if (s.position >= 0 && static_cast<std::size_t>(s.position) < s.stack.size() &&
        s.stack[static_cast<std::size_t>(s.position)].sameEntry(category, entry)) {
        updateScrollAt(s.position, scroll);
        return;
    }
    if (s.position + 1 < static_cast<int>(s.stack.size())) {
        for (int index = static_cast<int>(s.stack.size()) - 1; index >= s.position + 1; --index) {
            s.stack.erase(s.stack.begin() + index);
        }
    }
    s.stack.emplace_back(category, entry, scroll);
    if (static_cast<int>(s.stack.size()) > MAX_DEPTH) {
        s.stack.pop_front();
    }
    s.position = static_cast<int>(s.stack.size()) - 1;
}

void CivilopediaHistory::updateScroll(CivilopediaCategories category,
                                      const std::string& entry,
                                      float scroll) {
    std::lock_guard<std::recursive_mutex> lock(historyMutex());
    HistoryState& s = state();
    const int index = s.navigatingAwayFrom < 0 ? s.position : s.navigatingAwayFrom;
    if (index < 0 || static_cast<std::size_t>(index) >= s.stack.size()) return;
    if (s.stack[static_cast<std::size_t>(index)].sameEntry(category, entry)) {
        updateScrollAt(index, scroll);
    }
}

// --- Navigation ---

bool CivilopediaHistory::back(const EntryPredicate& isValid, const EntryAction& action) {
    std::lock_guard<std::recursive_mutex> lock(historyMutex());
    const int index = findPosition(-1, isValid);
    if (index < 0) return false;
    navigateTo(index, state().stack[static_cast<std::size_t>(index)], action);
    return true;
}

bool CivilopediaHistory::back(const EntryAction& action) {
    EntryPredicate acceptAll = [](const Entry&) { return true; };
    return back(acceptAll, action);
}

bool CivilopediaHistory::hasBack(const EntryPredicate& isValid) {
    std::lock_guard<std::recursive_mutex> lock(historyMutex());
    return findPosition(-1, isValid) >= 0;
}

bool CivilopediaHistory::hasBack() {
    EntryPredicate acceptAll = [](const Entry&) { return true; };
    return hasBack(acceptAll);
}

void CivilopediaHistory::forward(const EntryPredicate& isValid, const EntryAction& action) {
    std::lock_guard<std::recursive_mutex> lock(historyMutex());
    const int index = findPosition(1, isValid);
    if (index < 0) return;
    navigateTo(index, state().stack[static_cast<std::size_t>(index)], action);
}

void CivilopediaHistory::forward(const EntryAction& action) {
    EntryPredicate acceptAll = [](const Entry&) { return true; };
    forward(acceptAll, action);
}

bool CivilopediaHistory::hasForward(const EntryPredicate& isValid) {
    std::lock_guard<std::recursive_mutex> lock(historyMutex());
    return findPosition(1, isValid) >= 0;
}

bool CivilopediaHistory::hasForward() {
    EntryPredicate acceptAll = [](const Entry&) { return true; };
    return hasForward(acceptAll);
}

std::optional<CivilopediaHistory::Entry> CivilopediaHistory::current() {
    std::lock_guard<std::recursive_mutex> lock(historyMutex());
    const HistoryState& s = state();
    if (s.position >= 0 && static_cast<std::size_t>(s.position) < s.stack.size()) {
        return s.stack[static_cast<std::size_t>(s.position)];
    }
    return std::nullopt;
}

bool CivilopediaHistory::isEmpty() {
    std::lock_guard<std::recursive_mutex> lock(historyMutex());
    return state().stack.empty();
}

void CivilopediaHistory::navigateTo(int index, const Entry& entry, const EntryAction& action) {
    std::lock_guard<std::recursive_mutex> lock(historyMutex());
    HistoryState& s = state();
    if (index < 0 || static_cast<std::size_t>(index) >= s.stack.size() ||
        !s.stack[static_cast<std::size_t>(index)].sameEntry(entry.category, entry.entry)) {
        throw std::logic_error(
            "CivilopediaHistory.navigateTo called with `index` not matching `entry` parameter");
    }
    const int previousNavigatingAwayFrom = s.navigatingAwayFrom;
    const int previousPosition = s.position;
    s.navigatingAwayFrom = s.position;
    s.position = index;
    try {
        if (action) action(entry);
    } catch (...) {
        // Mirrors Kotlin's `finally` block.
        s.navigatingAwayFrom = previousNavigatingAwayFrom;
        s.position = previousPosition;
        throw;
    }
    s.navigatingAwayFrom = previousNavigatingAwayFrom;
}

void CivilopediaHistory::forEachIndexedReversed(
    const std::function<void(int, const Entry&)>& action) {
    if (!action) return;
    std::lock_guard<std::recursive_mutex> lock(historyMutex());
    const HistoryState& s = state();
    for (int index = static_cast<int>(s.stack.size()) - 1; index >= 0; --index) {
        action(index, s.stack[static_cast<std::size_t>(index)]);
    }
}

std::string CivilopediaHistory::toString() {
    std::string out;
    out += "CivilopediaHistory\n";
    const int current = position();
    forEachIndexedReversed([&out, current](int index, const Entry& entry) {
        if (index == current) out += "*";
        out += "\t" + CivilopediaCategoriesUtil::label(entry.category) + " - " + entry.entry +
               " (" + gdx::str::formatFloat(entry.scroll, 1) + ")\n";
    });
    return out;
}

// --- Private helpers ---

int CivilopediaHistory::findPosition(int direction, const EntryPredicate& isValid) {
    HistoryState& s = state();
    int index = s.position + direction;
    while (index >= 0 && static_cast<std::size_t>(index) < s.stack.size()) {
        if (!isValid || isValid(s.stack[static_cast<std::size_t>(index)])) return index;
        index += direction;
    }
    return -1;
}

void CivilopediaHistory::updateScrollAt(int index, float scroll) {
    HistoryState& s = state();
    if (index < 0 || static_cast<std::size_t>(index) >= s.stack.size()) return;
    Entry old = s.stack[static_cast<std::size_t>(index)];
    if (old.scroll == scroll) return;
    old.scroll = scroll;
    s.stack[static_cast<std::size_t>(index)] = old;
}

} // namespace unciv::ui::screens::civilopediascreen
