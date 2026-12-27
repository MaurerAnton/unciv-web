#include "unciv/models/metadata/GameSetupInfo.hpp"

#include <mutex>
#include <utility>

#include "gdx/KotlinCompat.hpp"
#include "unciv/models/metadata/BaseRuleset.hpp"
#include "unciv/models/metadata/GameSettings.hpp"

namespace unciv::models::metadata {

namespace {

std::mutex& setupHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

GameSetupInfo::SettingsProvider& settingsProviderSlot() {
    static GameSetupInfo::SettingsProvider provider;
    return provider;
}

GameSetupInfo::MapParametersHooks& mapHooksSlot() {
    static GameSetupInfo::MapParametersHooks hooks;
    return hooks;
}

GameSetupInfo::MapParametersHooks currentMapHooks() {
    std::lock_guard<std::mutex> lock(setupHooksMutex());
    return mapHooksSlot();
}

} // namespace

nlohmann::json GameSetupInfo::defaultMapParametersJson() {
    nlohmann::json j = nlohmann::json::object();
    j["name"] = "";
    j["type"] = "Pangaea";
    j["shape"] = "Hexagonal";
    j["mapSize"] = nlohmann::json{
        {"radius", 20},
        {"width", 60},
        {"height", 40},
        {"name", "Medium"}
    };
    j["mapResources"] = "Default";
    j["mirroring"] = "None";
    j["noRuins"] = false;
    j["noNaturalWonders"] = false;
    j["worldWrap"] = false;
    j["strategicBalance"] = false;
    j["legendaryStart"] = false;
    j["mods"] = nlohmann::json::array();
    j["baseRuleset"] = fullName(BaseRuleset::Civ_V_GnK);
    j["createdWithVersion"] = "";
    j["seed"] = gdx::currentTimeMillis();
    j["tilesPerBiomeArea"] = 6;
    j["maxCoastExtension"] = 3;
    j["elevationExponent"] = 0.7f;
    j["temperatureintensity"] = 0.6f;
    j["vegetationRichness"] = 0.4f;
    j["rareFeaturesRichness"] = 0.05f;
    j["resourceRichness"] = 0.1f;
    j["waterThreshold"] = 0.0f;
    j["temperatureShift"] = 0.0f;
    return j;
}

GameSetupInfo::GameSetupInfo()
    : gameParameters(),
      mapParameters(nullptr),
      mapParametersJson(defaultMapParametersJson()),
      mapFile(std::nullopt) {
    auto hooks = currentMapHooks();
    if (hooks.createDefault) {
        mapParameters = hooks.createDefault();
        if (mapParameters && hooks.toJson) {
            mapParametersJson = hooks.toJson(*mapParameters);
        }
    }
}

GameSetupInfo::GameSetupInfo(GameParameters gameParams,
                             std::shared_ptr<logic::map::MapParameters> mapParams,
                             nlohmann::json mapParamsJson)
    : gameParameters(std::move(gameParams)),
      mapParameters(std::move(mapParams)),
      mapParametersJson(mapParamsJson.is_object() ? std::move(mapParamsJson)
                                                  : defaultMapParametersJson()),
      mapFile(std::nullopt) {
    auto hooks = currentMapHooks();
    if (!mapParameters && hooks.fromJson) {
        mapParameters = hooks.fromJson(mapParametersJson);
    } else if (mapParameters && hooks.toJson) {
        mapParametersJson = hooks.toJson(*mapParameters);
    }
}

GameSetupInfo::GameSetupInfo(const GameSetupInfo& setup)
    : gameParameters(setup.gameParameters.clone()),
      mapParameters(nullptr),
      mapParametersJson(setup.mapParametersJson),
      mapFile(std::nullopt) {
    auto hooks = currentMapHooks();
    if (setup.mapParameters) {
        if (hooks.clone) {
            mapParameters = hooks.clone(*setup.mapParameters);
        } else {
            mapParameters = setup.mapParameters;
        }
        if (mapParameters && hooks.toJson) {
            mapParametersJson = hooks.toJson(*mapParameters);
        }
    } else if (hooks.fromJson) {
        mapParameters = hooks.fromJson(mapParametersJson);
    }
}

GameSetupInfo& GameSetupInfo::operator=(const GameSetupInfo& setup) {
    if (this == &setup) {
        return *this;
    }
    GameSetupInfo copy(setup);
    *this = std::move(copy);
    return *this;
}

GameSetupInfo::GameSetupInfo(GameSetupInfo&&) noexcept = default;
GameSetupInfo& GameSetupInfo::operator=(GameSetupInfo&&) noexcept = default;
GameSetupInfo::~GameSetupInfo() = default;

void GameSetupInfo::reseedMapParameters() {
    auto hooks = currentMapHooks();
    if (mapParameters && hooks.reseed) {
        hooks.reseed(*mapParameters);
        if (hooks.toJson) {
            mapParametersJson = hooks.toJson(*mapParameters);
            return;
        }
    }
    if (!mapParametersJson.is_object()) {
        mapParametersJson = defaultMapParametersJson();
    }
    mapParametersJson["seed"] = gdx::currentTimeMillis();
}

GameSetupInfo GameSetupInfo::fromSettings(const GameSettings& settings,
                                          std::optional<std::string> defaultDifficulty) {
    if (!settings.lastGameSetup) {
        GameSetupInfo setup;
        if (defaultDifficulty.has_value()) {
            setup.gameParameters.difficulty = *defaultDifficulty;
        }
        // Mirrors:
        //   mapParameters.shape = MapShape.rectangular
        //   mapParameters.worldWrap = true
        //   gameParameters.espionageEnabled = true
        setup.mapParametersJson["shape"] = "Rectangular";
        setup.mapParametersJson["worldWrap"] = true;
        auto hooks = currentMapHooks();
        if (setup.mapParameters && hooks.configureInitialDefaults) {
            hooks.configureInitialDefaults(*setup.mapParameters, "Rectangular", true);
        } else if (hooks.fromJson) {
            setup.mapParameters = hooks.fromJson(setup.mapParametersJson);
        }
        setup.gameParameters.espionageEnabled = true;
        return setup;
    }

    GameSetupInfo cloned(*settings.lastGameSetup);
    cloned.reseedMapParameters();
    return cloned;
}

GameSetupInfo GameSetupInfo::fromSettings(std::optional<std::string> defaultDifficulty) {
    SettingsProvider provider;
    {
        std::lock_guard<std::mutex> lock(setupHooksMutex());
        provider = settingsProviderSlot();
    }
    if (provider) {
        if (const GameSettings* settings = provider()) {
            return fromSettings(*settings, std::move(defaultDifficulty));
        }
    }
    GameSettings fallbackSettings;
    return fromSettings(fallbackSettings, std::move(defaultDifficulty));
}

void GameSetupInfo::setSettingsProvider(SettingsProvider provider) {
    std::lock_guard<std::mutex> lock(setupHooksMutex());
    settingsProviderSlot() = std::move(provider);
}

void GameSetupInfo::setMapParametersHooks(MapParametersHooks hooks) {
    std::lock_guard<std::mutex> lock(setupHooksMutex());
    mapHooksSlot() = std::move(hooks);
}

bool GameSetupInfo::operator==(const GameSetupInfo& other) const {
    return gameParameters == other.gameParameters &&
           toJson().at("mapParameters") == other.toJson().at("mapParameters");
}

nlohmann::json GameSetupInfo::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    j["gameParameters"] = gameParameters.toJson();
    auto hooks = currentMapHooks();
    if (mapParameters && hooks.toJson) {
        j["mapParameters"] = hooks.toJson(*mapParameters);
    } else {
        j["mapParameters"] = mapParametersJson.is_object() ? mapParametersJson
                                                           : defaultMapParametersJson();
    }
    return j;
}

GameSetupInfo GameSetupInfo::fromJson(const nlohmann::json& j) {
    GameSetupInfo info;
    if (!j.is_object()) {
        return info;
    }
    if (j.contains("gameParameters") && j.at("gameParameters").is_object()) {
        info.gameParameters = GameParameters::fromJson(j.at("gameParameters"));
    }
    if (j.contains("mapParameters") && j.at("mapParameters").is_object()) {
        info.mapParametersJson = j.at("mapParameters");
        auto hooks = currentMapHooks();
        if (hooks.fromJson) {
            info.mapParameters = hooks.fromJson(info.mapParametersJson);
        }
    }
    return info;
}

void to_json(nlohmann::json& j, const GameSetupInfo& info) {
    j = info.toJson();
}

void from_json(const nlohmann::json& j, GameSetupInfo& info) {
    info = GameSetupInfo::fromJson(j);
}

} // namespace unciv::models::metadata
