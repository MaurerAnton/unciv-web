#include "unciv/ui/screens/civilopediascreen/FormattedLine.hpp"

#include "gdx/Gdx.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/models/metadata/BaseRuleset.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/models/ruleset/validation/RulesetValidator.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/widgets/ColorMarkupLabel.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/civilopediascreen/CivilopediaCategories.hpp"
#include "unciv/ui/screens/civilopediascreen/CivilopediaScreen.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace unciv::ui::screens::civilopediascreen {

namespace {

// --- String extension helpers mirroring the private Kotlin extensions in FormattedLine.kt ---

/** Determines if a string looks like a link understood by the OS (`String.hasProtocol`). */
bool hasProtocol(const std::string& value) {
    return gdx::str::startsWith(value, "http://") || gdx::str::startsWith(value, "https://") ||
           gdx::str::startsWith(value, "mailto:");
}

/**
 * Determines if a section of a string is composed entirely of hex digits.
 * @param start starting index
 * @param length length of section (if == 0 returns `false`, if receiver too short returns `false`)
 */
bool isHex(const std::string& value, int start, int length) {
    if (length == 0) return false;
    if (static_cast<std::size_t>(start) + static_cast<std::size_t>(length) > value.size()) {
        return false;
    }
    for (int i = 0; i < length; ++i) {
        const char c = value[static_cast<std::size_t>(start + i)];
        const bool isDigit = c >= '0' && c <= '9';
        const bool isLowerHex = c >= 'a' && c <= 'f';
        const bool isUpperHex = c >= 'A' && c <= 'F';
        if (!isDigit && !isLowerHex && !isUpperHex) return false;
    }
    return true;
}

// --- Ruleset cache used by `FormattedLine.getUniqueLink` ---

std::mutex& uniqueLinkMutex() {
    static std::mutex mtx;
    return mtx;
}

const models::ruleset::Ruleset*& cachedRulesetSlot() {
    static const models::ruleset::Ruleset* cached = nullptr;
    return cached;
}

std::unordered_map<std::string, CivilopediaCategories>& cachedNameMapSlot() {
    static std::unordered_map<std::string, CivilopediaCategories> map;
    return map;
}

/** Shared, lazy-initialized empty ruleset used when no game and no ruleset is available. */
const models::ruleset::Ruleset& emptyRuleset() {
    static const models::ruleset::Ruleset ruleset;
    return ruleset;
}

/** Mirrors `FormattedLine.Companion.getCurrentRuleset()` but returns a stable pointer. */
const models::ruleset::Ruleset* getCurrentRulesetPtr() {
    if (!UncivGame::isCurrentInitialized()) return nullptr;
    UncivGame& game = UncivGame::current();
    if (game.gameInfo == nullptr) {
        // Best bet when we're running this without a gameInfo
        if (auto screen = game.getScreen()) {
            if (auto* pedia = dynamic_cast<CivilopediaScreen*>(screen.get())) {
                return &pedia->ruleset;
            }
        }
        const std::string& vanillaName =
            models::metadata::fullName(models::metadata::BaseRuleset::Civ_V_Vanilla);
        return models::ruleset::RulesetCache::instance().get(vanillaName);
    }
    return &game.gameInfo->ruleset;
}

/** Mirrors `FormattedLine.Companion.initNamesCategoryMap(ruleSet)`. */
std::unordered_map<std::string, CivilopediaCategories> initNamesCategoryMap(
    const models::ruleset::Ruleset& ruleSet) {
    using models::ruleset::Building;
    using models::ruleset::CivilopediaCategoriesTagPlaceholder; // never defined on purpose

    return {};
}

} // namespace

} // namespace unciv::ui::screens::civilopediascreen
