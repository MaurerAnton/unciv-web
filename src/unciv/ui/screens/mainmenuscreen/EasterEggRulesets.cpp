#include "unciv/ui/screens/mainmenuscreen/EasterEggRulesets.hpp"

#include "unciv/Constants.hpp"
#include "unciv/logic/HolidayDates.hpp"
#include "unciv/models/ruleset/tile/TerrainType.hpp"
#include "unciv/ui/objectdescriptions/FormattedLineListBuilder.hpp"

#include <utility>
#include <vector>

namespace unciv::ui::screens::mainmenuscreen {

namespace {

using FormattedLineData = objectdescriptions::FormattedLineData;

nlohmann::json makeLine(std::string text) {
    return FormattedLineData(std::move(text)).toJson();
}

nlohmann::json makeLinkedLine(std::string text, std::string link) {
    return FormattedLineData(std::move(text), std::move(link)).toJson();
}

nlohmann::json makeStyledLine(std::string text, std::string color, int indent, int size) {
    FormattedLineData::Params params;
    params.text = std::move(text);
    params.color = std::move(color);
    params.indent = indent;
    params.size = size;
    return FormattedLineData(params).toJson();
}

} // namespace

void EasterEggRulesets::modifyForEasterEgg(logic::map::MapParameters& params) {
    switch (logic::HolidayDates::getMonth()) {
        case logic::Month::January:
            params.temperatureShift = -1.4f;
            break;
        case logic::Month::February:
            params.temperatureShift = -1.3f;
            break;
        case logic::Month::March:
            params.temperatureShift = 0.4f; // actually generates a lot of grassland
            break;
        case logic::Month::August:
            params.temperatureShift = -0.4f; // actually generates a lot more desert
            break;
        case logic::Month::November:
            params.temperatureShift = -0.7f;
            break;
        case logic::Month::December:
            params.temperatureShift = -1.3f;
            break;
        default:
            params.temperatureShift = 0.0f;
            break;
    }
    params.rareFeaturesRichness = 0.15f;
}

std::optional<models::ruleset::Ruleset> EasterEggRulesets::getTodayEasterEggRuleset() {
    const auto holiday = logic::HolidayDates::getHolidayByDate();
    if (!holiday.has_value()) {
        return std::nullopt;
    }
    switch (*holiday) {
        case logic::HolidayDates::Holidays::Easter:
            return easterRuleset();
        case logic::HolidayDates::Holidays::Samhain:
            return samhainRuleset();
        case logic::HolidayDates::Holidays::Xmas:
            return xmasRuleset();
        default:
            return std::nullopt;
    }
}

models::ruleset::Ruleset EasterEggRulesets::easterRuleset() {
    models::ruleset::Ruleset ruleset;
    ruleset.name = "Easter Eggs";
    addTerrain(ruleset.terrains, getWonderEgg());
    for (int index = 1; index <= 8; ++index) {
        addTerrain(ruleset.terrains, getNormalEgg(index));
    }
    return ruleset;
}

models::ruleset::Ruleset EasterEggRulesets::samhainRuleset() {
    models::ruleset::Ruleset ruleset;
    ruleset.name = "Samhain";
    addTerrain(ruleset.terrains, getWonderPumpkin());
    for (int index = 1; index <= 5; ++index) {
        addTerrain(ruleset.terrains, getCandy(index));
    }

    models::ruleset::tile::Terrain disabledGrassland;
    // disable for autumnal effect
    disabledGrassland.name = "Grassland";
    disabledGrassland.type = models::ruleset::tile::TerrainType::Land;
    disabledGrassland.uniques.push_back(
        "Occurs at temperature between [1.0] and [1.0] and humidity between [0.0] and [0.0]");
    addTerrain(ruleset.terrains, std::move(disabledGrassland));

    return ruleset;
}

models::ruleset::Ruleset EasterEggRulesets::xmasRuleset() {
    models::ruleset::Ruleset ruleset;
    ruleset.name = "X-Mas";
    addTerrain(ruleset.terrains, getWonderTree());
    for (int index = 1; index <= 7; ++index) {
        addTerrain(ruleset.terrains, getXmas(index));
    }
    return ruleset;
}

void EasterEggRulesets::addTerrain(
    gdx::OrderedMap<std::string, models::ruleset::tile::Terrain>& terrains,
    models::ruleset::tile::Terrain terrain) {
    const std::string key = terrain.name;
    terrains.put(key, std::move(terrain));
}

models::ruleset::tile::Terrain EasterEggRulesets::getWonder() {
    models::ruleset::tile::Terrain terrain;
    terrain.type = models::ruleset::tile::TerrainType::NaturalWonder;
    terrain.happiness = 42.0f;
    terrain.food = 9.0f;
    terrain.faith = 9.0f;
    terrain.occursOn.push_back("Grassland");
    terrain.occursOn.push_back("Plains");
    terrain.occursOn.push_back("Desert");
    terrain.uniques.push_back("Must be adjacent to [0] [Coast] tiles");
    terrain.turnsInto = std::string(Constants::mountain);
    terrain.impassable = true;
    terrain.unbuildable = true;
    terrain.weight = 999999;
    return terrain;
}

models::ruleset::tile::Terrain EasterEggRulesets::getRareFeature() {
    models::ruleset::tile::Terrain terrain;
    terrain.type = models::ruleset::tile::TerrainType::TerrainFeature;
    terrain.happiness = 2.0f;
    terrain.food = 1.0f;
    terrain.faith = 1.0f;
    terrain.occursOn.push_back("Grassland");
    terrain.occursOn.push_back("Plains");
    terrain.occursOn.push_back("Desert");
    terrain.occursOn.push_back("Tundra");
    terrain.occursOn.push_back("Snow");
    terrain.uniques.push_back("Rare feature");
    return terrain;
}

models::ruleset::tile::Terrain EasterEggRulesets::getWonderEgg() {
    models::ruleset::tile::Terrain terrain = getWonder();
    terrain.name = "Giant Easter Egg";
    terrain.civilopediaText = {
        makeLine("This monstrous Easter Egg could feed a whole country for a year!"),
        makeStyledLine("...Or certain first-world citizens for a week...", "#444", 2, 15),
        makeLinkedLine("[See also]: [Easter Egg]", "terrain/Easter Egg 1")
    };
    return terrain;
}

models::ruleset::tile::Terrain EasterEggRulesets::getNormalEgg(int index) {
    models::ruleset::tile::Terrain terrain = getRareFeature();
    terrain.name = "Easter Egg " + std::to_string(index);
    terrain.civilopediaText = {
        makeLine("This is an Easter Egg, just like those some families hide once a year to have other family members seek them, eat them and get caries."),
        makeLinkedLine("[See also]: [Giant Easter Egg]", "terrain/Giant Easter Egg")
    };
    return terrain;
}

models::ruleset::tile::Terrain EasterEggRulesets::getWonderPumpkin() {
    models::ruleset::tile::Terrain terrain = getWonder();
    terrain.name = "Giant Pumpkin";
    terrain.civilopediaText = {
        makeLine("Oh, a Halloween Pumpkin!"),
        makeStyledLine(
            "Actually, Halloween comes from Samhain, a Gaelic festival marking the beginning of winter.",
            "#444",
            2,
            15),
        makeLinkedLine("{See also}: {Candies}", "terrain/Halloween candy 1")
    };
    return terrain;
}

models::ruleset::tile::Terrain EasterEggRulesets::getCandy(int index) {
    models::ruleset::tile::Terrain terrain = getRareFeature();
    terrain.name = "Halloween candy " + std::to_string(index);
    terrain.civilopediaText = {
        makeLine("This is some candy, ritually extorted from innocent seniors by Trick-or-Treaters."),
        makeLinkedLine("{See also}: {Giant Pumpkin}", "terrain/Giant Pumpkin")
    };
    return terrain;
}

models::ruleset::tile::Terrain EasterEggRulesets::getWonderTree() {
    models::ruleset::tile::Terrain terrain = getWonder();
    terrain.name = "Xmas Tree";
    terrain.occursOn.push_back("Tundra");
    terrain.occursOn.push_back("Snow");
    terrain.uniques.push_back(
        "Occurs on latitudes from [0] to [70] percent of distance equator to pole");
    terrain.uniques.push_back("Neighboring tiles will convert to [Snow]");
    terrain.civilopediaText = {
        makeLine("The traditions demand cutting down trees like this to mount them in a home."),
        makeStyledLine(
            "For for the whole family! And the cat! And the fire brigade!.",
            "#444",
            2,
            15),
        makeLinkedLine("{See also}: {Xmas decorations}", "terrain/Xmas decoration 1")
    };
    return terrain;
}

models::ruleset::tile::Terrain EasterEggRulesets::getXmas(int index) {
    models::ruleset::tile::Terrain terrain = getRareFeature();
    terrain.name = "Xmas decoration " + std::to_string(index);
    terrain.civilopediaText = {
        makeLine("On a certain holiday of culturally varying names, capitalism runs rampant. Some of the more harmless symptoms look like this."),
        makeLinkedLine("{See also}: {Xmas Tree}", "terrain/Xmas Tree")
    };
    return terrain;
}

void modifyForEasterEgg(logic::map::MapParameters& params) {
    EasterEggRulesets::modifyForEasterEgg(params);
}

} // namespace unciv::ui::screens::mainmenuscreen
