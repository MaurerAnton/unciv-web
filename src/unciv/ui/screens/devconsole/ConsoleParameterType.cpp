#include "unciv/ui/screens/devconsole/ConsoleParameterType.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"
#include "unciv/logic/map/mapgenerator/RiverGenerator.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActionModifiers.hpp"
#include "unciv/models/ruleset/tile/TerrainType.hpp"
#include "unciv/models/ruleset/unique/UniqueParameterType.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/ui/screens/devconsole/DevConsolePopup.hpp"

#include <utility>

namespace unciv::ui::screens::devconsole {

namespace {

std::size_t toIndex(ConsoleParameterType type) noexcept {
    const int raw = static_cast<int>(type);
    if (raw < 0 || raw >= static_cast<int>(CONSOLE_PARAMETER_TYPE_COUNT)) {
        return 0;
    }
    return static_cast<std::size_t>(raw);
}

const std::array<std::string, CONSOLE_PARAMETER_TYPE_COUNT>& parameterTypeNames() {
    static const std::array<std::string, CONSOLE_PARAMETER_TYPE_COUNT> kNames = {
        "none",
        "civName",
        "unitName",
        "promotionName",
        "improvementName",
        "featureName",
        "terrainName",
        "resourceName",
        "stat",
        "religionName",
        "buildingName",
        "direction",
        "policyName",
        "techName",
        "cityName",
        "triggeredCivUniqueTemplate",
        "triggeredUnitUniqueTemplate",
        "difficulty",
        "boolean",
        "diplomacyFlag",
        "diplomaticModifier",
        "newCivName",
        "tileFilter",
        "gpName",
        "quest",
        "cityState",
        "unitAction"
    };
    return kNames;
}

} // namespace

const std::array<ConsoleParameterType, CONSOLE_PARAMETER_TYPE_COUNT>&
ConsoleParameterTypeUtil::entries() {
    static constexpr std::array<ConsoleParameterType, CONSOLE_PARAMETER_TYPE_COUNT> kEntries = {
        ConsoleParameterType::none,
        ConsoleParameterType::civName,
        ConsoleParameterType::unitName,
        ConsoleParameterType::promotionName,
        ConsoleParameterType::improvementName,
        ConsoleParameterType::featureName,
        ConsoleParameterType::terrainName,
        ConsoleParameterType::resourceName,
        ConsoleParameterType::stat,
        ConsoleParameterType::religionName,
        ConsoleParameterType::buildingName,
        ConsoleParameterType::direction,
        ConsoleParameterType::policyName,
        ConsoleParameterType::techName,
        ConsoleParameterType::cityName,
        ConsoleParameterType::triggeredCivUniqueTemplate,
        ConsoleParameterType::triggeredUnitUniqueTemplate,
        ConsoleParameterType::difficulty,
        ConsoleParameterType::boolean,
        ConsoleParameterType::diplomacyFlag,
        ConsoleParameterType::diplomaticModifier,
        ConsoleParameterType::newCivName,
        ConsoleParameterType::tileFilter,
        ConsoleParameterType::gpName,
        ConsoleParameterType::quest,
        ConsoleParameterType::cityState,
        ConsoleParameterType::unitAction
    };
    return kEntries;
}

const std::array<ConsoleParameterType, CONSOLE_PARAMETER_TYPE_COUNT>&
ConsoleParameterTypeUtil::values() {
    return entries();
}

const std::string& ConsoleParameterTypeUtil::name(ConsoleParameterType type) {
    return parameterTypeNames()[toIndex(type)];
}

bool ConsoleParameterTypeUtil::preferquoted(ConsoleParameterType type) noexcept {
    return type == ConsoleParameterType::triggeredCivUniqueTemplate ||
           type == ConsoleParameterType::triggeredUnitUniqueTemplate ||
           type == ConsoleParameterType::tileFilter;
}

ConsoleParameterType ConsoleParameterTypeUtil::safeValueOf(std::string_view nameValue) {
    const auto& allEntries = entries();
    const auto& allNames = parameterTypeNames();
    for (std::size_t i = 0; i < CONSOLE_PARAMETER_TYPE_COUNT; ++i) {
        if (allNames[i] == nameValue) {
            return allEntries[i];
        }
    }
    return ConsoleParameterType::none;
}

std::vector<std::string> ConsoleParameterTypeUtil::getOptions(ConsoleParameterType type,
                                                              const logic::GameInfo& gameInfo) {
    std::vector<std::string> out;
    const models::ruleset::Ruleset& ruleset = gameInfo.ruleset;

    switch (type) {
        case ConsoleParameterType::none:
            return out;

        case ConsoleParameterType::civName:
            out.reserve(gameInfo.civilizations.size());
            for (const auto& civ : gameInfo.civilizations) {
                if (civ) {
                    out.push_back(civ->civID);
                }
            }
            return out;

        case ConsoleParameterType::unitName:
            return ruleset.units.keys();

        case ConsoleParameterType::promotionName:
            return ruleset.unitPromotions.keys();

        case ConsoleParameterType::improvementName:
            return ruleset.tileImprovements.keys();

        case ConsoleParameterType::featureName:
            for (const auto& [key, terrain] : ruleset.terrains) {
                (void)key;
                if (terrain.type == models::ruleset::tile::TerrainType::TerrainFeature) {
                    out.push_back(terrain.name);
                }
            }
            return out;

        case ConsoleParameterType::terrainName:
            for (const auto& [key, terrain] : ruleset.terrains) {
                (void)key;
                if (models::ruleset::tile::TerrainTypeUtil::isBaseTerrain(terrain.type) ||
                    terrain.type == models::ruleset::tile::TerrainType::NaturalWonder) {
                    out.push_back(terrain.name);
                }
            }
            return out;

        case ConsoleParameterType::resourceName:
            return ruleset.tileResources.keys();

        case ConsoleParameterType::stat:
            return models::stats::StatUtil::names().toVector();

        case ConsoleParameterType::religionName:
            return gameInfo.religions.keys();

        case ConsoleParameterType::buildingName:
            return ruleset.buildings.keys();

        case ConsoleParameterType::direction:
            return logic::map::mapgenerator::RiverGenerator::riverDirectionNames();

        case ConsoleParameterType::policyName: {
            out = ruleset.policyBranches.keys();
            const std::vector<std::string> policyKeys = ruleset.policies.keys();
            out.insert(out.end(), policyKeys.begin(), policyKeys.end());
            return out;
        }

        case ConsoleParameterType::techName:
            return ruleset.technologies.keys();

        case ConsoleParameterType::cityName:
            for (const auto& civ : gameInfo.civilizations) {
                if (!civ) {
                    continue;
                }
                for (const auto& city : civ->cities) {
                    if (city) {
                        out.push_back(city->name);
                    }
                }
            }
            return out;

        case ConsoleParameterType::triggeredCivUniqueTemplate:
            return getTriggeredUniques(models::ruleset::unique::UniqueTarget::Triggerable);

        case ConsoleParameterType::triggeredUnitUniqueTemplate:
            return getTriggeredUniques(models::ruleset::unique::UniqueTarget::UnitTriggerable);

        case ConsoleParameterType::difficulty:
            return ruleset.difficulties.keys();

        case ConsoleParameterType::boolean:
            return {"true", "false"};

        case ConsoleParameterType::diplomacyFlag: {
            const auto& flags = logic::civilization::diplomacy::DiplomacyFlagsUtil::entries();
            out.reserve(flags.size());
            for (const auto flag : flags) {
                out.push_back(logic::civilization::diplomacy::DiplomacyFlagsUtil::name(flag));
            }
            return out;
        }

        case ConsoleParameterType::diplomaticModifier: {
            const auto& modifiers =
                logic::civilization::diplomacy::DiplomaticModifiersUtil::entries();
            out.reserve(modifiers.size());
            for (const auto modifier : modifiers) {
                out.push_back(
                    logic::civilization::diplomacy::DiplomaticModifiersUtil::name(modifier));
            }
            return out;
        }

        case ConsoleParameterType::newCivName:
            for (const auto& [nationName, nation] : ruleset.nations) {
                (void)nation;
                bool exists = false;
                for (const auto& civ : gameInfo.civilizations) {
                    if (civ && civ->nation().name == nationName) {
                        exists = true;
                        break;
                    }
                }
                if (!exists) {
                    out.push_back(nationName);
                }
            }
            return out;

        case ConsoleParameterType::tileFilter:
            return models::ruleset::unique::UniqueParameterTypeUtil::getKnownValuesForAutocomplete(
                       models::ruleset::unique::UniqueParameterType::TileFilter, ruleset)
                .toVector();

        case ConsoleParameterType::gpName:
            for (const auto& [key, unit] : ruleset.units) {
                (void)key;
                if (unit.isGreatPerson()) {
                    out.push_back(unit.name);
                }
            }
            return out;

        case ConsoleParameterType::quest:
            return ruleset.quests.keys();

        case ConsoleParameterType::cityState:
            for (const auto& civ : gameInfo.civilizations) {
                if (civ && civ->isCityState) {
                    out.push_back(civ->civID);
                }
            }
            return out;

        case ConsoleParameterType::unitAction: {
            const auto& actions = logic::map::mapunit::actions::UnitActionTypeUtil::entries();
            out.reserve(actions.size());
            for (const auto actionType : actions) {
                if (actionType != logic::map::mapunit::actions::UnitActionType::TriggerUnique) {
                    out.push_back(
                        logic::map::mapunit::actions::UnitActionTypeUtil::name(actionType));
                }
            }
            return out;
        }
    }

    return out;
}

std::vector<CliInput> ConsoleParameterTypeUtil::getOptions(std::string_view nameValue,
                                                           DevConsolePopup& console) {
    const ConsoleParameterType type = safeValueOf(nameValue);
    if (console.gameInfo == nullptr) {
        return {};
    }
    const std::vector<std::string> rawOptions = getOptions(type, *console.gameInfo);
    const bool useQuoted = preferquoted(type);
    std::vector<CliInput> out;
    out.reserve(rawOptions.size());
    for (const std::string& raw : rawOptions) {
        if (useQuoted) {
            out.emplace_back(raw, CliInput::Method::Quoted);
        } else {
            out.emplace_back(raw);
        }
    }
    return out;
}

std::vector<CliInput> ConsoleParameterTypeUtil::multiOptions(std::string_view nameValue,
                                                             DevConsolePopup& console) {
    std::vector<CliInput> out;
    const std::vector<std::string> parts = gdx::str::split(nameValue, '|');
    for (const std::string& part : parts) {
        std::vector<CliInput> partOptions = getOptions(part, console);
        out.insert(out.end(),
                   std::make_move_iterator(partOptions.begin()),
                   std::make_move_iterator(partOptions.end()));
    }
    return out;
}

std::vector<std::string> ConsoleParameterTypeUtil::getTriggeredUniques(
    models::ruleset::unique::UniqueTarget target) {
    // Not canAcceptUniqueTarget, we want to separate civ/unit triggerables.
    std::vector<std::string> out;
    for (const models::ruleset::unique::UniqueType uniqueType :
         models::ruleset::unique::UniqueTypeUtil::entries()) {
        if (!models::ruleset::unique::UniqueTypeUtil::targetTypes(uniqueType).contains(target)) {
            continue;
        }
        const auto& deprecation =
            models::ruleset::unique::UniqueTypeUtil::getDeprecationAnnotation(uniqueType);
        if (deprecation.has_value() &&
            deprecation->level == models::ruleset::unique::DeprecationLevel::Error) {
            continue;
        }
        out.push_back(models::ruleset::unique::UniqueTypeUtil::text(uniqueType));
    }
    return out;
}

} // namespace unciv::ui::screens::devconsole
