#include "unciv/models/TutorialTrigger.hpp"

#include <stdexcept>

namespace unciv::models {

std::string_view tutorialTriggerValue(TutorialTrigger trigger) {
    switch (trigger) {
        case TutorialTrigger::Introduction: return "Introduction";
        case TutorialTrigger::NewGame: return "New_Game";
        case TutorialTrigger::SlowStart: return "_Slow_Start";
        case TutorialTrigger::CultureAndPolicies: return "Culture_and_Policies";
        case TutorialTrigger::Happiness: return "Happiness";
        case TutorialTrigger::Unhappiness: return "Unhappiness";
        case TutorialTrigger::GoldenAge: return "Golden_Age";
        case TutorialTrigger::RoadsAndRailroads: return "Roads_and_Railroads";
        case TutorialTrigger::VictoryTypes: return "Victory_Types";
        case TutorialTrigger::EnemyCity: return "Enemy_City";
        case TutorialTrigger::LuxuryResource: return "Luxury_Resource";
        case TutorialTrigger::StrategicResource: return "Strategic_Resource";
        case TutorialTrigger::EnemyCityNeedsConqueringWithMeleeUnit:
            return "_EnemyCityNeedsConqueringWithMeleeUnit";
        case TutorialTrigger::AfterConquering: return "After_Conquering";
        case TutorialTrigger::BarbarianEncountered: return "_BarbarianEncountered";
        case TutorialTrigger::OtherCivEncountered: return "_OtherCivEncountered";
        case TutorialTrigger::InjuredUnits: return "Injured_Units";
        case TutorialTrigger::Workers: return "Workers";
        case TutorialTrigger::Embarking: return "Embarking";
        case TutorialTrigger::IdleUnits: return "Idle_Units";
        case TutorialTrigger::ContactMe: return "Contact_Me";
        case TutorialTrigger::Pillaging: return "Pillaging";
        case TutorialTrigger::Experience: return "Experience";
        case TutorialTrigger::Combat: return "Combat";
        case TutorialTrigger::ResearchAgreements: return "Research_Agreements";
        case TutorialTrigger::CityStates: return "City-States";
        case TutorialTrigger::NaturalWonders: return "Natural_Wonders";
        case TutorialTrigger::CityExpansion: return "City_Expansion";
        case TutorialTrigger::GreatPeople: return "Great_People";
        case TutorialTrigger::RemovingTerrainFeatures: return "Removing_Terrain_Features";
        case TutorialTrigger::Keyboard: return "Keyboard";
        case TutorialTrigger::WorldScreen: return "World_Screen";
        case TutorialTrigger::Faith: return "Faith";
        case TutorialTrigger::Religion: return "Religion";
        case TutorialTrigger::Religion_inside_cities: return "Religion_inside_cities";
        case TutorialTrigger::SpreadingReligion: return "Spreading_Religion";
        case TutorialTrigger::Inquisitors: return "Inquisitors";
        case TutorialTrigger::MayanCalendar: return "Maya_Long_Count_calendar_cycle";
        case TutorialTrigger::WeLoveTheKingDay: return "We_Love_The_King_Day";
        case TutorialTrigger::CityTileBlockade: return "City_Tile_Blockade";
        case TutorialTrigger::CityBlockade: return "City_Blockade";
    }
    return "";
}

std::string_view tutorialTriggerName(TutorialTrigger trigger) {
    switch (trigger) {
        case TutorialTrigger::Introduction: return "Introduction";
        case TutorialTrigger::NewGame: return "NewGame";
        case TutorialTrigger::SlowStart: return "SlowStart";
        case TutorialTrigger::CultureAndPolicies: return "CultureAndPolicies";
        case TutorialTrigger::Happiness: return "Happiness";
        case TutorialTrigger::Unhappiness: return "Unhappiness";
        case TutorialTrigger::GoldenAge: return "GoldenAge";
        case TutorialTrigger::RoadsAndRailroads: return "RoadsAndRailroads";
        case TutorialTrigger::VictoryTypes: return "VictoryTypes";
        case TutorialTrigger::EnemyCity: return "EnemyCity";
        case TutorialTrigger::LuxuryResource: return "LuxuryResource";
        case TutorialTrigger::StrategicResource: return "StrategicResource";
        case TutorialTrigger::EnemyCityNeedsConqueringWithMeleeUnit:
            return "EnemyCityNeedsConqueringWithMeleeUnit";
        case TutorialTrigger::AfterConquering: return "AfterConquering";
        case TutorialTrigger::BarbarianEncountered: return "BarbarianEncountered";
        case TutorialTrigger::OtherCivEncountered: return "OtherCivEncountered";
        case TutorialTrigger::InjuredUnits: return "InjuredUnits";
        case TutorialTrigger::Workers: return "Workers";
        case TutorialTrigger::Embarking: return "Embarking";
        case TutorialTrigger::IdleUnits: return "IdleUnits";
        case TutorialTrigger::ContactMe: return "ContactMe";
        case TutorialTrigger::Pillaging: return "Pillaging";
        case TutorialTrigger::Experience: return "Experience";
        case TutorialTrigger::Combat: return "Combat";
        case TutorialTrigger::ResearchAgreements: return "ResearchAgreements";
        case TutorialTrigger::CityStates: return "CityStates";
        case TutorialTrigger::NaturalWonders: return "NaturalWonders";
        case TutorialTrigger::CityExpansion: return "CityExpansion";
        case TutorialTrigger::GreatPeople: return "GreatPeople";
        case TutorialTrigger::RemovingTerrainFeatures: return "RemovingTerrainFeatures";
        case TutorialTrigger::Keyboard: return "Keyboard";
        case TutorialTrigger::WorldScreen: return "WorldScreen";
        case TutorialTrigger::Faith: return "Faith";
        case TutorialTrigger::Religion: return "Religion";
        case TutorialTrigger::Religion_inside_cities: return "Religion_inside_cities";
        case TutorialTrigger::SpreadingReligion: return "SpreadingReligion";
        case TutorialTrigger::Inquisitors: return "Inquisitors";
        case TutorialTrigger::MayanCalendar: return "MayanCalendar";
        case TutorialTrigger::WeLoveTheKingDay: return "WeLoveTheKingDay";
        case TutorialTrigger::CityTileBlockade: return "CityTileBlockade";
        case TutorialTrigger::CityBlockade: return "CityBlockade";
    }
    return "";
}

bool tutorialTriggerIsCivilopedia(TutorialTrigger trigger) {
    const std::string_view val = tutorialTriggerValue(trigger);
    return val.empty() || val.front() != '_';
}

const std::vector<TutorialTrigger>& allTutorialTriggers() {
    static const std::vector<TutorialTrigger> kAll = {
        TutorialTrigger::Introduction,
        TutorialTrigger::NewGame,
        TutorialTrigger::SlowStart,
        TutorialTrigger::CultureAndPolicies,
        TutorialTrigger::Happiness,
        TutorialTrigger::Unhappiness,
        TutorialTrigger::GoldenAge,
        TutorialTrigger::RoadsAndRailroads,
        TutorialTrigger::VictoryTypes,
        TutorialTrigger::EnemyCity,
        TutorialTrigger::LuxuryResource,
        TutorialTrigger::StrategicResource,
        TutorialTrigger::EnemyCityNeedsConqueringWithMeleeUnit,
        TutorialTrigger::AfterConquering,
        TutorialTrigger::BarbarianEncountered,
        TutorialTrigger::OtherCivEncountered,
        TutorialTrigger::InjuredUnits,
        TutorialTrigger::Workers,
        TutorialTrigger::Embarking,
        TutorialTrigger::IdleUnits,
        TutorialTrigger::ContactMe,
        TutorialTrigger::Pillaging,
        TutorialTrigger::Experience,
        TutorialTrigger::Combat,
        TutorialTrigger::ResearchAgreements,
        TutorialTrigger::CityStates,
        TutorialTrigger::NaturalWonders,
        TutorialTrigger::CityExpansion,
        TutorialTrigger::GreatPeople,
        TutorialTrigger::RemovingTerrainFeatures,
        TutorialTrigger::Keyboard,
        TutorialTrigger::WorldScreen,
        TutorialTrigger::Faith,
        TutorialTrigger::Religion,
        TutorialTrigger::Religion_inside_cities,
        TutorialTrigger::SpreadingReligion,
        TutorialTrigger::Inquisitors,
        TutorialTrigger::MayanCalendar,
        TutorialTrigger::WeLoveTheKingDay,
        TutorialTrigger::CityTileBlockade,
        TutorialTrigger::CityBlockade
    };
    return kAll;
}

std::optional<TutorialTrigger> tutorialTriggerFromName(std::string_view name) {
    for (TutorialTrigger trigger : allTutorialTriggers()) {
        if (tutorialTriggerName(trigger) == name) {
            return trigger;
        }
    }
    return std::nullopt;
}

std::optional<TutorialTrigger> tutorialTriggerFromValue(std::string_view value) {
    for (TutorialTrigger trigger : allTutorialTriggers()) {
        if (tutorialTriggerValue(trigger) == value) {
            return trigger;
        }
    }
    return std::nullopt;
}

TutorialTrigger tutorialTriggerValueOf(std::string_view name) {
    if (auto found = tutorialTriggerFromName(name)) {
        return *found;
    }
    throw std::invalid_argument("Unknown TutorialTrigger: " + std::string(name));
}

std::string toString(TutorialTrigger trigger) {
    return std::string(tutorialTriggerName(trigger));
}

nlohmann::json toJson(TutorialTrigger trigger) {
    return nlohmann::json(std::string(tutorialTriggerName(trigger)));
}

std::optional<TutorialTrigger> tutorialTriggerFromJson(const nlohmann::json& j) {
    if (!j.is_string()) return std::nullopt;
    const std::string s = j.get<std::string>();
    if (auto byName = tutorialTriggerFromName(s)) {
        return byName;
    }
    return tutorialTriggerFromValue(s);
}

void to_json(nlohmann::json& j, TutorialTrigger trigger) {
    j = toJson(trigger);
}

void from_json(const nlohmann::json& j, TutorialTrigger& trigger) {
    if (auto parsed = tutorialTriggerFromJson(j)) {
        trigger = *parsed;
        return;
    }
    throw std::invalid_argument("Invalid JSON for TutorialTrigger");
}

} // namespace unciv::models
