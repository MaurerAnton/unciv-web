#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tech/Era.hpp"
#include "unciv/ui/images/ImageGetter.hpp"

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

// Forward declarations for higher-layer UI/view types not yet translated.
namespace unciv::ui::components::tilegroups {
class TileSetStrings;
} // namespace unciv::ui::components::tilegroups

namespace unciv::view {
class ForeignCivView;
} // namespace unciv::view

namespace unciv::ui::images {

/**
 * Unit placeholder type mirroring Kotlin `Unit` for `ImageAttempter<Unit>` usages
 * when no bound scope object is needed.
 */
struct UnitScope {};

/**
 * Runtime hooks decoupling `ImageAttempter::tryEraImage` from the complete definitions of
 * `unciv::view::ForeignCivView` and `unciv::ui::components::tilegroups::TileSetStrings`.
 */
struct ImageAttempterHooks {
    /** Mirrors `&civView.ruleset`. */
    std::function<const models::ruleset::Ruleset*(const view::ForeignCivView& civView)>
        getCivViewRuleset;

    /** Mirrors `civView.getEra().eraNumber`. */
    std::function<int(const view::ForeignCivView& civView)> getCivViewEraNumber;

    /** Mirrors `tileSetStrings.tag` (defaults to `"-"` when unset). */
    std::function<std::string(const components::tilegroups::TileSetStrings& tileSetStrings)>
        getTileSetStringsTag;

    /**
     * Mirrors `tileSetStrings.getString(parts...)`.
     * Defaults to simple concatenation of `parts` when unset.
     */
    std::function<std::string(const components::tilegroups::TileSetStrings& tileSetStrings,
                              const std::vector<std::string>& parts)>
        getTileSetStringsConcat;
};

/** Global hook registry for `ImageAttempter` era-image resolution. */
class ImageAttempterHookRegistry {
public:
    static void setRuntimeHooks(ImageAttempterHooks hooks);
    static ImageAttempterHooks getRuntimeHooks();
    static void resetRuntimeHooks();

    /**
     * Computes ordered era candidate image paths for `tryEraImage`, from the civ's current era
     * down to the first era defined, descending by `eraNumber`.
     */
    static std::vector<std::string> buildEraCandidatePaths(
        const view::ForeignCivView& civView,
        const std::string& locationToCheck,
        const std::optional<std::string>& style,
        const components::tilegroups::TileSetStrings& tileSetStrings);

    /**
     * Standalone overload accepting explicit `ruleset`, `currentEraNumber`, and separator `tag`
     * (with optional concat function).
     */
    static std::vector<std::string> buildEraCandidatePaths(
        const models::ruleset::Ruleset& ruleset,
        int currentEraNumber,
        const std::string& locationToCheck,
        const std::optional<std::string>& style,
        std::string_view tag = "-",
        const std::function<std::string(const std::vector<std::string>&)>& concatFn = nullptr);
};

/**
 * Metaprogrammy class for short-circuitingly finding the first existing of multiple image options
 * according to `ImageGetter::imageExists`.
 *
 * Has a `tryImage` method that can be chain-called with functions returning candidate image paths.
 * The first function to return a valid image path stops subsequently chained calls from having
 * any effect, and its result is saved to be retrieved by `getPath`, `getPathOrNull`, and `getImage`.
 *
 * Binds candidate functions to a `scope` instance of type `T` provided to the constructor.
 * Use `UnitScope{}` when no scope is needed.
 *
 * Non-reusable.
 *
 * Mirrors `com.unciv.ui.images.ImageAttempter<out T : Any>` 1:1.
 */
template <typename T = UnitScope>
class ImageAttempter {
public:
    T scope;

    explicit ImageAttempter(T scopeValue) : scope(std::move(scopeValue)) {}

    /** Whether a valid image path has already been tried. Once true, further calls are no-ops. */
    bool isImageFound() const noexcept { return imageFound_; }

    /**
     * Chainable method that uses `ImageGetter::imageExists` to check whether an image exists.
     * `fileName` may take `(const T&)` or `()` and return `std::optional<std::string>` or `std::string`.
     */
    template <typename Fn>
    ImageAttempter<T>& tryImage(bool active, Fn&& fileName) {
        if (!active) {
            return *this;
        }
        if (!imageFound_) {
            const std::optional<std::string> imagePath = invokeCandidate(std::forward<Fn>(fileName));
            if (imagePath.has_value()) {
                lastTriedFileName_ = *imagePath;
                if (ImageGetter::imageExists(*imagePath)) {
                    imageFound_ = true;
                }
            }
        }
        return *this;
    }

    /** Convenience overload with `active = true`. */
    template <typename Fn>
        requires (!std::is_same_v<std::remove_cvref_t<Fn>, bool>)
    ImageAttempter<T>& tryImage(Fn&& fileName) {
        return tryImage(true, std::forward<Fn>(fileName));
    }

    /**
     * Chainable method that makes multiple invocations to `tryImage` over any iterable container
     * of candidate-producing callables (mirrors `tryImages(fileNames: Sequence<T.() -> String?>)`).
     */
    template <typename Range>
    ImageAttempter<T>& tryImages(const Range& fileNames) {
        for (const auto& candidate : fileNames) {
            tryImage(true, candidate);
        }
        return *this;
    }

    /**
     * Try to load era-specific image variants.
     *
     * Tries eras from the civ's current one down to the first era defined, by json order of eras.
     * Result looks like `"Plains-Rome-Ancient era"`: `style` goes before era if supplied.
     */
    ImageAttempter<T>& tryEraImage(
        const view::ForeignCivView& civView,
        const std::string& locationToCheck,
        const std::optional<std::string>& style,
        const components::tilegroups::TileSetStrings& tileSetStrings,
        bool active = true) {
        if (!active) {
            return *this;
        }
        const std::vector<std::string> candidates =
            ImageAttempterHookRegistry::buildEraCandidatePaths(
                civView, locationToCheck, style, tileSetStrings);
        std::vector<std::function<std::optional<std::string>(const T&)>> suppliers;
        suppliers.reserve(candidates.size());
        for (const std::string& candidate : candidates) {
            suppliers.emplace_back([candidate](const T&) -> std::optional<std::string> {
                return candidate;
            });
        }
        return tryImages(suppliers);
    }

    /**
     * Standalone overload accepting explicit `ruleset`, `currentEraNumber`, and separator `tag`
     * without requiring `ForeignCivView` or `TileSetStrings` hooks.
     */
    ImageAttempter<T>& tryEraImage(
        const models::ruleset::Ruleset& ruleset,
        int currentEraNumber,
        const std::string& locationToCheck,
        const std::optional<std::string>& style = std::nullopt,
        std::string_view tag = "-",
        bool active = true) {
        if (!active) {
            return *this;
        }
        const std::vector<std::string> candidates =
            ImageAttempterHookRegistry::buildEraCandidatePaths(
                ruleset, currentEraNumber, locationToCheck, style, tag);
        std::vector<std::function<std::optional<std::string>(const T&)>> suppliers;
        suppliers.reserve(candidates.size());
        for (const std::string& candidate : candidates) {
            suppliers.emplace_back([candidate](const T&) -> std::optional<std::string> {
                return candidate;
            });
        }
        return tryImages(suppliers);
    }

    /** @return The first valid image filename given to `tryImage` if any, or the last tried filename otherwise. */
    const std::optional<std::string>& getPath() const noexcept { return lastTriedFileName_; }

    /** @return The first valid image filename given to `tryImage` if any, or `std::nullopt` if no valid image was tried. */
    std::optional<std::string> getPathOrNull() const {
        return imageFound_ ? lastTriedFileName_ : std::nullopt;
    }

    /** @return The first valid image specified to `tryImage` if any, or the last tried image otherwise. */
    std::shared_ptr<gdx::Image> getImage() const {
        return ImageGetter::getImage(lastTriedFileName_);
    }

private:
    template <typename Fn>
    std::optional<std::string> invokeCandidate(Fn&& fn) const {
        if constexpr (std::invocable<Fn, const T&>) {
            return normalizeCandidateResult(std::invoke(std::forward<Fn>(fn), scope));
        } else if constexpr (std::invocable<Fn>) {
            return normalizeCandidateResult(std::invoke(std::forward<Fn>(fn)));
        } else {
            static_assert(std::invocable<Fn, const T&> || std::invocable<Fn>,
                          "ImageAttempter::tryImage callable must accept (const T&) or ()");
            return std::nullopt;
        }
    }

    static std::optional<std::string> normalizeCandidateResult(std::optional<std::string> value) {
        return value;
    }

    static std::optional<std::string> normalizeCandidateResult(std::string value) {
        return value;
    }

    static std::optional<std::string> normalizeCandidateResult(const char* value) {
        if (value == nullptr) {
            return std::nullopt;
        }
        return std::string(value);
    }

    static std::optional<std::string> normalizeCandidateResult(std::nullopt_t) {
        return std::nullopt;
    }

    static std::optional<std::string> normalizeCandidateResult(std::nullptr_t) {
        return std::nullopt;
    }

    std::optional<std::string> lastTriedFileName_;
    bool imageFound_ = false;
};

} // namespace unciv::ui::images
