#include "unciv/ui/components/extensions/ViewExtensions.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/stats/Stat.hpp"

#include <mutex>
#include <stdexcept>
#include <utility>
#include <vector>

namespace unciv::ui::components::extensions {

namespace {

// U+2699 gear glyph matching com.unciv.ui.components.fonts.Fonts.production.
constexpr const char* kFontsProductionGlyph = "\xE2\x9A\x99";
// U+23F3 hourglass glyph matching com.unciv.ui.components.fonts.Fonts.turn.
constexpr const char* kFontsTurnGlyph = "\xE2\x8F\xB3";

std::mutex& hooksMutex() {
    static std::mutex mtx;
    return mtx;
}

ViewExtensionsHooks& hooksSlot() {
    static ViewExtensionsHooks hooks;
    return hooks;
}

ViewExtensionsHooks currentHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    return hooksSlot();
}

std::string buildTurnsToConstructionString(const logic::city::City& city,
                                           const models::ruleset::INonPerpetualConstruction& nonPerp,
                                           int turns,
                                           int currentProgress) {
    if (city.civ == nullptr) {
        throw std::logic_error("City::civ is null in getTurnsToConstructionString");
    }

    const int cost = nonPerp.getProductionCost(*city.civ, &city);
    std::vector<std::string> lines;

    const auto unbuildableUniques =
        nonPerp.getMatchingUniques(models::ruleset::unique::UniqueType::Unbuildable);
    bool hasUnbuildable = false;
    for (const auto* unique : unbuildableUniques) {
        if (unique != nullptr && unique->conditionalsApply(city.state)) {
            hasUnbuildable = true;
            break;
        }
    }
    const bool buildable = !hasUnbuildable;

    if (buildable) {
        std::string line;
        if (currentProgress != 0) {
            line += std::to_string(currentProgress) + "/";
        }
        line += std::to_string(cost);
        line += kFontsProductionGlyph;
        line += " ";
        line += std::to_string(turns);
        line += kFontsTurnGlyph;
        lines.push_back(std::move(line));
    }

    std::vector<std::string> statBuyParts;
    for (models::stats::Stat stat : models::stats::StatUtil::entries()) {
        if ((stat != models::stats::Stat::Gold || !buildable) &&
            nonPerp.canBePurchasedWithStat(&city, stat)) {
            const auto buyCost = nonPerp.getStatBuyCost(city, stat);
            std::string buyText = buyCost.has_value() ? std::to_string(*buyCost) : "null";
            buyText += models::stats::StatUtil::character(stat);
            statBuyParts.push_back(std::move(buyText));
        }
    }
    if (!statBuyParts.empty()) {
        lines.push_back(gdx::str::join(statBuyParts, " / "));
    }

    return gdx::str::join(lines, "\n", "\n");
}

} // namespace

void setViewExtensionsHooks(ViewExtensionsHooks hooks) {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = std::move(hooks);
}

ViewExtensionsHooks getViewExtensionsHooks() {
    return currentHooks();
}

void resetViewExtensionsHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = ViewExtensionsHooks{};
}

std::string getTurnsToConstructionString(const logic::city::CityConstructions& cityConstructions,
                                         const std::string& constructionName,
                                         bool useStoredProduction) {
    return getTurnsToConstructionString(
        cityConstructions, cityConstructions.getConstruction(constructionName), useStoredProduction);
}

std::string getTurnsToConstructionString(const logic::city::CityConstructions& cityConstructions,
                                         const models::ruleset::IConstruction& construction,
                                         bool useStoredProduction) {
    const auto* nonPerp =
        dynamic_cast<const models::ruleset::INonPerpetualConstruction*>(&construction);
    if (nonPerp == nullptr) {
        return "";
    }
    if (cityConstructions.city == nullptr) {
        throw std::logic_error("CityConstructions::city is null in getTurnsToConstructionString");
    }
    const int turns =
        cityConstructions.turnsToConstruction(nonPerp->name, useStoredProduction);
    const int currentProgress =
        useStoredProduction ? cityConstructions.getWorkDone(nonPerp->name) : 0;
    return buildTurnsToConstructionString(*cityConstructions.city, *nonPerp, turns, currentProgress);
}

std::string getTurnsToConstructionString(const view::CityConstructionsView& view,
                                         const std::string& constructionName,
                                         bool useStoredProduction) {
    const auto hooks = currentHooks();
    if (hooks.getConstruction) {
        const auto* construction = hooks.getConstruction(view, constructionName);
        if (construction == nullptr) {
            return "";
        }
        return getTurnsToConstructionString(view, *construction, useStoredProduction);
    }
    if (!hooks.getCityConstructions) {
        throw std::logic_error(
            "ViewExtensionsHooks::getCityConstructions is not registered");
    }
    const auto* constructions = hooks.getCityConstructions(view);
    if (constructions == nullptr) {
        throw std::logic_error(
            "ViewExtensionsHooks::getCityConstructions returned null");
    }
    return getTurnsToConstructionString(*constructions, constructionName, useStoredProduction);
}

std::string getTurnsToConstructionString(const view::CityConstructionsView& view,
                                         const models::ruleset::IConstruction& construction,
                                         bool useStoredProduction) {
    const auto* nonPerp =
        dynamic_cast<const models::ruleset::INonPerpetualConstruction*>(&construction);
    if (nonPerp == nullptr) {
        return "";
    }
    const auto hooks = currentHooks();
    if (!hooks.getCityConstructions) {
        throw std::logic_error(
            "ViewExtensionsHooks::getCityConstructions is not registered");
    }
    const auto* constructions = hooks.getCityConstructions(view);
    if (constructions == nullptr || constructions->city == nullptr) {
        throw std::logic_error(
            "ViewExtensionsHooks::getCityConstructions returned null or uninitialized city");
    }
    const int turns = hooks.turnsToConstruction
        ? hooks.turnsToConstruction(view, nonPerp->name, useStoredProduction)
        : constructions->turnsToConstruction(nonPerp->name, useStoredProduction);
    const int currentProgress = useStoredProduction
        ? (hooks.getWorkDone ? hooks.getWorkDone(view, nonPerp->name)
                             : constructions->getWorkDone(nonPerp->name))
        : 0;
    return buildTurnsToConstructionString(*constructions->city, *nonPerp, turns, currentProgress);
}

} // namespace unciv::ui::components::extensions
