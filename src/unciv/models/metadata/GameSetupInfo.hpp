#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>

#include <nlohmann/json.hpp>

#include "gdx/FilesAndNet.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/metadata/GameParameters.hpp"

namespace unciv::models::metadata {

// Mirrors com.unciv.models.metadata.GameSetupInfo.
class GameSetupInfo {
public:
    // Optional hooks allowing logic::map::MapParameters to integrate seamlessly once linked.
    struct MapParametersHooks {
        std::function<std::shared_ptr<logic::map::MapParameters>()> createDefault;
        std::function<std::shared_ptr<logic::map::MapParameters>(const logic::map::MapParameters&)> clone;
        std::function<void(logic::map::MapParameters&)> reseed;
        std::function<void(logic::map::MapParameters&, const std::string& shape, bool worldWrap)>
            configureInitialDefaults;
        std::function<nlohmann::json(const logic::map::MapParameters&)> toJson;
        std::function<std::shared_ptr<logic::map::MapParameters>(const nlohmann::json&)> fromJson;
    };

    using SettingsProvider = std::function<const GameSettings*()>;

    GameParameters gameParameters;

    // Forward-declared MapParameters handle (populated when logic::map hooks or callers provide it).
    std::shared_ptr<logic::map::MapParameters> mapParameters;

    // Standalone JSON representation of MapParameters preserving all map setup fields
    // even when logic::map::MapParameters is forward-declared only.
    nlohmann::json mapParametersJson;

    // Transient handle to custom map file; excluded from JSON serialization.
    std::optional<gdx::FileHandle> mapFile = std::nullopt;

    GameSetupInfo();
    explicit GameSetupInfo(GameParameters gameParams,
                           std::shared_ptr<logic::map::MapParameters> mapParams = nullptr,
                           nlohmann::json mapParamsJson = defaultMapParametersJson());

    // Cloning constructor mirroring Kotlin's `constructor(setup: GameSetupInfo)`:
    // deep-clones gameParameters and mapParameters, leaving transient mapFile unset.
    GameSetupInfo(const GameSetupInfo& setup);
    GameSetupInfo& operator=(const GameSetupInfo& setup);
    GameSetupInfo(GameSetupInfo&&) noexcept;
    GameSetupInfo& operator=(GameSetupInfo&&) noexcept;
    ~GameSetupInfo();

    // Mirrors Kotlin's `constructor(gameInfo: GameInfo)` for starting a new game from
    // a running one, cloning both gameParameters and tileMap.mapParameters (including seed).
    template <typename GameInfoT>
    static GameSetupInfo fromGameInfo(const GameInfoT& gameInfo) {
        GameSetupInfo info(gameInfo.gameParameters.clone());
        auto clonedMapParams = std::make_shared<std::decay_t<decltype(gameInfo.tileMap.mapParameters)>>(
            gameInfo.tileMap.mapParameters.clone());
        info.mapParameters = std::move(clonedMapParams);
        info.mapParametersJson = gameInfo.tileMap.mapParameters.toJson();
        return info;
    }

    // Reseeds mapParameters (both typed object via hook and mapParametersJson["seed"]).
    void reseedMapParameters();

    // Returns default MapParameters JSON mirroring MapParameters.kt field defaults.
    static nlohmann::json defaultMapParametersJson();

    // Mirrors `GameSetupInfo.fromSettings(defaultDifficulty)` using an explicit GameSettings object.
    static GameSetupInfo fromSettings(const GameSettings& settings,
                                      std::optional<std::string> defaultDifficulty = std::nullopt);

    // Mirrors `GameSetupInfo.fromSettings(defaultDifficulty)` using the registered global
    // GameSettings provider (or fresh default settings if none is registered).
    static GameSetupInfo fromSettings(std::optional<std::string> defaultDifficulty = std::nullopt);

    static void setSettingsProvider(SettingsProvider provider);
    static void setMapParametersHooks(MapParametersHooks hooks);

    GameSetupInfo clone() const { return GameSetupInfo(*this); }

    bool operator==(const GameSetupInfo& other) const;
    bool operator!=(const GameSetupInfo& other) const { return !(*this == other); }

    nlohmann::json toJson() const;
    static GameSetupInfo fromJson(const nlohmann::json& j);
};

void to_json(nlohmann::json& j, const GameSetupInfo& info);
void from_json(const nlohmann::json& j, GameSetupInfo& info);

} // namespace unciv::models::metadata
