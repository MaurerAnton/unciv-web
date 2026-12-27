#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/city/CityConstructions.hpp"
#include "unciv/models/ruleset/IConstruction.hpp"

#include <functional>
#include <string>

// Forward declaration for higher-layer view wrapper in its upstream namespace.
namespace unciv::view {
class CityConstructionsView;
} // namespace unciv::view

namespace unciv::ui::components::extensions {

/**
 * Runtime hook interface bridging `view::CityConstructionsView` to its underlying
 * `logic::city::CityConstructions` and view methods when `unciv::view` is in another batch.
 */
struct ViewExtensionsHooks {
    /** Mirrors `cityConstructionsView.getCityConstructions()`. */
    std::function<const logic::city::CityConstructions*(const view::CityConstructionsView&)>
        getCityConstructions;

    /** Mirrors `cityConstructionsView.getConstruction(constructionName)`. */
    std::function<const models::ruleset::IConstruction*(
        const view::CityConstructionsView&, const std::string& constructionName)>
        getConstruction;

    /** Mirrors `cityConstructionsView.turnsToConstruction(name, useStoredProduction)`. */
    std::function<int(const view::CityConstructionsView&,
                      const std::string& constructionName,
                      bool useStoredProduction)>
        turnsToConstruction;

    /** Mirrors `cityConstructionsView.getWorkDone(name)`. */
    std::function<int(const view::CityConstructionsView&, const std::string& constructionName)>
        getWorkDone;
};

/** Registers runtime hooks used by `CityConstructionsView` extension functions. */
void setViewExtensionsHooks(ViewExtensionsHooks hooks);

/** Returns a copy of the active `ViewExtensionsHooks`. */
ViewExtensionsHooks getViewExtensionsHooks();

/** Resets `ViewExtensionsHooks` to empty defaults. */
void resetViewExtensionsHooks();

/**
 * Formats production cost, remaining turns, and alternative stat purchase costs for
 * [constructionName] on [cityConstructions].
 *
 * @param constructionName needs to be a non-perpetual construction, else an empty string is returned.
 */
std::string getTurnsToConstructionString(const logic::city::CityConstructions& cityConstructions,
                                         const std::string& constructionName,
                                         bool useStoredProduction = true);

/**
 * Formats production cost, remaining turns, and alternative stat purchase costs for
 * [construction] on [cityConstructions].
 *
 * @param construction needs to be a non-perpetual construction, else an empty string is returned.
 */
std::string getTurnsToConstructionString(const logic::city::CityConstructions& cityConstructions,
                                         const models::ruleset::IConstruction& construction,
                                         bool useStoredProduction = true);

/**
 * View-wrapper overload mirroring
 * `CityConstructionsView.getTurnsToConstructionString(constructionName, useStoredProduction)`.
 */
std::string getTurnsToConstructionString(const view::CityConstructionsView& view,
                                         const std::string& constructionName,
                                         bool useStoredProduction = true);

/**
 * View-wrapper overload mirroring
 * `CityConstructionsView.getTurnsToConstructionString(construction, useStoredProduction)`.
 */
std::string getTurnsToConstructionString(const view::CityConstructionsView& view,
                                         const models::ruleset::IConstruction& construction,
                                         bool useStoredProduction = true);

} // namespace unciv::ui::components::extensions
