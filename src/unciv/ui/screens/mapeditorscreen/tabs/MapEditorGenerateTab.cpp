#include "unciv/ui/screens/mapeditorscreen/tabs/MapEditorGenerateTab.hpp"

#include "gdx/Gdx.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/map/mapgenerator/MapResourceSetting.hpp"
#include "unciv/models/metadata/GameParameters.hpp"
#include "unciv/models/metadata/GameSetupInfo.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/UncivTooltip.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/utils/Log.hpp"

#include <exception>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <utility>

#include <nlohmann/json.hpp>

namespace unciv::ui::screens::mapeditorscreen::tabs {

namespace {

std::mutex& generateTabHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

MapEditorGenerateTab::RuntimeHooks& generateTabHooksSlot() {
    static MapEditorGenerateTab::RuntimeHooks hooks;
    return hooks;
}

MapEditorGenerateTab::RuntimeHooks currentGenerateTabHooks() {
    std::lock_guard<std::mutex> lock(generateTabHooksMutex());
    return generateTabHooksSlot();
}

/**
 * Standalone fallback `MapParametersTable` used when `createMapParametersTable` hook is not
 * registered (before `ui::screens::newgamescreen::MapParametersTable` is translated).
 */
class FallbackMapParametersTable : public gdx::Table {
public:
    FallbackMapParametersTable(logic::map::MapParameters& params,
                               bool forMapEditor,
                               std::function<void()> sizeChangedCallback)
        : params_(params),
          forMapEditor_(forMapEditor),
          sizeChangedCallback_(std::move(sizeChangedCallback)) {
        update();
    }

    bool randomizeSeed = true;
    std::shared_ptr<components::widgets::UncivTextField::Integer> customMapSizeRadius;
    std::shared_ptr<components::widgets::UncivTextField::Integer> customMapWidth;
    std::shared_ptr<components::widgets::UncivTextField::Integer> customMapHeight;
    std::shared_ptr<components::widgets::TranslatedSelectBox> resourceSelectBox;

    void reseed() {
        params_.reseed();
        if (seedTextField_) {
            seedTextField_->setValue(static_cast<double>(params_.seed));
        }
    }

    void update() {
        clearChildren();
        clearActions();
        components::extensions::pad(defaults(), 5.0f, 5.0f);

        customMapSizeRadius = std::make_shared<components::widgets::UncivTextField::Integer>(
            "Radius", params_.mapSize.radius);
        components::input::onChange(*customMapSizeRadius, [this](gdx::ChangeEvent*) {
            if (auto val = customMapSizeRadius->getIntValue()) {
                params_.mapSize.radius = *val;
                if (sizeChangedCallback_) sizeChangedCallback_();
            }
        });

        customMapWidth = std::make_shared<components::widgets::UncivTextField::Integer>(
            "Width", params_.mapSize.width);
        components::input::onChange(*customMapWidth, [this](gdx::ChangeEvent*) {
            if (auto val = customMapWidth->getIntValue()) {
                params_.mapSize.width = *val;
                if (sizeChangedCallback_) sizeChangedCallback_();
            }
        });

        customMapHeight = std::make_shared<components::widgets::UncivTextField::Integer>(
            "Height", params_.mapSize.height);
        components::input::onChange(*customMapHeight, [this](gdx::ChangeEvent*) {
            if (auto val = customMapHeight->getIntValue()) {
                params_.mapSize.height = *val;
                if (sizeChangedCallback_) sizeChangedCallback_();
            }
        });

        const auto activeLabels = logic::map::mapgenerator::MapResourceSettingUtil::activeLabels();
        resourceSelectBox = std::make_shared<components::widgets::TranslatedSelectBox>(
            activeLabels, params_.mapResources);
        components::input::onChange(*resourceSelectBox, [this](gdx::ChangeEvent*) {
            if (auto selected = resourceSelectBox->getSelected()) {
                params_.mapResources = selected->value;
            }
        });

        add(components::extensions::toLabel("{Resource Setting}:")).left();
        add(resourceSelectBox).fillX().row();

        add(components::extensions::toLabel("{Radius}:")).left();
        add(customMapSizeRadius).fillX().row();
        add(components::extensions::toLabel("{Width}:")).left();
        add(customMapWidth).fillX().row();
        add(components::extensions::toLabel("{Height}:")).left();
        add(customMapHeight).fillX().row();

        seedTextField_ = std::make_shared<components::widgets::UncivTextField::Numeric>(
            "RNG Seed", static_cast<double>(params_.seed), /*integerOnly=*/true);
        components::input::onChange(*seedTextField_, [this](gdx::ChangeEvent*) {
            if (auto val = seedTextField_->getValue()) {
                params_.seed = static_cast<std::int64_t>(*val);
            }
        });
        add(components::extensions::toLabel("{RNG Seed}:")).left();
        add(seedTextField_).fillX().row();

        if (forMapEditor_) {
            auto randomizeCheck = components::extensions::toCheckBox(
                "Randomize seed", randomizeSeed, [this](bool checked) {
                    randomizeSeed = checked;
                });
            add(randomizeCheck).colspan(2).left().row();
        }
    }

private:
    logic::map::MapParameters& params_;
    bool forMapEditor_ = false;
    std::function<void()> sizeChangedCallback_;
    std::shared_ptr<components::widgets::UncivTextField::Numeric> seedTextField_;
};

MapParametersTableHandle createFallbackMapParametersTable(
    logic::map::MapParameters& params,
    bool forMapEditor,
    std::function<void()> sizeChangedCallback) {
    auto fallback = std::make_shared<FallbackMapParametersTable>(
        params, forMapEditor, std::move(sizeChangedCallback));
    MapParametersTableHandle handle;
    handle.table = fallback;
    handle.getRandomizeSeed = [fallback]() { return fallback->randomizeSeed; };
    handle.reseed = [fallback]() { fallback->reseed(); };
    handle.update = [fallback]() { fallback->update(); };
    handle.getCustomMapSizeRadius = [fallback]() { return fallback->customMapSizeRadius; };
    handle.getCustomMapWidth = [fallback]() { return fallback->customMapWidth; };
    handle.getCustomMapHeight = [fallback]() { return fallback->customMapHeight; };
    handle.getResourceSelectBox = [fallback]() { return fallback->resourceSelectBox; };
    return handle;
}

bool isJsonNumberOrNumericString(const nlohmann::json& value) {
    if (value.is_number()) return true;
    if (value.is_string()) {
        return gdx::str::toDoubleOrNull(value.get_ref<const std::string&>()).has_value();
    }
    if (value.is_object() && value.contains("value")) {
        return isJsonNumberOrNumericString(value.at("value"));
    }
    return false;
}

bool isJsonBoolOrBoolString(const nlohmann::json& value) {
    if (value.is_boolean() || value.is_number()) return true;
    if (value.is_string()) {
        const std::string s = gdx::str::trim(value.get_ref<const std::string&>());
        return gdx::str::equalsIgnoreCase(s, "true") || gdx::str::equalsIgnoreCase(s, "false");
    }
    if (value.is_object() && value.contains("value")) {
        return isJsonBoolOrBoolString(value.at("value"));
    }
    return false;
}

/**
 * Validates and merges a parsed JSON patch object onto [target], mirroring LibGDX
 * `Json.readFields(target, jsonData)` semantics so malformed fields throw before applying.
 */
void applyJsonFieldsToMapParameters(logic::map::MapParameters& target,
                                    const nlohmann::json& parsed) {
    if (!parsed.is_object()) {
        throw json::SerializationException("MapParameters JSON payload must be an object");
    }

    auto requireNumericField = [&](const char* key) {
        if (parsed.contains(key) && !parsed.at(key).is_null() &&
            !isJsonNumberOrNumericString(parsed.at(key))) {
            throw json::SerializationException(std::string("Invalid numeric field: ") + key);
        }
    };
    auto requireBoolField = [&](const char* key) {
        if (parsed.contains(key) && !parsed.at(key).is_null() &&
            !isJsonBoolOrBoolString(parsed.at(key))) {
            throw json::SerializationException(std::string("Invalid boolean field: ") + key);
        }
    };

    requireBoolField("noRuins");
    requireBoolField("noNaturalWonders");
    requireBoolField("worldWrap");
    requireBoolField("strategicBalance");
    requireBoolField("legendaryStart");

    requireNumericField("seed");
    requireNumericField("tilesPerBiomeArea");
    requireNumericField("maxCoastExtension");
    requireNumericField("elevationExponent");
    requireNumericField("temperatureintensity");
    requireNumericField("temperatureShift");
    requireNumericField("vegetationRichness");
    requireNumericField("rareFeaturesRichness");
    requireNumericField("resourceRichness");
    requireNumericField("waterThreshold");

    if (parsed.contains("mapSize") && !parsed.at("mapSize").is_null() &&
        !parsed.at("mapSize").is_object()) {
        throw json::SerializationException("Invalid mapSize field");
    }
    if (parsed.contains("mods") && !parsed.at("mods").is_null() &&
        !parsed.at("mods").is_array() && !parsed.at("mods").is_object()) {
        throw json::SerializationException("Invalid mods field");
    }

    nlohmann::json merged = target.toJson();
    for (const auto& [key, val] : parsed.items()) {
        if (key == "mapSize" && val.is_object() && merged.contains("mapSize") &&
            merged["mapSize"].is_object()) {
            for (const auto& [subKey, subVal] : val.items()) {
                merged["mapSize"][subKey] = subVal;
            }
        } else {
            merged[key] = val;
        }
    }

    target = logic::map::MapParameters::fromJson(merged);
}

} // namespace

void MapEditorGenerateTab::copyStepParameters(
    logic::map::mapgenerator::MapGeneratorSteps step,
    const logic::map::MapParameters& newParameters,
    logic::map::MapParameters& actualParameters) {
    using logic::map::mapgenerator::MapGeneratorSteps;
    switch (step) {
        case MapGeneratorSteps::Landmass:
            actualParameters.type = newParameters.type;
            actualParameters.waterThreshold = newParameters.waterThreshold;
            actualParameters.seed = newParameters.seed;
            break;
        case MapGeneratorSteps::HumidityAndTemperature:
            actualParameters.temperatureintensity = newParameters.temperatureintensity;
            actualParameters.temperatureShift = newParameters.temperatureShift;
            break;
        case MapGeneratorSteps::Elevation:
            actualParameters.elevationExponent = newParameters.elevationExponent;
            break;
        case MapGeneratorSteps::LakesAndCoast:
            actualParameters.maxCoastExtension = newParameters.maxCoastExtension;
            break;
        case MapGeneratorSteps::Vegetation:
            actualParameters.vegetationRichness = newParameters.vegetationRichness;
            break;
        case MapGeneratorSteps::RareFeatures:
            actualParameters.rareFeaturesRichness = newParameters.rareFeaturesRichness;
            break;
        case MapGeneratorSteps::Resources:
            actualParameters.resourceRichness = newParameters.resourceRichness;
            break;
        case MapGeneratorSteps::None:
        case MapGeneratorSteps::All:
        case MapGeneratorSteps::Ice:
        case MapGeneratorSteps::Continents:
        case MapGeneratorSteps::NaturalWonders:
        case MapGeneratorSteps::Rivers:
        case MapGeneratorSteps::AncientRuins:
            break;
    }
}

MapEditorGenerateTab::MapEditorGenerateTab(MapEditorScreen* editorScreen, float headerHeight)
    : TabbedPager(/*minimumWidth=*/0.0f,
                  /*maximumWidth=*/(std::numeric_limits<float>::max)(),
                  /*minimumHeight=*/0.0f,
                  /*maximumHeight=*/headerHeight,
                  /*headerFontSize=*/Constants::defaultFontSize,
                  /*headerFontColor=*/gdx::Color::WHITE,
                  /*highlightColor=*/gdx::Color::BLUE,
                  /*backgroundColor=*/std::nullopt,
                  /*headerPadding=*/10.0f,
                  /*separatorColor=*/gdx::Color::CLEAR,
                  /*shortcutScreen=*/nullptr,
                  /*capacity=*/2),
      editorScreen_(editorScreen) {
    setName("Generate");
    top();

    newTab_ = std::make_shared<MapEditorNewMapTab>(*this);
    partialTab_ = std::make_shared<MapEditorGenerateStepsTab>(*this);

    const int newPageIdx = addPage(
        "New map",
        newTab_,
        images::ImageGetter::getImage("OtherIcons/New"),
        20.0f,
        /*insertBefore=*/-1,
        /*secret=*/false,
        /*disabled=*/false);
    if (auto btn = getPageButton(newPageIdx)) {
        const auto shortcut = components::input::KeyCharAndCode::ctrl('n');
        components::input::keyShortcuts(*btn).add(
            shortcut, [this, newPageIdx]() { selectPage(newPageIdx); });
        components::UncivTooltipBase::addTooltip(*btn, shortcut, 20.0f);
    }

    const int partialPageIdx = addPage(
        "Partial",
        partialTab_,
        images::ImageGetter::getImage("OtherIcons/Settings"),
        20.0f,
        /*insertBefore=*/-1,
        /*secret=*/false,
        /*disabled=*/false);
    if (auto btn = getPageButton(partialPageIdx)) {
        const auto shortcut = components::input::KeyCharAndCode::ctrl('g');
        components::input::keyShortcuts(*btn).add(
            shortcut, [this, partialPageIdx]() { selectPage(partialPageIdx); });
        components::UncivTooltipBase::addTooltip(*btn, shortcut, 20.0f);
    }

    selectPage(0);
    setButtonsEnabled(true);
    if (partialTab_ && partialTab_->generateButton) {
        // Starts with choice "None"
        components::extensions::disable(*partialTab_->generateButton);
    }
}

void MapEditorGenerateTab::setButtonsEnabled(bool enable) {
    if (newTab_ && newTab_->generateButton) {
        components::extensions::setEnabled(*newTab_->generateButton, enable);
        newTab_->generateButton->setText(
            models::translations::tr(enable ? "Create" : Constants::working));
    }
    if (partialTab_ && partialTab_->generateButton) {
        components::extensions::setEnabled(*partialTab_->generateButton, enable);
        partialTab_->generateButton->setText(
            models::translations::tr(enable ? "Generate" : Constants::working));
    }
}

void MapEditorGenerateTab::freshMapCompleted(logic::map::TileMap generatedMap,
                                             const logic::map::MapParameters& mapParameters,
                                             models::ruleset::Ruleset newRuleset,
                                             int selectPageIndex) {
    saveDefaultParameters(mapParameters);
    const RuntimeHooks hooks = currentGenerateTabHooks();
    if (editorScreen_ != nullptr && hooks.loadMap) {
        hooks.loadMap(*editorScreen_, std::move(generatedMap), std::move(newRuleset), selectPageIndex);
    }
    if (editorScreen_ != nullptr && hooks.setIsDirty) {
        hooks.setIsDirty(*editorScreen_, true);
    }
    setButtonsEnabled(true);
}

void MapEditorGenerateTab::stepCompleted(logic::map::mapgenerator::MapGeneratorSteps step) {
    const RuntimeHooks hooks = currentGenerateTabHooks();
    if (step == logic::map::mapgenerator::MapGeneratorSteps::NaturalWonders &&
        editorScreen_ != nullptr && hooks.setNaturalWondersNeedRefresh) {
        hooks.setNaturalWondersNeedRefresh(*editorScreen_, true);
    }
    if (editorScreen_ != nullptr && hooks.updateMapHolderTileGroups) {
        hooks.updateMapHolderTileGroups(*editorScreen_);
    }
    if (editorScreen_ != nullptr && hooks.setIsDirty) {
        hooks.setIsDirty(*editorScreen_, true);
    }
    setButtonsEnabled(true);
    gdx::Gdx::input().setInputProcessor(resolveStage());
}

void MapEditorGenerateTab::generate(logic::map::mapgenerator::MapGeneratorSteps step) {
    using logic::map::mapgenerator::MapGenerator;
    using logic::map::mapgenerator::MapGeneratorSteps;

    if (newTab_ && newTab_->mapParametersTable.getRandomizeSeed &&
        newTab_->mapParametersTable.getRandomizeSeed()) {
        // Reseed visibly if the "Randomize seed" checkbox is checked
        if (newTab_->mapParametersTable.reseed) {
            newTab_->mapParametersTable.reseed();
        }
    }

    logic::map::MapParameters mapParameters = resolveNewMapParameters().clone(); // clone is essential
    if (auto message = mapParameters.mapSize.fixUndesiredSizes(mapParameters.worldWrap)) {
        const std::string msgCopy = *message;
        const logic::map::MapSize fixedSize = mapParameters.mapSize;
        utils::Concurrency::runOnGLThread([this, msgCopy, fixedSize]() {
            showToast(msgCopy, 4000);
            if (!newTab_) return;
            if (newTab_->mapParametersTable.getCustomMapSizeRadius) {
                if (auto field = newTab_->mapParametersTable.getCustomMapSizeRadius()) {
                    field->setIntValue(fixedSize.radius);
                }
            }
            if (newTab_->mapParametersTable.getCustomMapWidth) {
                if (auto field = newTab_->mapParametersTable.getCustomMapWidth()) {
                    field->setIntValue(fixedSize.width);
                }
            }
            if (newTab_->mapParametersTable.getCustomMapHeight) {
                if (auto field = newTab_->mapParametersTable.getCustomMapHeight()) {
                    field->setIntValue(fixedSize.height);
                }
            }
        });
        return;
    }

    if (step == MapGeneratorSteps::Landmass && mapParameters.type == logic::map::MapType::empty) {
        showToast(
            "Please don't use step 'Landmass' with map type 'Empty', create a new empty map instead.");
        return;
    }

    gdx::Gdx::input().setInputProcessor(nullptr); // remove input processing - nothing will be clicked!
    setButtonsEnabled(false);

    // Map generation can take a while and we don't want ANRs
    startBackgroundJob(
        "MapEditor.MapGenerator",
        /*isDaemon=*/true,
        [this, step, mapParameters](utils::CoroutineScope&) mutable {
            try {
                const RuntimeHooks hooks = currentGenerateTabHooks();
                std::shared_ptr<models::ruleset::Ruleset> newRuleset;
                std::unique_ptr<MapGenerator> generator;
                if (step <= MapGeneratorSteps::Landmass) {
                    newRuleset = std::make_shared<models::ruleset::Ruleset>(
                        models::ruleset::RulesetCache::instance().getComplexRuleset(mapParameters));
                    generator = std::make_unique<MapGenerator>(*newRuleset);
                }

                switch (step) {
                    case MapGeneratorSteps::All: {
                        auto generatedMap = std::make_shared<logic::map::TileMap>(
                            generator->generateMap(mapParameters));
                        const float savedScale =
                            (editorScreen_ != nullptr && hooks.getMapHolderScaleX)
                                ? hooks.getMapHolderScaleX(*editorScreen_)
                                : 1.0f;
                        utils::Concurrency::runOnGLThread(
                            [this, generatedMap, mapParameters, newRuleset, savedScale]() {
                                freshMapCompleted(std::move(*generatedMap),
                                                  mapParameters,
                                                  std::move(*newRuleset),
                                                  /*selectPageIndex=*/0);
                                const RuntimeHooks glHooks = currentGenerateTabHooks();
                                if (editorScreen_ != nullptr && glHooks.zoomMapHolder) {
                                    glHooks.zoomMapHolder(*editorScreen_, savedScale);
                                }
                            });
                        break;
                    }
                    case MapGeneratorSteps::Landmass: {
                        // This step could run on an existing tileMap, but that opens a loophole
                        // where hills end up on water - fixing that is more expensive than recreating
                        mapParameters.type = logic::map::MapType::empty;
                        auto generatedMap = std::make_shared<logic::map::TileMap>(
                            generator->generateMap(mapParameters));
                        mapParameters.type = resolveNewMapParameters().type;
                        generator->generateSingleStep(*generatedMap, step);
                        const float savedScale =
                            (editorScreen_ != nullptr && hooks.getMapHolderScaleX)
                                ? hooks.getMapHolderScaleX(*editorScreen_)
                                : 1.0f;
                        utils::Concurrency::runOnGLThread(
                            [this, generatedMap, mapParameters, newRuleset, savedScale]() {
                                freshMapCompleted(std::move(*generatedMap),
                                                  mapParameters,
                                                  std::move(*newRuleset),
                                                  /*selectPageIndex=*/1);
                                const RuntimeHooks glHooks = currentGenerateTabHooks();
                                if (editorScreen_ != nullptr && glHooks.zoomMapHolder) {
                                    glHooks.zoomMapHolder(*editorScreen_, savedScale);
                                }
                            });
                        break;
                    }
                    default: {
                        if (auto* tileMap = resolveTileMap()) {
                            tileMap->mapParameters.seed = mapParameters.seed;
                            if (const auto* activeRuleset = resolveRuleset()) {
                                MapGenerator(*activeRuleset).generateSingleStep(*tileMap, step);
                            }
                        }
                        utils::Concurrency::runOnGLThread(
                            [this, step]() { stepCompleted(step); });
                        break;
                    }
                }
            } catch (const std::exception& exception) {
                utils::Log::error("Exception while generating map", exception);
                utils::Concurrency::runOnGLThread([this]() {
                    setButtonsEnabled(true);
                    gdx::Gdx::input().setInputProcessor(resolveStage());
                    showErrorPopup(models::translations::tr(
                        "It looks like we can't make a map with the parameters you requested!"));
                });
            } catch (...) {
                utils::Log::error("Exception while generating map", std::current_exception());
                utils::Concurrency::runOnGLThread([this]() {
                    setButtonsEnabled(true);
                    gdx::Gdx::input().setInputProcessor(resolveStage());
                    showErrorPopup(models::translations::tr(
                        "It looks like we can't make a map with the parameters you requested!"));
                });
            }
        });
}

logic::map::MapParameters& MapEditorGenerateTab::resolveNewMapParameters() {
    const RuntimeHooks hooks = currentGenerateTabHooks();
    if (editorScreen_ != nullptr && hooks.getNewMapParameters) {
        if (auto* params = hooks.getNewMapParameters(*editorScreen_)) {
            return *params;
        }
    }
    return fallbackNewMapParameters_;
}

logic::map::TileMap* MapEditorGenerateTab::resolveTileMap() const {
    const RuntimeHooks hooks = currentGenerateTabHooks();
    if (editorScreen_ != nullptr && hooks.getTileMap) {
        return hooks.getTileMap(*editorScreen_);
    }
    return nullptr;
}

const models::ruleset::Ruleset* MapEditorGenerateTab::resolveRuleset() const {
    const RuntimeHooks hooks = currentGenerateTabHooks();
    if (editorScreen_ != nullptr && hooks.getRuleset) {
        return hooks.getRuleset(*editorScreen_);
    }
    return nullptr;
}

gdx::Stage* MapEditorGenerateTab::resolveStage() const {
    const RuntimeHooks hooks = currentGenerateTabHooks();
    if (editorScreen_ != nullptr && hooks.getStage) {
        return hooks.getStage(*editorScreen_);
    }
    return getStage();
}

void MapEditorGenerateTab::showToast(const std::string& message, std::int64_t timeMs) const {
    const RuntimeHooks hooks = currentGenerateTabHooks();
    if (editorScreen_ != nullptr && hooks.showToast) {
        hooks.showToast(message, *editorScreen_, timeMs);
    }
}

void MapEditorGenerateTab::showErrorPopup(const std::string& message) const {
    const RuntimeHooks hooks = currentGenerateTabHooks();
    if (editorScreen_ != nullptr && hooks.showErrorPopup) {
        hooks.showErrorPopup(message, *editorScreen_);
    }
}

void MapEditorGenerateTab::startBackgroundJob(
    const std::string& name,
    bool isDaemon,
    std::function<void(utils::CoroutineScope&)> block) const {
    const RuntimeHooks hooks = currentGenerateTabHooks();
    if (editorScreen_ != nullptr && hooks.startBackgroundJob) {
        hooks.startBackgroundJob(*editorScreen_, name, isDaemon, std::move(block));
        return;
    }
    utils::CoroutineScope scope(isDaemon ? utils::Dispatcher::DAEMON()
                                         : utils::Dispatcher::NON_DAEMON());
    utils::Concurrency::run(std::optional<std::string_view>(name), scope, std::move(block));
}

void MapEditorGenerateTab::saveDefaultParameters(const logic::map::MapParameters& parameters) {
    const RuntimeHooks hooks = currentGenerateTabHooks();
    if (hooks.saveDefaultParameters) {
        hooks.saveDefaultParameters(parameters);
        return;
    }
    if (!UncivGame::isCurrentInitialized()) return;
    auto& settings = UncivGame::current().settings;
    models::metadata::GameParameters gameParameters =
        settings.lastGameSetup ? settings.lastGameSetup->gameParameters.clone()
                               : models::metadata::GameParameters();
    settings.lastGameSetup = std::make_shared<models::metadata::GameSetupInfo>(
        std::move(gameParameters),
        std::make_shared<logic::map::MapParameters>(parameters.clone()),
        parameters.toJson());
    settings.save();
}

void MapEditorGenerateTab::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(generateTabHooksMutex());
    generateTabHooksSlot() = std::move(hooks);
}

MapEditorGenerateTab::RuntimeHooks MapEditorGenerateTab::getRuntimeHooks() {
    return currentGenerateTabHooks();
}

void MapEditorGenerateTab::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(generateTabHooksMutex());
    generateTabHooksSlot() = RuntimeHooks{};
}

// ============================================================================
// MapEditorGenerateTab::MapEditorNewMapTab
// ============================================================================

MapEditorGenerateTab::MapEditorNewMapTab::MapEditorNewMapTab(MapEditorGenerateTab& parent)
    : generateButton(components::extensions::toTextButton("")),
      parent_(parent),
      copyParametersButton_(components::extensions::toTextButton("Copy to clipboard")),
      pasteParametersButton_(components::extensions::toTextButton("Paste from clipboard")) {
    auto sizeChangedCallback = [this]() {
        // Re-attach page so ScrollPanes recognize changes in vertical layout
        if (parent_.newTab_) {
            parent_.replacePage(0, parent_.newTab_);
        }
    };

    const RuntimeHooks hooks = currentGenerateTabHooks();
    if (hooks.createMapParametersTable) {
        mapParametersTable = hooks.createMapParametersTable(
            parent_.resolveNewMapParameters(),
            logic::map::MapGeneratedMainType::generated,
            /*forMapEditor=*/true,
            std::move(sizeChangedCallback));
    } else {
        mapParametersTable = createFallbackMapParametersTable(
            parent_.resolveNewMapParameters(),
            /*forMapEditor=*/true,
            std::move(sizeChangedCallback));
    }

    top();
    pad(10.0f);
    add(components::extensions::toLabel("Map Options", gdx::Color::WHITE, 24)).row();

    auto clipboardButtons = std::make_shared<gdx::Table>();
    clipboardButtons->add(copyParametersButton_).padRight(15.0f);
    clipboardButtons->add(pasteParametersButton_);
    add(clipboardButtons).row();

    if (mapParametersTable.table) {
        add(mapParametersTable.table).row();
    }
    add(generateButton).padTop(15.0f).row();

    components::input::onClick(*generateButton, [this]() {
        parent_.generate(logic::map::mapgenerator::MapGeneratorSteps::All);
    });
    components::input::onClick(*copyParametersButton_, [this]() {
        gdx::Gdx::app().getClipboard().setContents(
            json::json().toJson(parent_.resolveNewMapParameters()));
    });
    components::input::onClick(*pasteParametersButton_, [this]() { pasteParameters(); });
    attachResourceSettingSync();
}

void MapEditorGenerateTab::MapEditorNewMapTab::attachResourceSettingSync() {
    if (!mapParametersTable.getResourceSelectBox) return;
    auto selectBox = mapParametersTable.getResourceSelectBox();
    if (!selectBox) return;
    components::input::onChange(*selectBox, [this](gdx::ChangeEvent*) {
        // Normally the 'new map' parameters are independent; this needs to be an exception so
        // strategic resource painting will use it
        if (auto* tileMap = parent_.resolveTileMap()) {
            tileMap->mapParameters.mapResources = parent_.resolveNewMapParameters().mapResources;
        }
    });
}

void MapEditorGenerateTab::MapEditorNewMapTab::updateParameterControls() {
    if (mapParametersTable.update) {
        mapParametersTable.update();
    }
    attachResourceSettingSync();
    // readFields also replaced the mod set instance the Mods tab is bound to
    const RuntimeHooks hooks = currentGenerateTabHooks();
    if (parent_.editorScreen_ != nullptr && hooks.updateModsTabControls) {
        hooks.updateModsTabControls(*parent_.editorScreen_);
    }
}

void MapEditorGenerateTab::MapEditorNewMapTab::pasteParameters() {
    logic::map::MapParameters& newMapParams = parent_.resolveNewMapParameters();
    // Back up the settings so a malformed payload can't leave partially applied values behind
    const std::string previousParameters = json::json().toJson(newMapParams);
    try {
        const std::string rawClipboard =
            gdx::str::trim(gdx::Gdx::app().getClipboard().getContents());
        if (rawClipboard.empty()) {
            throw json::SerializationException("Clipboard contents are empty");
        }
        const nlohmann::json parsed = json::json().parse(rawClipboard);
        applyJsonFieldsToMapParameters(newMapParams, parsed);
        updateParameterControls();
        // Resource painting reads this setting from the active map's parameters
        if (auto* tileMap = parent_.resolveTileMap()) {
            tileMap->mapParameters.mapResources = newMapParams.mapResources;
        }
    } catch (const std::exception& exception) {
        try {
            const nlohmann::json prevParsed = json::json().parse(previousParameters);
            applyJsonFieldsToMapParameters(newMapParams, prevParsed);
        } catch (...) {
            // Keep prior fallback state untouched if backup parse fails unexpectedly
        }
        updateParameterControls();
        utils::Log::error("Could not load map generation settings", exception);
        parent_.showToast("Could not load map!");
    } catch (...) {
        try {
            const nlohmann::json prevParsed = json::json().parse(previousParameters);
            applyJsonFieldsToMapParameters(newMapParams, prevParsed);
        } catch (...) {
            // Keep prior fallback state untouched if backup parse fails unexpectedly
        }
        updateParameterControls();
        utils::Log::error("Could not load map generation settings", std::current_exception());
        parent_.showToast("Could not load map!");
    }
}

// ============================================================================
// MapEditorGenerateTab::MapEditorGenerateStepsTab
// ============================================================================

MapEditorGenerateTab::MapEditorGenerateStepsTab::MapEditorGenerateStepsTab(
    MapEditorGenerateTab& parent)
    : generateButton(components::extensions::toTextButton("")),
      parent_(parent) {
    using logic::map::mapgenerator::MapGeneratorSteps;
    using logic::map::mapgenerator::MapGeneratorStepsUtil;

    top();
    pad(10.0f);
    defaults().pad(2.5f);
    add(components::extensions::toLabel("Generator steps", gdx::Color::WHITE, 24)).row();

    optionGroup_.setMinCheckCount(0);
    for (const MapGeneratorSteps option : MapGeneratorStepsUtil::entries()) {
        if (option <= MapGeneratorSteps::All) continue;
        auto checkBox = components::extensions::toCheckBox(
            MapGeneratorStepsUtil::label(option), false, [this, option](bool) {
                choice_ = option;
                if (generateButton) {
                    components::extensions::enable(*generateButton);
                }
            });
        add(checkBox).row();
        optionGroup_.add(checkBox);
    }

    add(generateButton).padTop(15.0f).row();
    components::input::onClick(*generateButton, [this]() {
        parent_.generate(choice_);
        if (auto* tileMap = parent_.resolveTileMap()) {
            MapEditorGenerateTab::copyStepParameters(
                choice_, parent_.resolveNewMapParameters(), tileMap->mapParameters);
        }
    });
}

} // namespace unciv::ui::screens::mapeditorscreen::tabs
