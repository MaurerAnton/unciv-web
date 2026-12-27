#pragma once

#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace unciv::models {

/**
 * Each value represents an event that can display a Tutorial popup.
 * Mirrors com.unciv.models.TutorialTrigger.
 */
enum class TutorialTrigger {
    Introduction,
    NewGame,
    SlowStart,
    CultureAndPolicies,
    Happiness,
    Unhappiness,
    GoldenAge,
    RoadsAndRailroads,
    VictoryTypes,
    EnemyCity,
    LuxuryResource,
    StrategicResource,
    EnemyCityNeedsConqueringWithMeleeUnit,
    AfterConquering,
    BarbarianEncountered,
    OtherCivEncountered,
    InjuredUnits,
    Workers,
    Embarking,
    IdleUnits,
    ContactMe,
    Pillaging,
    Experience,
    Combat,
    ResearchAgreements,
    CityStates,
    NaturalWonders,
    CityExpansion,
    GreatPeople,
    RemovingTerrainFeatures,
    Keyboard,
    WorldScreen,
    Faith,
    Religion,
    Religion_inside_cities,
    SpreadingReligion,
    Inquisitors,
    MayanCalendar,
    WeLoveTheKingDay,
    CityTileBlockade,
    CityBlockade
};

/** Returns the tutorial key string associated with this trigger (TutorialTrigger.value). */
std::string_view tutorialTriggerValue(TutorialTrigger trigger);

/** Returns the Kotlin enum constant name (TutorialTrigger.name). */
std::string_view tutorialTriggerName(TutorialTrigger trigger);

/** Returns whether this tutorial appears in the Civilopedia (!value.startsWith("_")). */
bool tutorialTriggerIsCivilopedia(TutorialTrigger trigger);

/** Returns all TutorialTrigger values in declaration order. */
const std::vector<TutorialTrigger>& allTutorialTriggers();

/** Looks up a TutorialTrigger by its Kotlin enum constant name. */
std::optional<TutorialTrigger> tutorialTriggerFromName(std::string_view name);

/** Looks up a TutorialTrigger by its value string. */
std::optional<TutorialTrigger> tutorialTriggerFromValue(std::string_view value);

/** Looks up a TutorialTrigger by enum name, throwing std::invalid_argument if not found. */
TutorialTrigger tutorialTriggerValueOf(std::string_view name);

/** Returns the string representation (enum name) of the trigger. */
std::string toString(TutorialTrigger trigger);

nlohmann::json toJson(TutorialTrigger trigger);
std::optional<TutorialTrigger> tutorialTriggerFromJson(const nlohmann::json& j);

void to_json(nlohmann::json& j, TutorialTrigger trigger);
void from_json(const nlohmann::json& j, TutorialTrigger& trigger);

} // namespace unciv::models
