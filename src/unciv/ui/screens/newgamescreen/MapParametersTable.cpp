#include "unciv/ui/screens/newgamescreen/MapParametersTable.hpp"

#include "gdx/Graphics.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/MapSize.hpp"
#include "unciv/logic/map/mapgenerator/MapGenerator.hpp"
#include "unciv/logic/map/mapgenerator/MapResourceSetting.hpp"
#include "unciv/models/metadata/GameParameters.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/widgets/ExpanderTab.hpp"
#include "unciv/ui/components/widgets/WrappableLabel.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/screens/newgamescreen/MultiCheckboxTable.hpp"

#include <cstdint>
#include <mutex>
#include <utility>

namespace unciv::ui::screens::newgamescreen {

namespace {

std::mutex& mapParametersHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

MapParametersTable::RuntimeHooks& mapParametersHooksSlot() {
    static MapParametersTable::RuntimeHooks hooks;
    return hooks;
}

MapParametersTable::RuntimeHooks currentMapParametersHooks() {
    std::lock_guard<std::mutex> lock(mapParametersHooksMutex());
    return mapParametersHooksSlot();
}

gdx::OrderedSet<std::string> toOrderedSet(const std::vector<std::string>& items) {
    gdx::OrderedSet<std::string> out;
    for (const std::string& item : items) {
        out.insert(item);
    }
    return out;
}

float resolveCurrentStageWidth(const MapParametersTable::RuntimeHooks& hooks) {
    if (hooks.getCurrentScreenStageWidth) {
        if (const auto w = hooks.getCurrentScreenStageWidth(); w.has_value()) {
            return *w;
        }
    }
    if (UncivGame::isCurrentInitialized()) {
        auto currentScreen = UncivGame::current().getScreen();
        const auto gameHooks = UncivGame::getRuntimeHooks();
        if (currentScreen && gameHooks.getScreenStage) {
            if (gdx::Stage* st = gameHooks.getScreenStage(*currentScreen)) {
                return st->getWidth();
            }
        }
    }
    return 1200.0f;
}

} // namespace

void MapParametersTable::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(mapParametersHooksMutex());
    mapParametersHooksSlot() = std::move(hooks);
}

MapParametersTable::RuntimeHooks MapParametersTable::getRuntimeHooks() {
    return currentMapParametersHooks();
}

void MapParametersTable::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(mapParametersHooksMutex());
    mapParametersHooksSlot() = RuntimeHooks{};
}

MapParametersTable::MapParametersTable(IPreviousScreen* previousScreen,
                                       logic::map::MapParameters& mapParameters,
                                       std::string mapGeneratedMainType,
                                       bool forMapEditor,
                                       std::function<void()> sizeChangedCallback)
    : gdx::Table(),
      previousScreen_(previousScreen),
      newGameScreen_(nullptr),
      mapParameters_(&mapParameters),
      mapGeneratedMainType_(std::move(mapGeneratedMainType)),
      forMapEditor_(forMapEditor),
      sizeChangedCallback_(std::move(sizeChangedCallback)),
      customWorldSizeTable_(std::make_shared<gdx::Table>()),
      hexagonalSizeTable_(std::make_shared<gdx::Table>()),
      rectangularSizeTable_(std::make_shared<gdx::Table>()),
      maxMapSize_((resolveColumnWidth() - 10.0f) * 0.65f),
      mapTypeExample_(std::make_shared<gdx::Table>()) {
    update();
}

MapParametersTable::MapParametersTable(NewGameScreen* newGameScreen,
                                       logic::map::MapParameters& mapParameters,
                                       std::string mapGeneratedMainType,
                                       bool forMapEditor,
                                       std::function<void()> sizeChangedCallback)
    : gdx::Table(),
      previousScreen_(nullptr),
      newGameScreen_(newGameScreen),
      mapParameters_(&mapParameters),
      mapGeneratedMainType_(std::move(mapGeneratedMainType)),
      forMapEditor_(forMapEditor),
      sizeChangedCallback_(std::move(sizeChangedCallback)),
      customWorldSizeTable_(std::make_shared<gdx::Table>()),
      hexagonalSizeTable_(std::make_shared<gdx::Table>()),
      rectangularSizeTable_(std::make_shared<gdx::Table>()),
      maxMapSize_((resolveColumnWidth() - 10.0f) * 0.65f),
      mapTypeExample_(std::make_shared<gdx::Table>()) {
    update();
}

MapParametersTable::~MapParametersTable() {
    alive_->store(false);
    cancelBackgroundJobs();
}

float MapParametersTable::resolveColumnWidth() const {
    const RuntimeHooks hooks = currentMapParametersHooks();
    if (newGameScreen_ != nullptr && hooks.getColumnWidthFromNewGameScreen) {
        if (const auto w = hooks.getColumnWidthFromNewGameScreen(newGameScreen_); w.has_value()) {
            return *w;
        }
    }
    if (previousScreen_ != nullptr && hooks.getNewGameScreenColumnWidth) {
        if (const auto w = hooks.getNewGameScreenColumnWidth(previousScreen_); w.has_value()) {
            return *w;
        }
    }
    return 200.0f;
}

models::ruleset::Ruleset MapParametersTable::resolveExampleRuleset() const {
    const RuntimeHooks hooks = currentMapParametersHooks();
    if (newGameScreen_ != nullptr && hooks.getRulesetFromNewGameScreen) {
        if (const auto* rs = hooks.getRulesetFromNewGameScreen(newGameScreen_)) {
            return rs->clone();
        }
    }
    if (previousScreen_ != nullptr) {
        const bool isNewGame =
            hooks.isNewGameScreen ? hooks.isNewGameScreen(previousScreen_) : false;
        if (isNewGame) {
            return previousScreen_->getRuleset().clone();
        }
    }
    try {
        return models::ruleset::RulesetCache::instance().getVanillaRuleset();
    } catch (...) {
        return models::ruleset::Ruleset();
    }
}

void MapParametersTable::update() {
    clearChildren();
    advancedSliders_.clear();

    components::extensions::pad(defaults(), 5.0f, 5.0f);
    if (mapGeneratedMainType_ == logic::map::MapGeneratedMainType::randomGenerated) {
        const std::string prompt = "Which options should be available to the random selection?";
        const float colWidth = resolveColumnWidth();
        auto label =
            std::make_shared<components::widgets::WrappableLabel>(prompt, colWidth - 10.0f);
        label->setAlignment(gdx::Align::center);
        label->setWrap(true);
        add(std::move(label)).colspan(2).grow().row();
    }
    addMapShapeSelectBox();
    addMapTypeSelectBox();
    addWorldSizeTable();
    addResourceSelectBox();
    addWrappedCheckBoxes();
    addMirrorSelectBox();
    addAdvancedSettings();
    generateExampleMap();
}

void MapParametersTable::reseed() {
    mapParameters_->reseed();
    if (seedTextField_) {
        seedTextField_->setValue(static_cast<double>(mapParameters_->seed));
    }
}

void MapParametersTable::addMapShapeSelectBox() {
    const std::vector<std::string>& mapShapes = logic::map::MapShape::allValues();
    auto rng = std::make_shared<gdx::Random>(
        models::ruleset::unique::GameContext().stateBasedRandom(
            "MapParametersTable.addMapShapeSelectBox",
            static_cast<std::int32_t>(gdx::currentTimeMillis())));

    if (mapGeneratedMainType_ == logic::map::MapGeneratedMainType::randomGenerated) {
        mapShapesOptionsValues_ = toOrderedSet(mapShapes);
        auto optionsTable = std::make_shared<MultiCheckboxTable>(
            "{Enabled Map Shapes}",
            "NewGameMapShapes",
            mapShapesOptionsValues_,
            [this, mapShapes, rng](const std::string&) {
                if (mapShapesOptionsValues_.empty()) {
                    mapParameters_->shape = rng->random(mapShapes);
                } else {
                    mapParameters_->shape = rng->random(mapShapesOptionsValues_.toVector());
                }
            });
        add(std::move(optionsTable)).colspan(2).grow().row();
    } else {
        auto mapShapeSelectBox = std::make_shared<components::widgets::TranslatedSelectBox>(
            mapShapes, mapParameters_->shape);
        std::weak_ptr<components::widgets::TranslatedSelectBox> weakShapeBox = mapShapeSelectBox;
        components::input::onChange(*mapShapeSelectBox, [this, weakShapeBox](gdx::ChangeEvent*) {
            if (auto box = weakShapeBox.lock()) {
                if (const auto sel = box->getSelected(); sel.has_value()) {
                    mapParameters_->shape = sel->value;
                }
            }
            updateWorldSizeTable();
            generateExampleMap();
        });

        add(components::extensions::toLabel("{Map Shape}:")).left();
        add(std::move(mapShapeSelectBox)).fillX().row();
    }
}

void MapParametersTable::generateExampleMap() {
    cancelBackgroundJobs();
    const int generation = ++exampleMapGeneration_;
    models::ruleset::Ruleset ruleset = resolveExampleRuleset();
    logic::map::MapParameters mapParametersForExample =
        forMapEditor_ ? *mapParameters_ : mapParameters_->clone();
    if (!forMapEditor_) {
        mapParametersForExample.seed = 0;
        mapParametersForExample.mirroring = logic::map::MirroringType::none;
    }

    auto job = utils::Concurrency::run(
        std::string_view("Generate example map"),
        [this,
         alive = alive_,
         generation,
         ruleset = std::move(ruleset),
         mapParametersForExample](utils::CoroutineScope& scope) mutable {
            logic::map::mapgenerator::MapGenerator generator(ruleset, &scope);
            logic::map::TileMap exampleMap =
                generator.generateMap(mapParametersForExample, models::metadata::GameParameters());
            if (!scope.isActive() || !alive->load()) {
                return;
            }
            auto sharedMap = std::make_shared<logic::map::TileMap>(std::move(exampleMap));
            utils::Concurrency::runOnGLThread([this, alive, generation, sharedMap]() {
                if (!alive->load() || generation != exampleMapGeneration_.load()) {
                    return;
                }
                mapTypeExample_->clearChildren();
                const RuntimeHooks hooks = currentMapParametersHooks();
                std::shared_ptr<gdx::Group> mapPreview;
                if (hooks.createLoadMapPreview) {
                    mapPreview = hooks.createLoadMapPreview(*sharedMap, maxMapSize_, maxMapSize_);
                } else {
                    mapPreview = std::make_shared<gdx::Group>();
                    mapPreview->setSize(maxMapSize_, maxMapSize_);
                }
                if (!forMapEditor_ && mapPreview) {
                    auto label = components::extensions::toLabel("Example map");
                    components::extensions::centerX(*label, *mapPreview);
                    label->setY(mapPreview->getHeight() - label->getHeight() - 10.0f);
                    mapPreview->addActor(std::move(label));
                }
                mapTypeExample_->add(std::move(mapPreview));
                pack();
            });
        });

    job.invokeOnCompletion(
        [this, alive = alive_, generation](std::optional<utils::CancellationException>) {
            if (!alive->load()) {
                return;
            }
            if (generation == exampleMapGeneration_.load()) {
                exampleMapJob_.reset();
            }
        });
    exampleMapJob_ = std::move(job);
}

void MapParametersTable::cancelBackgroundJobs() {
    ++exampleMapGeneration_;
    if (exampleMapJob_.has_value()) {
        exampleMapJob_->cancel();
        exampleMapJob_.reset();
    }
}

void MapParametersTable::addMapTypeSelectBox() {
    auto rng = std::make_shared<gdx::Random>(
        models::ruleset::unique::GameContext().stateBasedRandom(
            "MapParametersTable.addMapTypeSelectBox",
            static_cast<std::int32_t>(gdx::currentTimeMillis())));
    std::vector<std::string> mapTypes = logic::map::MapType::allValues();
    if (forMapEditor_ && mapGeneratedMainType_ != logic::map::MapGeneratedMainType::randomGenerated) {
        mapTypes.emplace_back(logic::map::MapType::empty);
    }

    if (mapGeneratedMainType_ == logic::map::MapGeneratedMainType::randomGenerated) {
        mapTypesOptionsValues_ = toOrderedSet(mapTypes);
        mapTypesOptionsInitialized_ = true;
        auto optionsTable = std::make_shared<MultiCheckboxTable>(
            "{Enabled Map Generation Types}",
            "NewGameMapGenerationTypes",
            mapTypesOptionsValues_,
            [this, mapTypes, rng](const std::string&) {
                if (mapTypesOptionsValues_.empty()) {
                    mapParameters_->type = rng->random(mapTypes);
                } else {
                    mapParameters_->type = rng->random(mapTypesOptionsValues_.toVector());
                }
            });
        add(std::move(optionsTable)).colspan(2).grow().row();
    } else {
        mapTypeSelectBox = std::make_shared<components::widgets::TranslatedSelectBox>(
            mapTypes, mapParameters_->type);

        components::input::onChange(*mapTypeSelectBox, [this](gdx::ChangeEvent*) {
            if (const auto sel = mapTypeSelectBox->getSelected(); sel.has_value()) {
                mapParameters_->type = sel->value;
            }

            // If the map won't be generated, these options are irrelevant and are hidden
            const bool generatedType = (mapParameters_->type != logic::map::MapType::empty);
            if (noRuinsCheckbox_) {
                noRuinsCheckbox_->setVisible(generatedType);
            }
            if (noNaturalWondersCheckbox_) {
                noNaturalWondersCheckbox_->setVisible(generatedType);
            }

            generateExampleMap();
        });

        add(components::extensions::toLabel("{Map Generation Type}:")).left();
        add(mapTypeSelectBox).fillX().row();
        add(mapTypeExample_).colspan(2).grow().row();
    }
}

void MapParametersTable::activateRandomMapType() {
    if (!mapTypesOptionsInitialized_) {
        return;
    }
    if (mapTypesOptionsValues_.empty()) {
        mapParameters_->type = gdx::Random::Default().random(logic::map::MapType::allValues());
    } else {
        mapParameters_->type = gdx::Random::Default().random(mapTypesOptionsValues_.toVector());
    }
}

void MapParametersTable::addWorldSizeTable() {
    auto rng = std::make_shared<gdx::Random>(
        models::ruleset::unique::GameContext().stateBasedRandom(
            "MapParametersTable.addWorldSizeTable",
            static_cast<std::int32_t>(gdx::currentTimeMillis())));

    if (mapGeneratedMainType_ == logic::map::MapGeneratedMainType::randomGenerated) {
        const std::vector<std::string> mapSizes = logic::map::MapSize::names();
        mapSizesOptionsValues_ = toOrderedSet(mapSizes);
        auto optionsTable = std::make_shared<MultiCheckboxTable>(
            "{Enabled World Sizes}",
            "NewGameWorldSizes",
            mapSizesOptionsValues_,
            [this, mapSizes, rng](const std::string&) {
                if (mapSizesOptionsValues_.empty()) {
                    mapParameters_->mapSize = logic::map::MapSize(rng->random(mapSizes));
                } else {
                    mapParameters_->mapSize =
                        logic::map::MapSize(rng->random(mapSizesOptionsValues_.toVector()));
                }
            });
        add(std::move(optionsTable)).colspan(2).grow().row();
    } else {
        std::vector<std::string> mapSizes = logic::map::MapSize::names();
        mapSizes.emplace_back(logic::map::MapSize::custom);
        worldSizeSelectBox_ = std::make_shared<components::widgets::TranslatedSelectBox>(
            mapSizes, mapParameters_->mapSize.name);
        components::input::onChange(*worldSizeSelectBox_, [this](gdx::ChangeEvent*) {
            updateWorldSizeTable();
            generateExampleMap();
        });

        addHexagonalSizeTable();
        addRectangularSizeTable();

        add(components::extensions::toLabel("{World Size}:")).left();
        add(worldSizeSelectBox_).fillX().row();
        add(customWorldSizeTable_).colspan(2).grow().row();

        updateWorldSizeTable();
    }
}

void MapParametersTable::addHexagonalSizeTable() {
    hexagonalSizeTable_->clearChildren();
    const int defaultRadius = mapParameters_->mapSize.radius;
    customMapSizeRadius =
        std::make_shared<components::widgets::UncivTextField::Integer>("Radius", defaultRadius);
    components::input::onChange(*customMapSizeRadius, [this](gdx::ChangeEvent*) {
        mapParameters_->mapSize =
            logic::map::MapSize(customMapSizeRadius->getIntValue().value_or(0));
        updateHexagonalWarnings();
    });
    hexWarningLabel_ = components::extensions::toLabel("", gdx::Color::RED);
    hexWarningLabel_->setWrap(true);
    hexagonalSizeTable_->add(components::extensions::toLabel("{Radius}:")).grow().left();
    hexagonalSizeTable_->add(customMapSizeRadius).right().row();
    hexagonalSizeTable_->add(hexWarningLabel_).fillX().colspan(2).row();
    updateHexagonalWarnings();
}

void MapParametersTable::updateHexagonalWarnings() {
    const int radius = customMapSizeRadius ? customMapSizeRadius->getIntValue().value_or(0) : 0;
    const int tiles = logic::map::HexMath::getNumberOfTilesInHexagon(radius);
    if (!hexWarningLabel_) {
        return;
    }
    hexWarningLabel_->setVisible(tiles >= LARGE_MAP_TILES);
    if (tiles >= VERY_LARGE_MAP_TILES) {
        hexWarningLabel_->setText(models::translations::tr(VERY_LARGE_MAP_WARNING));
    } else {
        hexWarningLabel_->setText(models::translations::tr(LARGE_MAP_WARNING));
    }
}

void MapParametersTable::addRectangularSizeTable() {
    rectangularSizeTable_->clearChildren();
    const int defaultWidth = mapParameters_->mapSize.width;
    customMapWidth =
        std::make_shared<components::widgets::UncivTextField::Integer>("Width", defaultWidth);
    const int defaultHeight = mapParameters_->mapSize.height;
    customMapHeight =
        std::make_shared<components::widgets::UncivTextField::Integer>("Height", defaultHeight);

    components::input::onChange(*customMapWidth, [this](gdx::ChangeEvent*) {
        mapParameters_->mapSize = logic::map::MapSize(
            customMapWidth->getIntValue().value_or(0),
            customMapHeight->getIntValue().value_or(0));
        updateRectangularWarnings();
    });
    components::input::onChange(*customMapHeight, [this](gdx::ChangeEvent*) {
        mapParameters_->mapSize = logic::map::MapSize(
            customMapWidth->getIntValue().value_or(0),
            customMapHeight->getIntValue().value_or(0));
        updateRectangularWarnings();
    });

    rectWarningLabel_ = components::extensions::toLabel("", gdx::Color::RED);
    rectWarningLabel_->setWrap(true);

    rectangularSizeTable_->defaults().pad(5.0f);
    rectangularSizeTable_->add(components::extensions::toLabel("{Width}:")).grow().left();
    rectangularSizeTable_->add(customMapWidth).right().row();
    rectangularSizeTable_->add(components::extensions::toLabel("{Height}:")).grow().left();
    rectangularSizeTable_->add(customMapHeight).right().row();
    rectangularSizeTable_->add(rectWarningLabel_).fillX().colspan(2).row();
    updateRectangularWarnings();
}

void MapParametersTable::updateRectangularWarnings() {
    const int widthVal = customMapWidth ? customMapWidth->getIntValue().value_or(0) : 0;
    const int heightVal = customMapHeight ? customMapHeight->getIntValue().value_or(0) : 0;
    const int tiles = widthVal * heightVal;
    if (!rectWarningLabel_) {
        return;
    }
    rectWarningLabel_->setVisible(tiles >= LARGE_MAP_TILES);
    if (tiles >= VERY_LARGE_MAP_TILES) {
        rectWarningLabel_->setText(models::translations::tr(VERY_LARGE_MAP_WARNING));
    } else {
        rectWarningLabel_->setText(models::translations::tr(LARGE_MAP_WARNING));
    }
}

void MapParametersTable::updateWorldSizeTable() {
    customWorldSizeTable_->clearChildren();

    const std::string selectedSize =
        (worldSizeSelectBox_ && worldSizeSelectBox_->getSelected().has_value())
            ? worldSizeSelectBox_->getSelected()->value
            : std::string();

    if ((mapParameters_->shape == logic::map::MapShape::hexagonal ||
         mapParameters_->shape == logic::map::MapShape::flatEarth) &&
        selectedSize == logic::map::MapSize::custom) {
        customWorldSizeTable_->add(hexagonalSizeTable_).grow().row();
    } else if (mapParameters_->shape == logic::map::MapShape::rectangular &&
               selectedSize == logic::map::MapSize::custom) {
        customWorldSizeTable_->add(rectangularSizeTable_).grow().row();
    } else {
        mapParameters_->mapSize = logic::map::MapSize(selectedSize);
    }

    if (sizeChangedCallback_) {
        sizeChangedCallback_();
    }
}

void MapParametersTable::addResourceSelectBox() {
    auto rng = std::make_shared<gdx::Random>(
        models::ruleset::unique::GameContext().stateBasedRandom(
            "MapParametersTable.addResourceSelectBox",
            static_cast<std::int32_t>(gdx::currentTimeMillis())));
    const std::vector<std::string> mapResources =
        logic::map::mapgenerator::MapResourceSettingUtil::activeLabels();

    if (mapGeneratedMainType_ == logic::map::MapGeneratedMainType::randomGenerated) {
        mapResourcesOptionsValues_ = toOrderedSet(mapResources);
        auto optionsTable = std::make_shared<MultiCheckboxTable>(
            "{Enabled Resource Settings}",
            "NewGameResourceSettings",
            mapResourcesOptionsValues_,
            [this, mapResources, rng](const std::string&) {
                if (mapResourcesOptionsValues_.empty()) {
                    mapParameters_->mapResources = rng->random(mapResources);
                } else {
                    mapParameters_->mapResources =
                        rng->random(mapResourcesOptionsValues_.toVector());
                }
            });
        add(std::move(optionsTable)).colspan(2).grow().row();
    } else {
        resourceSelectBox = std::make_shared<components::widgets::TranslatedSelectBox>(
            mapResources, mapParameters_->mapResources);

        components::input::onChange(*resourceSelectBox, [this](gdx::ChangeEvent*) {
            if (const auto sel = resourceSelectBox->getSelected(); sel.has_value()) {
                mapParameters_->mapResources = sel->value;
            }
        });

        if (forMapEditor_) {
            const std::string comment =
                "This is used for painting resources, not in map generator steps:";
            const float expectedWidth =
                resolveCurrentStageWidth(currentMapParametersHooks()) * 0.4f;
            auto label = std::make_shared<components::widgets::WrappableLabel>(
                comment, expectedWidth, gdx::Color::GOLD, 14);
            label->setAlignment(gdx::Align::center);
            label->setWrap(true);
            add(std::move(label)).colspan(2).row();
        }
        add(components::extensions::toLabel("{Resource Setting}:")).left();
        add(resourceSelectBox).fillX().row();
    }
}

void MapParametersTable::addMirrorSelectBox() {
    if (!forMapEditor_) {
        return;
    }

    // Only support these, as the rest seem buggy
    const std::vector<std::string> options = {
        logic::map::MirroringType::none,
        logic::map::MirroringType::leftright
    };

    mirrorSelectBox = std::make_shared<components::widgets::TranslatedSelectBox>(
        options, mapParameters_->mirroring);

    components::input::onChange(*mirrorSelectBox, [this](gdx::ChangeEvent*) {
        if (const auto sel = mirrorSelectBox->getSelected(); sel.has_value()) {
            mapParameters_->mirroring = sel->value;
        }
    });

    add(components::extensions::toLabel("{Mirroring Type}:")).left();
    add(mirrorSelectBox).fillX().row();
}

void MapParametersTable::addNoRuinsCheckbox(gdx::Table& target) {
    noRuinsCheckbox_ = components::extensions::toCheckBox(
        "No Ancient Ruins", mapParameters_->noRuins, [this](bool val) {
            mapParameters_->noRuins = val;
        });
    target.add(noRuinsCheckbox_).row();
}

void MapParametersTable::addNoNaturalWondersCheckbox(gdx::Table& target) {
    noNaturalWondersCheckbox_ = components::extensions::toCheckBox(
        "No Natural Wonders", mapParameters_->noNaturalWonders, [this](bool val) {
            mapParameters_->noNaturalWonders = val;
        });
    target.add(noNaturalWondersCheckbox_).row();
}

void MapParametersTable::addWorldWrapCheckbox(gdx::Table& target) {
    worldWrapCheckbox_ = components::extensions::toCheckBox(
        "World Wrap", mapParameters_->worldWrap, [this](bool val) {
            mapParameters_->worldWrap = val;
        });
    target.add(worldWrapCheckbox_).row();
}

void MapParametersTable::addStrategicBalanceCheckbox(gdx::Table& target) {
    strategicBalanceCheckbox_ = components::extensions::toCheckBox(
        "Strategic Balance", mapParameters_->strategicBalance, [this](bool val) {
            mapParameters_->strategicBalance = val;
        });
    target.add(strategicBalanceCheckbox_).row();
}

void MapParametersTable::addLegendaryStartCheckbox(gdx::Table& target) {
    legendaryStartCheckbox_ = components::extensions::toCheckBox(
        "Legendary Start", mapParameters_->legendaryStart, [this](bool val) {
            mapParameters_->legendaryStart = val;
        });
    target.add(legendaryStartCheckbox_).row();
}

void MapParametersTable::addWrappedCheckBoxes() {
    const std::string worldWrapWarning =
        "World wrap maps are very memory intensive - creating large world wrap maps on Android "
        "can lead to crashes!";

    if (mapGeneratedMainType_ == logic::map::MapGeneratedMainType::randomGenerated) {
        auto settingsIcon = images::ImageGetter::getImage("OtherIcons/Settings");
        if (settingsIcon) {
            settingsIcon->setSize(20.0f, 20.0f);
        }
        components::widgets::ExpanderTab::Config cfg;
        cfg.title = "{Other Settings}";
        cfg.icon = std::move(settingsIcon);
        cfg.persistenceID = "NewGameOtherSettings";
        cfg.startsOutOpened = false;
        cfg.initContent = [this, worldWrapWarning](gdx::Table& contentTable) {
            components::extensions::pad(contentTable.defaults(), 5.0f, 0.0f);
            addStrategicBalanceCheckbox(contentTable);
            addLegendaryStartCheckbox(contentTable);
            addNoRuinsCheckbox(contentTable);
            addNoNaturalWondersCheckbox(contentTable);
            addWorldWrapCheckbox(contentTable);
            auto warningLabel = components::extensions::toLabel(
                worldWrapWarning, gdx::Color::WHITE, 14);
            warningLabel->setWrap(true);
            contentTable.add(std::move(warningLabel)).colspan(2).fillX().row();
        };
        auto expander = std::make_shared<components::widgets::ExpanderTab>(std::move(cfg));
        add(std::move(expander)).pad(10.0f).padTop(10.0f).colspan(2).growX().row();
    } else {
        auto checkboxTable = std::make_shared<gdx::Table>();
        checkboxTable->defaults().left().pad(2.5f);
        addStrategicBalanceCheckbox(*checkboxTable);
        addLegendaryStartCheckbox(*checkboxTable);
        addNoRuinsCheckbox(*checkboxTable);
        addNoNaturalWondersCheckbox(*checkboxTable);
        addWorldWrapCheckbox(*checkboxTable);
        add(std::move(checkboxTable)).colspan(2).center().row();

        auto warningLabel = components::extensions::toLabel(
            worldWrapWarning, gdx::Color::WHITE, 14);
        warningLabel->setWrap(true);
        add(std::move(warningLabel)).colspan(2).fillX().row();
    }
}

void MapParametersTable::addAdvancedSettings() {
    auto settingsIcon = images::ImageGetter::getImage("OtherIcons/Settings");
    if (settingsIcon) {
        settingsIcon->setSize(20.0f, 20.0f);
    }
    components::widgets::ExpanderTab::Config cfg;
    cfg.title = "Advanced Settings";
    cfg.icon = std::move(settingsIcon);
    cfg.startsOutOpened = false;
    cfg.defaultPad = 0.0f;
    cfg.initContent = [this](gdx::Table& contentTable) {
        addAdvancedControls(contentTable);
    };
    auto expander = std::make_shared<components::widgets::ExpanderTab>(std::move(cfg));
    add(std::move(expander)).padTop(10.0f).colspan(2).growX().row();
}

void MapParametersTable::addAdvancedControls(gdx::Table& table) {
    table.defaults().pad(2.0f).padTop(10.0f);

    seedTextField_ = std::make_shared<components::widgets::UncivTextField::Numeric>(
        "RNG Seed", static_cast<double>(mapParameters_->seed), /*integerOnly=*/true);

    components::input::onChange(*seedTextField_, [this](gdx::ChangeEvent*) {
        const auto val = seedTextField_->getValue();
        mapParameters_->seed = val.has_value() ? static_cast<std::int64_t>(*val) : 0LL;
    });

    table.add(components::extensions::toLabel("RNG Seed")).left();
    table.add(seedTextField_).fillX().padBottom(10.0f).row();

    auto addSliderWithStep =
        [this, &table](const std::string& text,
                       std::function<float()> getValue,
                       float minVal,
                       float maxVal,
                       float step,
                       std::function<void(float)> onChangeFn)
        -> std::shared_ptr<components::widgets::UncivSlider> {
        auto slider = std::make_shared<components::widgets::UncivSlider>(
            minVal,
            maxVal,
            step,
            /*vertical=*/false,
            /*plusMinus=*/true,
            /*initial=*/getValue(),
            models::UncivSound::Slider,
            components::widgets::UncivSlider::TipType::Permanent,
            nullptr,
            [this, onChangeFn = std::move(onChangeFn)](float value) {
                if (onChangeFn) {
                    onChangeFn(value);
                }
                generateExampleMap();
            });
        table.add(components::extensions::toLabel(text)).left();
        table.add(slider).fillX().row();
        advancedSliders_.emplace_back(slider, std::move(getValue));
        return slider;
    };

    auto addSlider =
        [&addSliderWithStep](const std::string& text,
                             std::function<float()> getValue,
                             float minVal,
                             float maxVal,
                             std::function<void(float)> onChangeFn)
        -> std::shared_ptr<components::widgets::UncivSlider> {
        const float step = (maxVal - minVal) / 20.0f;
        return addSliderWithStep(text, std::move(getValue), minVal, maxVal, step, std::move(onChangeFn));
    };

    auto addTextButton = [&table](const std::string& text,
                                  bool shouldAddToTable,
                                  std::function<void(bool)> action) {
        auto button = components::extensions::toTextButton(text);
        components::input::onClick(*button, [action = std::move(action)]() {
            if (action) {
                action(true);
            }
        });
        if (shouldAddToTable) {
            table.add(std::move(button)).colspan(2).padTop(10.0f).row();
        }
    };

    auto addCheckBox = [&table](const std::string& text,
                                bool initialState,
                                std::function<void(bool)> action) {
        auto checkbox =
            components::extensions::toCheckBox(text, initialState, std::move(action));
        table.add(std::move(checkbox)).colspan(2).row();
    };

    if (forMapEditor_) {
        addCheckBox("Randomize seed", randomizeSeed, [this](bool val) {
            randomizeSeed = val;
        });
    }

    addSlider("Map Elevation",
              [this]() { return mapParameters_->elevationExponent; },
              0.6f, 0.8f,
              [this](float val) { mapParameters_->elevationExponent = val; });

    addSlider("Temperature intensity",
              [this]() { return mapParameters_->temperatureintensity; },
              0.4f, 0.8f,
              [this](float val) { mapParameters_->temperatureintensity = val; });

    addSliderWithStep("Temperature shift",
                      [this]() { return mapParameters_->temperatureShift; },
                      -0.4f, 0.4f, 0.1f,
                      [this](float val) { mapParameters_->temperatureShift = val; });

    if (forMapEditor_) {
        addSlider("Resource richness",
                  [this]() { return mapParameters_->resourceRichness; },
                  0.0f, 0.5f,
                  [this](float val) { mapParameters_->resourceRichness = val; });
    }

    addSlider("Vegetation richness",
              [this]() { return mapParameters_->vegetationRichness; },
              0.0f, 1.0f,
              [this](float val) { mapParameters_->vegetationRichness = val; });

    addSlider("Rare features richness",
              [this]() { return mapParameters_->rareFeaturesRichness; },
              0.0f, 0.5f,
              [this](float val) { mapParameters_->rareFeaturesRichness = val; });

    auto maxCoastSlider = addSlider(
        "Max Coast extension",
        [this]() { return static_cast<float>(mapParameters_->maxCoastExtension); },
        1.0f, 5.0f,
        [this](float val) { mapParameters_->maxCoastExtension = static_cast<int>(val); });
    maxCoastSlider->setStepSize(1.0f);

    auto biomeSizeSlider = addSlider(
        "Biome size",
        [this]() { return static_cast<float>(mapParameters_->tilesPerBiomeArea); },
        1.0f, 15.0f,
        [this](float val) { mapParameters_->tilesPerBiomeArea = static_cast<int>(val); });
    biomeSizeSlider->setStepSize(1.0f);

    addSlider("Water level",
              [this]() { return mapParameters_->waterThreshold; },
              -0.1f, 0.1f,
              [this](float val) { mapParameters_->waterThreshold = val; });

    addTextButton("Reset to defaults", true, [this](bool) {
        mapParameters_->resetAdvancedSettings();
        if (seedTextField_) {
            seedTextField_->setValue(static_cast<double>(mapParameters_->seed));
        }
        for (auto& [slider, getter] : advancedSliders_) {
            if (slider && getter) {
                slider->setValue(getter());
            }
        }
    });
}

} // namespace unciv::ui::screens::newgamescreen
