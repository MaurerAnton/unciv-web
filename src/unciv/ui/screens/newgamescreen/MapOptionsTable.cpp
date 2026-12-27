#include "unciv/ui/screens/newgamescreen/MapOptionsTable.hpp"

#include "unciv/UncivGame.hpp"
#include "unciv/logic/files/UncivFiles.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"

#include <algorithm>
#include <mutex>
#include <utility>
#include <vector>

namespace unciv::ui::screens::newgamescreen {

namespace {

std::mutex& mapOptionsHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

MapOptionsTable::RuntimeHooks& mapOptionsHooksSlot() {
    static MapOptionsTable::RuntimeHooks hooks;
    return hooks;
}

MapOptionsTable::RuntimeHooks currentMapOptionsHooks() {
    std::lock_guard<std::mutex> lock(mapOptionsHooksMutex());
    return mapOptionsHooksSlot();
}

const models::skins::SkinStrings& resolveSkinStrings(const MapOptionsTable::RuntimeHooks& hooks) {
    if (hooks.getSkinStrings) {
        if (const auto* ss = hooks.getSkinStrings()) {
            return *ss;
        }
    }
    const auto extHooks = components::extensions::getScene2dExtensionsHooks();
    if (extHooks.getSkinStrings) {
        if (const auto* ss = extHooks.getSkinStrings()) {
            return *ss;
        }
    }
    static const models::skins::SkinStrings fallback;
    return fallback;
}

bool checkHasScenarioFiles(const NewGameScreen* screen,
                           const MapOptionsTable::RuntimeHooks& hooks) {
    if (screen != nullptr && hooks.hasScenarioFiles) {
        return hooks.hasScenarioFiles(*screen);
    }
    if (UncivGame::isCurrentInitialized() && UncivGame::current().files) {
        return !UncivGame::current().files->getScenarioFiles().empty();
    }
    return false;
}

} // namespace

void MapOptionsTable::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(mapOptionsHooksMutex());
    mapOptionsHooksSlot() = std::move(hooks);
}

MapOptionsTable::RuntimeHooks MapOptionsTable::getRuntimeHooks() {
    return currentMapOptionsHooks();
}

void MapOptionsTable::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(mapOptionsHooksMutex());
    mapOptionsHooksSlot() = RuntimeHooks{};
}

logic::map::MapParameters& MapOptionsTable::resolveMapParameters() {
    const RuntimeHooks hooks = currentMapOptionsHooks();
    if (newGameScreen_ != nullptr && hooks.getGameSetupInfo) {
        if (auto* setupInfo = hooks.getGameSetupInfo(*newGameScreen_)) {
            if (!setupInfo->mapParameters) {
                setupInfo->mapParameters = std::make_shared<logic::map::MapParameters>();
            }
            return *setupInfo->mapParameters;
        }
    }
    if (!ownedMapParameters_) {
        ownedMapParameters_ = std::make_shared<logic::map::MapParameters>();
    }
    return *ownedMapParameters_;
}

MapOptionsTable::MapOptionsTable(NewGameScreen* newGameScreen)
    : gdx::Table(),
      newGameScreen_(newGameScreen),
      mapParameters_(&resolveMapParameters()),
      mapTypeSpecificTable_(std::make_shared<gdx::Table>()),
      randomMapOptionsTable_(std::make_shared<MapParametersTable>(
          newGameScreen_, *mapParameters_, logic::map::MapGeneratedMainType::randomGenerated)),
      savedMapOptionsTable_(
          std::make_shared<MapFileSelectTable>(newGameScreen_, *mapParameters_)) {
    generatedMapOptionsTable = std::make_shared<MapParametersTable>(
        newGameScreen_, *mapParameters_, logic::map::MapGeneratedMainType::generated);

    const RuntimeHooks hooks = currentMapOptionsHooks();
    if (newGameScreen_ != nullptr && hooks.createScenarioSelectTable) {
        scenarioOptionsTable_ = hooks.createScenarioSelectTable(*newGameScreen_);
    } else {
        scenarioOptionsTable_ = std::make_shared<gdx::Table>();
    }

    const models::skins::SkinStrings& skinStrings = resolveSkinStrings(hooks);
    // Avoid defaults().pad(5f) so nested tables do not create stairs effects; first Labels/Buttons use 10f
    setBackground(skinStrings.getUiBackground(
        "NewGameScreen/MapOptionsTable",
        std::nullopt,
        skinStrings.skinConfig.clearColor));

    std::vector<std::string> mapTypes = {
        logic::map::MapGeneratedMainType::generated,
        logic::map::MapGeneratedMainType::randomGenerated
    };
    if (savedMapOptionsTable_->isNotEmpty()) {
        mapTypes.emplace_back(logic::map::MapGeneratedMainType::custom);
    }
    if (checkHasScenarioFiles(newGameScreen_, hooks)) {
        mapTypes.emplace_back(logic::map::MapGeneratedMainType::scenario);
    }

    const bool typeInList =
        std::find(mapTypes.begin(), mapTypes.end(), mapParameters_->type) != mapTypes.end();
    const std::string initialMapType =
        typeInList ? mapParameters_->type : std::string(logic::map::MapGeneratedMainType::generated);
    mapTypeSelectBox =
        std::make_shared<components::widgets::TranslatedSelectBox>(mapTypes, initialMapType);

    // Activate once, so the MapGeneratedMainType::generated controls show
    updateOnMapTypeChange();

    components::input::onChange(*mapTypeSelectBox, [this](gdx::ChangeEvent*) {
        updateOnMapTypeChange();
    });

    auto mapTypeSelectWrapper = std::make_shared<gdx::Table>(); // wrap to center-align Label and SelectBox easier
    mapTypeSelectWrapper->add(components::extensions::toLabel("{Map Type}:")).left().expandX();
    mapTypeSelectWrapper->add(mapTypeSelectBox).right();
    add(std::move(mapTypeSelectWrapper)).pad(10.0f).fillX().row();
    add(mapTypeSpecificTable_).row();
}

MapOptionsTable::MapOptionsTable(NewGameScreen& newGameScreen)
    : MapOptionsTable(&newGameScreen) {}

void MapOptionsTable::updateOnMapTypeChange() {
    mapTypeSpecificTable_->clearChildren();
    const RuntimeHooks hooks = currentMapOptionsHooks();
    const std::string selectedType =
        (mapTypeSelectBox && mapTypeSelectBox->getSelected().has_value())
            ? mapTypeSelectBox->getSelected()->value
            : std::string(logic::map::MapGeneratedMainType::generated);

    if (selectedType == logic::map::MapGeneratedMainType::custom) {
        mapParameters_->type = logic::map::MapGeneratedMainType::custom;
        mapTypeSpecificTable_->add(savedMapOptionsTable_);
        savedMapOptionsTable_->activateCustomMaps();
        if (newGameScreen_ != nullptr && hooks.unlockTables) {
            hooks.unlockTables(*newGameScreen_);
        }
    } else if (selectedType == logic::map::MapGeneratedMainType::generated) {
        mapParameters_->name = "";
        if (generatedMapOptionsTable && generatedMapOptionsTable->mapTypeSelectBox &&
            generatedMapOptionsTable->mapTypeSelectBox->getSelected().has_value()) {
            mapParameters_->type = generatedMapOptionsTable->mapTypeSelectBox->getSelected()->value;
        }
        mapTypeSpecificTable_->add(generatedMapOptionsTable);
        if (newGameScreen_ != nullptr && hooks.unlockTables) {
            hooks.unlockTables(*newGameScreen_);
        }
    } else if (selectedType == logic::map::MapGeneratedMainType::randomGenerated) {
        mapParameters_->name = "";
        randomMapOptionsTable_->activateRandomMapType();
        mapTypeSpecificTable_->add(randomMapOptionsTable_);
        if (newGameScreen_ != nullptr && hooks.unlockTables) {
            hooks.unlockTables(*newGameScreen_);
        }
    } else if (selectedType == logic::map::MapGeneratedMainType::scenario) {
        mapParameters_->name = "";
        if (scenarioOptionsTable_) {
            mapTypeSpecificTable_->add(scenarioOptionsTable_);
            if (hooks.selectScenario) {
                hooks.selectScenario(*scenarioOptionsTable_);
            }
        }
        if (newGameScreen_ != nullptr && hooks.lockTables) {
            hooks.lockTables(*newGameScreen_);
        }
    }

    if (newGameScreen_ != nullptr && hooks.getGameSetupInfo) {
        if (auto* setupInfo = hooks.getGameSetupInfo(*newGameScreen_)) {
            setupInfo->gameParameters.godMode = false;
        }
    }
    if (newGameScreen_ != nullptr && hooks.updateTables) {
        hooks.updateTables(*newGameScreen_);
    }
}

std::optional<MapOptionsTable::ScenarioSelection> MapOptionsTable::getSelectedScenario() const {
    if (!mapTypeSelectBox || !mapTypeSelectBox->getSelected().has_value() ||
        mapTypeSelectBox->getSelected()->value != logic::map::MapGeneratedMainType::scenario) {
        return std::nullopt;
    }
    const RuntimeHooks hooks = currentMapOptionsHooks();
    if (scenarioOptionsTable_ && hooks.getSelectedScenario) {
        return hooks.getSelectedScenario(*scenarioOptionsTable_);
    }
    return std::nullopt;
}

void MapOptionsTable::cancelBackgroundJobs() {
    if (generatedMapOptionsTable) {
        generatedMapOptionsTable->cancelBackgroundJobs();
    }
    if (randomMapOptionsTable_) {
        randomMapOptionsTable_->cancelBackgroundJobs();
    }
    if (savedMapOptionsTable_) {
        savedMapOptionsTable_->cancelBackgroundJobs();
    }
}

void MapOptionsTable::refreshExampleMap() {
    if (generatedMapOptionsTable) {
        generatedMapOptionsTable->generateExampleMap();
    }
    if (randomMapOptionsTable_) {
        randomMapOptionsTable_->generateExampleMap();
    }
}

} // namespace unciv::ui::screens::newgamescreen
