#pragma once

#include "gdx/KotlinCompat.hpp"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>

namespace unciv {

/**
 * Global constant strings and numeric values shared across the Unciv engine and UI.
 *
 * Mirrors `com.unciv.Constants` 1:1.
 */
class Constants {
public:
    static constexpr const char* settler = "Settler";
    static constexpr const char* eraSpecificUnit = "Era Starting Unit";
    static constexpr const char* lowercaseAll = "all";
    static constexpr const char* uppercaseAll = "All";

    /** Set containing both `"All"` and `"all"` (mirrors `Constants.all = setOf(uppercaseAll, lowercaseAll)`). */
    static const gdx::OrderedSet<std::string> all;

    /** Initialization-order-safe accessor for the `"All"` / `"all"` set. */
    static const gdx::OrderedSet<std::string>& allSet();

    /** Returns true if [value] equals `"All"` or `"all"`. */
    static constexpr bool isAll(std::string_view value) noexcept {
        return value == uppercaseAll || value == lowercaseAll;
    }

    static constexpr int NO_ID = -1;

    static constexpr const char* english = "English";

    // Terrain
    static constexpr const char* impassable = "Impassable";
    static constexpr const char* ocean = "Ocean";

    /**
     * The "Coast" terrain.
     * Deprecated upstream by PR #15123 except for tests; prefer Terrain::isCoast.
     */
    static constexpr const char* coast = "Coast";

    /** The "Coastal" terrain filter. */
    static constexpr const char* coastal = "Coastal";

    /** Used as filter and the name of the pseudo-TerrainFeature defining river Stats. */
    static constexpr const char* river = "River";

    static constexpr const char* mountain = "Mountain";
    static constexpr const char* hill = "Hill";
    static constexpr const char* plains = "Plains";
    static constexpr const char* desert = "Desert";
    static constexpr const char* grassland = "Grassland";
    static constexpr const char* tundra = "Tundra";
    static constexpr const char* snow = "Snow";

    static constexpr const char* forest = "Forest";
    static constexpr const char* jungle = "Jungle";
    static constexpr const char* ice = "Ice";
    static constexpr std::array<const char*, 2> vegetation = {forest, jungle};

    /** Returns true if [value] matches an entry in [vegetation] (`Forest` or `Jungle`). */
    static constexpr bool isVegetation(std::string_view value) noexcept {
        return value == forest || value == jungle;
    }

    // Note the difference in case: not interchangeable.
    /** The "Fresh water" terrain unique. */
    static constexpr const char* freshWater = "Fresh water";
    /** The "Fresh Water" terrain filter. */
    static constexpr const char* freshWaterFilter = "Fresh Water";

    static constexpr const char* barbarianEncampment = "Barbarian encampment";
    static constexpr const char* cityCenter = "City center";
    static constexpr const char* allRoad = "All Road";

    // Treaties
    static constexpr const char* peaceTreaty = "Peace Treaty";
    static constexpr const char* researchAgreement = "Research Agreement";
    static constexpr const char* defensivePact = "Defensive Pact";

    // Agreements
    static constexpr const char* openBorders = "Open Borders";

    // Other trade items
    static constexpr const char* acceptEmbassy = "Accept Embassy";
    static constexpr const char* goldPerTurn = "Gold per turn";
    static constexpr const char* flatGold = "Gold";

    /** Used as origin in StatMap or ResourceSupplyList, or the toggle button in DiplomacyOverviewTab. */
    static constexpr const char* cityStates = "City-States";
    /** Used as origin in ResourceSupplyList. */
    static constexpr const char* tradable = "Tradable";

    static constexpr const char* random = "Random";
    static constexpr const char* unknownNationName = "???";
    static constexpr const char* unknownCityName = "???";

    static constexpr const char* fort = "Fort";

    static constexpr const char* futureTech = "Future Tech";
    // Easter egg name to avoid conflicts when players name their own religions.
    // This religion name should never be displayed.
    static constexpr const char* noReligionName = "The religion of TheLegend27";
    static constexpr const char* spyHideout = "Spy Hideout";

    static constexpr const char* neutralVictoryType = "Neutral";

    static constexpr const char* cancelImprovementOrder = "Cancel improvement order";
    static constexpr const char* tutorialPopupNamePrefix = "Tutorial: ";
    static constexpr const char* thisUnit = "This Unit";
    static constexpr const char* targetUnit = "Target Unit";

    static constexpr const char* OK = "OK";
    static constexpr const char* close = "Close";
    static constexpr const char* cancel = "Cancel";
    static constexpr const char* yes = "Yes";
    static constexpr const char* no = "No";
    static constexpr const char* loading = "Loading...";
    static constexpr const char* working = "Working...";

    static constexpr const char* barbarians = "Barbarians";
    static constexpr const char* spectator = "Spectator";
    static constexpr const char* humanPlayer = "Human player";
    static constexpr const char* aiPlayer = "AI player";

    static constexpr const char* embarked = "Embarked";
    static constexpr const char* wounded = "Wounded";
    static constexpr const char* fortified = "Fortified";

    static constexpr const char* remove = "Remove ";
    static constexpr const char* repair = "Repair";
    /** MapUnit::action value while automatically connecting a road. */
    static constexpr const char* connectRoadAction = "Connect road";

    static constexpr const char* uniqueOrDelimiter = "\" OR \"";

    /**
     * U+241F (Symbol for Unit Separator), UTF-8 encoded as 0xE2 0x90 0x9F.
     * Used to join texts and split them with a character virtually guaranteed
     * not to appear in normal text.
     */
    static constexpr const char* stringSplitCharacter = "\xE2\x90\x9F";
    static constexpr char32_t stringSplitCharacterCodePoint = 0x241FU;

    static constexpr const char* simulationCiv1 = "SimulationCiv1";
    static constexpr const char* simulationCiv2 = "SimulationCiv2";

    static constexpr const char* dropboxMultiplayerServer = "Dropbox";
    static constexpr const char* uncivXyzServer = "https://uncivserver.xyz";

    static constexpr const char* defaultTileset = "HexaRealm";
    /** Default for TileSetConfig::fallbackTileSet - keep synchronized with crosshatch, borders, and arrows. */
    static constexpr const char* defaultFallbackTileset = "FantasyHex";
    static constexpr const char* defaultUnitset = "AbsoluteUnits";
    static constexpr const char* defaultSkin = "Minimal";
    static constexpr const char* defaultFallbackSkin = "Minimal";

    /**
     * Determines whether a MapUnit's movement is exhausted (`currentMovement <= this`)
     * when a fuzzy comparison is needed to account for floating-point rounding errors.
     * Most checks compare directly to 0.
     */
    static constexpr float minimumMovementEpsilon = 0.05f;
    static constexpr float aiPreferInquisitorOverMissionaryPressureDifference = 3000.0f;

    static constexpr int defaultFontSize = 18;
    static constexpr int headingFontSize = 24;
    static constexpr int smallerHeadingFontSize = 20;

    /** URL to the root of the Unciv repository, including trailing slash. */
    static constexpr const char* uncivRepoURL = "https://github.com/yairm210/Unciv/";
    /** URL to the wiki, including trailing slash. */
    static constexpr const char* wikiURL = "https://yairm210.github.io/Unciv/";

    /**
     * LibGDX default half tap square size (from ActorGestureListener constructor):
     * distance the pointer can travel between tap events while still being treated
     * as the same tap, measured in stage units.
     */
    static constexpr float DEFAULT_HALF_TAP_SQUARE_SIZE = 20.0f;
};

} // namespace unciv
