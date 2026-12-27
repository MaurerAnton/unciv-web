#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace unciv::logic {
class GameInfo;
} // namespace unciv::logic

namespace unciv::models::ruleset {
class Ruleset;
} // namespace unciv::models::ruleset

namespace unciv::ui::screens::civilopediascreen {

class ICivilopediaText;

/** Signature of a category image getter: `(name: String, size: Float) -> Actor?`. */
using CivilopediaImageGetter =
    std::function<std::shared_ptr<gdx::Actor>(const std::string&, float)>;

/** Signature of a category iterator: `(ruleset, gameInfo) -> Collection<ICivilopediaText>`. */
using CivilopediaCategoryIterator = std::function<std::vector<std::shared_ptr<ICivilopediaText>>(
    const models::ruleset::Ruleset&, const logic::GameInfo*)>;

/**
 * Enum used as keys for Civilopedia "pages" (categories).
 *
 * - Note names are singular on purpose - a "link" allows both key and label.
 * - **Order of values determines ordering of the categories in the Civilopedia top bar.**
 *
 * Mirrors `com.unciv.ui.screens.civilopediascreen.CivilopediaCategories` 1:1.
 */
enum class CivilopediaCategories {
    Building,
    Wonder,
    Resource,
    Terrain,
    Improvement,
    Unit,
    UnitType,
    Nation,
    Personality,
    Technology,
    Promotion,
    Policy,
    Belief,
    Tutorial,
    Victory,
    UnitNameGroup,
    Difficulty,
    Era,
    Speed
};

inline constexpr std::size_t CIVILOPEDIA_CATEGORIES_COUNT = 19;

/**
 * Static metadata describing one `CivilopediaCategories` entry, mirroring the Kotlin enum's
 * constructor properties (`label`, `getImage`, `binding`, `headerIcon`, `getCategoryIterator`).
 */
struct CivilopediaCategoriesMetadata {
    CivilopediaCategories category;
    /** Canonical Kotlin enum constant name (e.g. `"UnitNameGroup"`). */
    std::string name;
    /** Translatable caption for the Civilopedia button. */
    std::string label;
    /** Optional image getter (`empty` when the Kotlin entry passes `getImage = null`). */
    CivilopediaImageGetter getImage;
    /** Keyboard binding selecting this category. */
    components::input::KeyboardBinding binding;
    /** Icon used for the top-bar category button. */
    std::string headerIcon;
    /** Iterator producing this category's Civilopedia entries. */
    CivilopediaCategoryIterator getCategoryIterator;
};

/**
 * Companion behaviour for `CivilopediaCategories`: entry metadata, enum helpers and lookup by
 * link name.
 */
class CivilopediaCategoriesUtil {
public:
    static const std::array<CivilopediaCategories, CIVILOPEDIA_CATEGORIES_COUNT>& entries();
    static const std::array<CivilopediaCategories, CIVILOPEDIA_CATEGORIES_COUNT>& values();

    static const CivilopediaCategoriesMetadata& metadata(CivilopediaCategories category);

    static const std::string& name(CivilopediaCategories category);
    static const std::string& label(CivilopediaCategories category);
    static const CivilopediaImageGetter& getImage(CivilopediaCategories category);
    static components::input::KeyboardBinding binding(CivilopediaCategories category);
    static const std::string& headerIcon(CivilopediaCategories category);
    static const CivilopediaCategoryIterator& getCategoryIterator(CivilopediaCategories category);

    static int ordinal(CivilopediaCategories category);

    /** Exact lookup by canonical enum name; throws `std::invalid_argument` if invalid. */
    static CivilopediaCategories valueOf(const std::string& categoryName);

    /** Safe lookup by canonical enum name. */
    static std::optional<CivilopediaCategories> safeValueOf(const std::string& categoryName);

    static bool isValid(const std::string& categoryName);

    /**
     * Resolves a Civilopedia link category, accepting the enum name or its (translated) label.
     * Mirrors `CivilopediaCategories.fromLink(name)`.
     */
    static std::optional<CivilopediaCategories> fromLink(const std::string& linkName);

    /** Mirrors `private fun Ruleset.getCivilopediaTutorials()`. */
    static std::vector<std::shared_ptr<ICivilopediaText>> getCivilopediaTutorials(
        const models::ruleset::Ruleset& ruleset);
};

// Free helper functions for ergonomic access.
const CivilopediaCategoriesMetadata& civilopediaCategoriesMetadata(CivilopediaCategories category);
std::optional<CivilopediaCategories> civilopediaCategoriesFromLink(const std::string& linkName);

} // namespace unciv::ui::screens::civilopediascreen
