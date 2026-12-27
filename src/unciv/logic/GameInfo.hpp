#pragma once

#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <nlohmann/json.hpp>

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/Versioning.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/models/InternationalProject.hpp"
#include "unciv/models/Religion.hpp"
#include "unciv/models/metadata/GameParameters.hpp"
#include "unciv/models/ruleset/GlobalUniques.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/Speed.hpp"
#include "unciv/models/ruleset/nation/Difficulty.hpp"

namespace unciv::ui::screens::worldscreen::status {
class NextTurnProgress;
} // namespace unciv::ui::screens::worldscreen::status

namespace unciv::logic {

class GameInfoPreview;

/**
 * Marker interface indicating a class is part of `GameInfo` save-file serialization.
 *
 * Mirrors `com.unciv.logic.IsPartOfGameInfoSerialization`.
 */
struct IsPartOfGameInfoSerialization {
    virtual ~IsPartOfGameInfoSerialization() = default;
};

/**
 * Victory outcome persisted inside `GameInfo::victoryData`.
 *
 * Mirrors `com.unciv.logic.VictoryData` 1:1.
 */
class VictoryData : public IsPartOfGameInfoSerialization {
public:
    static constexpr bool isPartOfGameInfoSerialization = true;

    std::string winningCiv;
    std::string victoryType;
    int victoryTurn = 0;

    /** Transient resolved reference to the winning civilization. */
    civilization::Civilization* winningCivObject = nullptr;

    VictoryData() = default;
    VictoryData(std::string winningCivId, std::string victoryTypeName, int victoryTurnValue)
        : winningCiv(std::move(winningCivId)),
          victoryType(std::move(victoryTypeName)),
          victoryTurn(victoryTurnValue) {}
    VictoryData(civilization::Civilization& winningCivRef,
                std::string victoryTypeName,
                int victoryTurnValue)
        : winningCiv(winningCivRef.civID),
          victoryType(std::move(victoryTypeName)),
          victoryTurn(victoryTurnValue),
          winningCivObject(&winningCivRef) {}

    VictoryData copy() const { return VictoryData(winningCiv, victoryType, victoryTurn); }
    VictoryData clone() const { return copy(); }

    bool operator==(const VictoryData& other) const noexcept {
        return winningCiv == other.winningCiv && victoryType == other.victoryType &&
               victoryTurn == other.victoryTurn;
    }
    bool operator!=(const VictoryData& other) const noexcept { return !(*this == other); }

    nlohmann::json toJson() const;
    static VictoryData fromJson(const nlohmann::json& j);
};

void to_json(nlohmann::json& j, const VictoryData& data);
void from_json(const nlohmann::json& j, VictoryData& data);

/**
 * The virtual world the players play in: holds civilizations, map, ruleset,
 * religions, international projects, victory state, and turn loop.
 *
 * Mirrors `com.unciv.logic.GameInfo` 1:1.
 */
class GameInfo : public IsPartOfGameInfoSerialization,
                 public HasGameInfoSerializationVersion {
public:
    static constexpr bool isPartOfGameInfoSerialization = true;

    /**
     * Runtime hooks decoupling `GameInfo` from not-yet-translated modules
     * (`BarbarianManager`, `UncivGame`/`WorldScreen`/`AutoPlay`/`MusicController`,
     * `Timers`, locale collator, and multiplayer settings).
     */
    struct RuntimeHooks {
        /** Mirrors `Timers.timeThis(spanName, body)`. */
        std::function<void(std::string_view spanName, const std::function<void()>& body)> timeThis;

        /** Mirrors `UncivGame.Current.settings.multiplayer.getUserId()`. */
        std::function<std::string()> getMultiplayerUserId;

        /** Mirrors `GUI.getSettings().getCollatorFromLocale().compare(a, b)`. */
        std::function<int(std::string_view a, std::string_view b)> localeCompare;

        /** Mirrors `UncivGame.Current.worldScreen?.autoPlay?.isAutoPlaying() == true`. */
        std::function<bool()> isAutoPlaying;

        /** Mirrors `UncivGame.Current.worldScreen?.autoPlay?.stopAutoPlay()`. */
        std::function<void()> stopAutoPlay;

        /**
         * Mirrors:
         * `if (Gdx.app != null) UncivGame.Current.musicController.chooseTrack(
         *      civName, MusicMood.peaceOrWar(isAtWar), MusicTrackChooserFlags.setNextTurn)`
         */
        std::function<void(const std::string& civName, bool isAtWar)> chooseNextTurnMusicTrack;

        // --- BarbarianManager integration hooks ---

        /** Creates a fresh `BarbarianManager` instance. */
        std::function<std::shared_ptr<void>()> createBarbarians;

        /** Clones an existing `BarbarianManager` instance. */
        std::function<std::shared_ptr<void>(const std::shared_ptr<void>&)> cloneBarbarians;

        /** Calls `barbarians.setTransients(gameInfo)`. */
        std::function<void(const std::shared_ptr<void>&, GameInfo&)> setBarbariansTransients;

        /** Serializes `BarbarianManager` to JSON. */
        std::function<nlohmann::json(const std::shared_ptr<void>&)> barbariansToJson;

        /** Deserializes `BarbarianManager` from JSON. */
        std::function<std::shared_ptr<void>(const nlohmann::json&)> barbariansFromJson;
    };

    // --- Serialized fields ---

    CompatibilityVersion version = CompatibilityVersion::firstWithout();

    std::vector<std::shared_ptr<civilization::Civilization>> civilizations;

    /**
     * Opaque handle to `BarbarianManager` (when registered via `RuntimeHooks`) plus lossless
     * JSON backing storage (`barbariansJson`) so saves round-trip faithfully before and after
     * `BarbarianManager` registration.
     */
    std::shared_ptr<void> barbarians;
    nlohmann::json barbariansJson = nlohmann::json::object();

    gdx::OrderedMap<std::string, models::Religion> religions;
    gdx::OrderedMap<std::string, models::InternationalProject> internationalProjects;

    std::string difficulty = "Chieftain";
    map::TileMap tileMap;
    models::metadata::GameParameters gameParameters;
    int turns = 0;
    bool oneMoreTurnMode = false;
    std::string currentPlayer;
    std::int64_t currentTurnStartTime = 0;
    std::string gameId;
    std::string checksum;

    std::optional<VictoryData> victoryData = std::nullopt;

    /** Maps a voter civID to the voted-for civID (`std::nullopt` means abstained). */
    gdx::OrderedMap<std::string, std::optional<std::string>> diplomaticVictoryVotesCast;

    /** True once the results of the current diplomatic vote have been processed. */
    bool diplomaticVictoryVotesProcessed = false;

    /** Turn when tile replay history recording started (-1 = legacy save, 0 = new game). */
    int historyStartTurn = -1;

    /** Custom save/load location remembered across save/load attempts. */
    std::optional<std::string> customSaveLocation = std::nullopt;

    /** List of unit names already assigned from `UnitNameGroups.json`. */
    std::vector<std::string> unitNamesTaken;

    // --- Transient fields ---

    models::ruleset::Speed speed;
    civilization::Civilization* currentPlayerCiv = nullptr;

    /** Online multiplayer cache freshness flag. */
    bool isUpToDate = false;

    models::ruleset::Ruleset ruleset;

    /** Simulation settings. */
    int simulateMaxTurns = 1000;
    bool simulateUntilWin = false;

    gdx::OrderedSet<std::string> spaceResources;

    // --- Constructors & special members ---

    GameInfo();
    GameInfo(const GameInfo& other);
    GameInfo& operator=(const GameInfo& other);
    GameInfo(GameInfo&& other) noexcept;
    GameInfo& operator=(GameInfo&& other) noexcept;
    ~GameInfo() override = default;

    // --- HasGameInfoSerializationVersion ---

    const CompatibilityVersion& getVersion() const override { return version; }

    // --- Settings unavailability cache & international projects ---

    bool isUnavailableBySettingsCached(const models::ruleset::unique::IHasUniques& obj) const;

    models::InternationalProject* getInternationalProject(
        const std::optional<std::string>& name);
    const models::InternationalProject* getInternationalProject(
        const std::optional<std::string>& name) const;
    models::InternationalProject* getInternationalProject(std::string_view name);
    const models::InternationalProject* getInternationalProject(std::string_view name) const;

    models::InternationalProject& getOrCreateInternationalProject(const std::string& name);
    void initializeInternationalProjects();

    // --- Clone & unit IDs ---

    GameInfo clone() const;
    std::shared_ptr<GameInfo> cloneShared() const;

    /** Thread-safe monotonic unit ID generator. */
    int getNextUnitId();

    /** Only for `BackwardCompatibility::ensureUnitIds`. */
    void ensureLastUnitId();

    int getLastUnitId() const;
    void setLastUnitId(int value);

    // --- Civilization lookup & view queries ---

    civilization::Civilization& getPlayerToViewAs();

    const gdx::OrderedMap<std::string, civilization::Civilization*>& getCivMap() const;
    const gdx::OrderedMap<std::string, civilization::Civilization*>& civMap() const {
        return getCivMap();
    }

    void clearCivilizations();
    void updateCivMap() const;

    /** Convenience view returning non-owning `Civilization*` pointers. */
    std::vector<civilization::Civilization*> getCivilizationPointers() const;

    civilization::Civilization& getCivilization(const std::string& civID);
    const civilization::Civilization& getCivilization(const std::string& civID) const;

    civilization::Civilization* getCivilizationOrNull(const std::string& civID);
    const civilization::Civilization* getCivilizationOrNull(const std::string& civID) const;

    civilization::Civilization& getCurrentPlayerCivilization();
    const civilization::Civilization& getCurrentPlayerCivilization() const;

    std::vector<civilization::CivilizationInfoPreview> getCivilizationsAsPreviews() const;

    civilization::Civilization& getBarbarianCivilization();
    const civilization::Civilization& getBarbarianCivilization() const;

    const models::ruleset::nation::Difficulty& getDifficulty() const;
    const models::ruleset::GlobalUniques& getGlobalUniques() const noexcept {
        return combinedGlobalUniques_;
    }

    std::vector<city::City*> getCities() const;
    std::vector<civilization::Civilization*> getAliveCityStates() const;
    std::vector<civilization::Civilization*> getAliveMajorCivs() const;

    std::vector<civilization::Civilization*> getCivsSorted(
        bool includeCityStates = true,
        bool includeDefeated = false,
        const civilization::Civilization* civToSortFirst = nullptr,
        const std::function<bool(const civilization::Civilization&)>& additionalFilter = {}) const;

    civilization::Civilization& getSpectator(const std::string& playerId);

    bool isReligionEnabled() const;
    bool isEspionageEnabled() const noexcept { return gameParameters.espionageEnabled; }

    int getYear(int turnOffset = 0) const;

    /** Calculates SHA-1 Base64 checksum over serialized JSON (with `checksum` cleared). */
    std::string calculateChecksum();

    // --- State-changing functions ---

    bool isSimulation() const noexcept;

    void nextTurn(ui::screens::worldscreen::status::NextTurnProgress* progressBar = nullptr,
                  bool shouldGainTime = false);

    void processDiplomaticVictory();
    bool checkForVictory();

    bool notifyExploredResources(
        civilization::Civilization& civInfo,
        const std::string& resourceName,
        int maxDistance = std::numeric_limits<int>::max(),
        const std::function<bool(const map::tile::Tile&)>& filter = {});

    bool notifyExploredResources(
        civilization::Civilization& civInfo,
        const models::ruleset::tile::TileResource& resource,
        int maxDistance = std::numeric_limits<int>::max(),
        const std::function<bool(const map::tile::Tile&)>& filter = {});

    std::optional<civilization::Notification> getExploredResourcesNotification(
        const civilization::Civilization& civ,
        const std::string& resourceName,
        int maxDistance = std::numeric_limits<int>::max(),
        const std::function<bool(const map::tile::Tile&)>& filter = {}) const;

    std::optional<civilization::Notification> getExploredResourcesNotification(
        const civilization::Civilization& civ,
        const models::ruleset::tile::TileResource* resource,
        int maxDistance = std::numeric_limits<int>::max(),
        const std::function<bool(const map::tile::Tile&)>& filter = {}) const;

    void setTransients();
    void setGlobalTransients();

    GameInfoPreview asPreview() const;

    /** Utility matching `Github.repoNameToFolderName(onlyOuterBlanks)`. */
    static std::string repoNameToFolderName(std::string_view repoName,
                                            bool onlyOuterBlanks = false);

    // --- Serialization ---

    nlohmann::json toJson() const;
    void loadFromJson(const nlohmann::json& j);
    static GameInfo fromJson(const nlohmann::json& j);
    static std::shared_ptr<GameInfo> fromJsonShared(const nlohmann::json& j);

    // --- RuntimeHooks ---

    /**
     * Registers all cross-module `Civilization` and `GameInfo` runtime hooks across
     * the entire Unciv engine (idempotent, guarded by `std::call_once`).
     */
    static void registerRuntimeHooks();
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    civilization::Civilization& createTemporarySpectatorCiv(const std::string& playerId);
    int getEquivalentTurn() const;
    void recordRankingStats();
    void updateMinutesBeforeForceResign(civilization::Civilization& player, bool shouldGainTime);
    void notifyOfCloseEnemyUnits(civilization::Civilization& thisPlayer);
    void addEnemyUnitNotification(civilization::Civilization& thisPlayer,
                                  const std::vector<map::tile::Tile*>& tiles,
                                  const std::string& inOrNear);
    void addBombardNotification(civilization::Civilization& thisPlayer,
                                const std::vector<city::City*>& cities);
    void updateCivilizationState();
    void convertOldSavesToNewSaves();

    mutable std::mutex unitIdMutex_;
    int lastUnitId_ = 0;

    const models::ruleset::nation::Difficulty* difficultyObject_ = nullptr;
    models::ruleset::GlobalUniques combinedGlobalUniques_;

    mutable std::mutex settingsUnavailabilityMutex_;
    mutable std::unordered_map<const models::ruleset::unique::IHasUniques*, bool>
        settingsUnavailability_;

    mutable gdx::OrderedMap<std::string, civilization::Civilization*> civMap_;
};

void to_json(nlohmann::json& j, const GameInfo& info);
void from_json(const nlohmann::json& j, GameInfo& info);

/**
 * Reduced variant of GameInfo used for load preview and multiplayer saves.
 *
 * Mirrors `com.unciv.logic.GameInfoPreview` 1:1.
 */
class GameInfoPreview {
public:
    static constexpr bool isPartOfGameInfoSerialization = true;

    std::vector<civilization::CivilizationInfoPreview> civilizations;
    std::string difficulty = "Chieftain";
    models::metadata::GameParameters gameParameters;
    int turns = 0;
    std::string gameId;
    std::string currentPlayer;
    std::int64_t currentTurnStartTime = 0;

    GameInfoPreview();
    explicit GameInfoPreview(const GameInfo& gameInfo);

    civilization::CivilizationInfoPreview& getCivilization(const std::string& civID);
    const civilization::CivilizationInfoPreview& getCivilization(const std::string& civID) const;

    civilization::CivilizationInfoPreview& getCurrentPlayerCiv() {
        return getCivilization(currentPlayer);
    }
    const civilization::CivilizationInfoPreview& getCurrentPlayerCiv() const {
        return getCivilization(currentPlayer);
    }

    civilization::CivilizationInfoPreview* getPlayerCiv(const std::string& playerId);
    const civilization::CivilizationInfoPreview* getPlayerCiv(const std::string& playerId) const;

    static std::string randomGameId();

    GameInfoPreview clone() const { return *this; }

    bool operator==(const GameInfoPreview& other) const = default;
    bool operator!=(const GameInfoPreview& other) const = default;

    nlohmann::json toJson() const;
    static GameInfoPreview fromJson(const nlohmann::json& j);
};

void to_json(nlohmann::json& j, const GameInfoPreview& preview);
void from_json(const nlohmann::json& j, GameInfoPreview& preview);

} // namespace unciv::logic
