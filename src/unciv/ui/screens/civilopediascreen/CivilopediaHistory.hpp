#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/ui/screens/civilopediascreen/CivilopediaCategories.hpp"

#include <deque>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace unciv::models::ruleset {
class Ruleset;
} // namespace unciv::models::ruleset

namespace unciv::ui::screens::civilopediascreen {

/**
 * Navigation history for the Civilopedia: a bounded stack of `Entry` positions plus a cursor.
 *
 * Mirrors `com.unciv.ui.screens.civilopediascreen.CivilopediaHistory` (Kotlin `object
 * CivilopediaHistory : Iterable<Entry>`) 1:1, exposed here as a singleton with static methods.
 */
class CivilopediaHistory {
public:
    static constexpr int MAX_DEPTH = 50;

    /** A single history position. Mirrors `CivilopediaHistory.Entry` (a Kotlin data class). */
    struct Entry {
        CivilopediaCategories category = CivilopediaCategories::Tutorial;
        std::string entry;
        float scroll = 0.0f;

        Entry() = default;
        Entry(CivilopediaCategories categoryValue, std::string entryValue, float scrollValue)
            : category(categoryValue), entry(std::move(entryValue)), scroll(scrollValue) {}

        bool operator==(const Entry& other) const {
            return category == other.category && entry == other.entry && scroll == other.scroll;
        }
        bool operator!=(const Entry& other) const { return !(*this == other); }

        /** Mirrors `private fun Entry.sameEntry(category, entry)`. */
        bool sameEntry(CivilopediaCategories categoryValue, const std::string& entryValue) const {
            return category == categoryValue && entry == entryValue;
        }
    };

    /** Predicate used to mark entries that should be skipped during navigation. */
    using EntryPredicate = std::function<bool(const Entry&)>;
    /** Delegate performing the actual navigation. */
    using EntryAction = std::function<void(const Entry&)>;

    CivilopediaHistory() = delete;

    /** Read-only view over the stack, mirroring `override fun iterator()`. */
    static const std::deque<Entry>& stack();

    static int position();

    /** Allows the history to reset when the `ruleset` changes. */
    static void setContext(const models::ruleset::Ruleset& ruleset);

    /** Overload used by tests and by `setContext(ruleset)`. */
    static void setContext(const std::vector<std::string>& rulesets);

    static void clear();

    /**
     * Records a new position.
     *
     * If `category`/`entry` match the `current` entry, calls `updateScroll` instead of adding.
     * If there are forward entries, those are pruned before adding the new entry.
     * Forbidden while `navigateTo` is underway (throws `std::logic_error`).
     */
    static void push(CivilopediaCategories category, const std::string& entry, float scroll);

    /**
     * Updates the vertical scroll position for `category`/`entry`.
     *
     * Updates `current` if any, or the previous entry while `navigateTo` is underway.
     * Silently ignores when `category`/`entry` do not match the "current" entry.
     */
    static void updateScroll(CivilopediaCategories category, const std::string& entry, float scroll);

    /**
     * Navigate one step back, if any. Does nothing if `isEmpty()` or `hasBack() == false`.
     * @return `true` if navigation happened.
     */
    static bool back(const EntryPredicate& isValid, const EntryAction& action);
    static bool back(const EntryAction& action);

    /** Is there an entry to go back to? */
    static bool hasBack(const EntryPredicate& isValid);
    static bool hasBack();

    /**
     * Navigate one step forward, if any. Does nothing if `isEmpty()` or `hasForward() == false`.
     */
    static void forward(const EntryPredicate& isValid, const EntryAction& action);
    static void forward(const EntryAction& action);

    /** Is there an entry to go forward to? */
    static bool hasForward(const EntryPredicate& isValid);
    static bool hasForward();

    static std::optional<Entry> current();

    static bool isEmpty();

    /**
     * Navigation helper that ensures code in `action` can't call `push` or `updateScroll` at the
     * wrong position.
     *
     * For use by `back`, `forward` and `CivilopediaHistoryMenu`.
     */
    static void navigateTo(int index, const Entry& entry, const EntryAction& action);

    /** Non-allocating version of `for ((index, entry) in CivilopediaHistory.withIndex().reversed())`. */
    static void forEachIndexedReversed(const std::function<void(int, const Entry&)>& action);

    /** Debugger visualization. Mirrors `override fun toString()`. */
    static std::string toString();

private:
    static int findPosition(int direction, const EntryPredicate& isValid);
    static void updateScrollAt(int index, float scroll);
};

} // namespace unciv::ui::screens::civilopediascreen
