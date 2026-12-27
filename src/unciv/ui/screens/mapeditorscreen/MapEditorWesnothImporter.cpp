#include "unciv/ui/screens/mapeditorscreen/MapEditorWesnothImporter.hpp"

#include "gdx/Gdx.hpp"
#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/UncivExceptions.hpp"
#include "unciv/logic/files/FileChooser.hpp"
#include "unciv/logic/files/UncivFiles.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/MapParameters.hpp"
#include "unciv/logic/map/MapSize.hpp"
#include "unciv/models/metadata/BaseRuleset.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/tile/TerrainType.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/ui/popups/ToastPopup.hpp"
#include "unciv/ui/screens/mapeditorscreen/MapEditorScreen.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <exception>
#include <mutex>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace unciv::ui::screens::mapeditorscreen {

namespace {

bool isAsciiDigit(char ch) noexcept {
    return ch >= '0' && ch <= '9';
}

bool isPrefixChar(char ch) noexcept {
    return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || isAsciiDigit(ch) || ch == '_';
}

bool isLayerStartChar(char ch) noexcept {
    return (ch >= 'A' && ch <= 'Z') || ch == '_';
}

bool isLayerTailChar(char ch) noexcept {
    return (ch >= 'a' && ch <= 'z') || ch == '\\' || ch == '|' || ch == '/';
}

/** Validates a Wesnoth TerrainCodesWML layer token matching `[A-Z_][a-z\\|/]{1,3}`. */
bool isValidLayerCode(std::string_view token) noexcept {
    if (token.size() < 2 || token.size() > 4) {
        return false;
    }
    if (!isLayerStartChar(token[0])) {
        return false;
    }
    for (std::size_t i = 1; i < token.size(); ++i) {
        if (!isLayerTailChar(token[i])) {
            return false;
        }
    }
    return true;
}

/** Splits [line] on ',' preserving empty elements (mirroring Kotlin `String.split(',')`). */
std::vector<std::string> splitCommas(std::string_view line) {
    std::vector<std::string> parts;
    std::size_t start = 0;
    while (true) {
        const std::size_t comma = line.find(',', start);
        if (comma == std::string_view::npos) {
            parts.emplace_back(line.substr(start));
            break;
        }
        parts.emplace_back(line.substr(start, comma - start));
        start = comma + 1;
    }
    return parts;
}

} // namespace

std::optional<gdx::FileHandle> MapEditorWesnothImporter::lastFileFolder = std::nullopt;

struct MapEditorWesnothImporter::State {
    MapEditorScreen& editorScreen;
    std::mutex mutex;
    const models::ruleset::Ruleset* cachedRuleset = nullptr;
    utils::Job importJob;
    std::unordered_set<std::string> ignoreLines{"usage=map", "border_size=1"};

    bool translationCodesLoaded = false;
    gdx::OrderedMap<std::string, std::vector<std::string>> translationCodes;

    bool fallbackLoaded = false;
    std::vector<std::string> fallback;

    explicit State(MapEditorScreen& screen) : editorScreen(screen) {}

    const models::ruleset::Ruleset& getRuleset() {
        std::lock_guard<std::mutex> lock(mutex);
        if (cachedRuleset == nullptr) {
            cachedRuleset = models::ruleset::RulesetCache::instance().get(
                models::metadata::fullName(models::metadata::BaseRuleset::Civ_V_GnK));
            if (cachedRuleset == nullptr) {
                throw std::logic_error("Civ V - Gods & Kings base ruleset is not loaded");
            }
        }
        return *cachedRuleset;
    }

    const gdx::OrderedMap<std::string, std::vector<std::string>>& getTranslationCodes() {
        std::lock_guard<std::mutex> lock(mutex);
        if (!translationCodesLoaded) {
            gdx::FileHandle mappingFile;
            if (UncivGame::isCurrentInitialized() && UncivGame::current().isFilesInitialized()) {
                mappingFile = UncivGame::current().files->getLocalFile(
                    "jsons/WesnothImportMappings.json");
            } else if (gdx::Gdx::isInitialized()) {
                mappingFile = gdx::Gdx::files().internal("jsons/WesnothImportMappings.json");
            } else {
                mappingFile = gdx::FileHandle("jsons/WesnothImportMappings.json");
            }
            translationCodes =
                unciv::json::json().fromJson<gdx::OrderedMap<std::string, std::vector<std::string>>>(
                    mappingFile);
            translationCodesLoaded = true;
        }
        return translationCodes;
    }

    // The json must define a fallback that includes a BaseTerrain to ensure we can always find
    // a BaseTerrain.
    const std::vector<std::string>& getFallback() {
        const auto& codes = getTranslationCodes();
        std::lock_guard<std::mutex> lock(mutex);
        if (!fallbackLoaded) {
            if (const auto* ptr = codes.getPtr("fallback")) {
                fallback = *ptr;
            } else {
                fallback = {std::string(Constants::grassland)};
            }
            fallbackLoaded = true;
        }
        return fallback;
    }

    void cancelJob() {
        utils::Job jobToCancel;
        {
            std::lock_guard<std::mutex> lock(mutex);
            jobToCancel = std::move(importJob);
            importJob = utils::Job{};
        }
        if (jobToCancel.isValid()) {
            jobToCancel.cancel();
        }
    }

    void setJob(utils::Job newJob) {
        std::lock_guard<std::mutex> lock(mutex);
        importJob = std::move(newJob);
    }
};

MapEditorWesnothImporter::MapEditorWesnothImporter(MapEditorScreen& editorScreen)
    : state_(std::make_shared<State>(editorScreen)) {}

void MapEditorWesnothImporter::dispose() {
    if (state_) {
        state_->cancelJob();
    }
}

void MapEditorWesnothImporter::onImportButtonClicked() {
    if (!state_) {
        return;
    }
    auto state = state_;
    state->editorScreen.askIfDirtyForLoad([state]() { openFileDialog(state); });
}

logic::map::TileMap MapEditorWesnothImporter::parse(const std::string& mapData) const {
    return parseWithState(state_, mapData);
}

void MapEditorWesnothImporter::openFileDialog(const std::shared_ptr<State>& state) {
    auto chooser = logic::files::FileChooser::createLoadDialog(
        state->editorScreen.getStage(),
        std::string("Choose a Wesnoth map file"),
        lastFileFolder,
        [state](bool success, const gdx::FileHandle& file) {
            if (!success) {
                return;
            }
            startImport(state, file);
            lastFileFolder = file.parent();
        });
    chooser->setFilter(logic::files::FileChooser::createExtensionFilter({"map"}));
    chooser->open();
}

void MapEditorWesnothImporter::startImport(const std::shared_ptr<State>& state,
                                           const gdx::FileHandle& file) {
    state->cancelJob();
    utils::Job job = utils::Concurrency::run(
        std::string_view("Map import"),
        [state, file]() {
            try {
                const std::string mapData = file.readString("UTF-8");
                auto map = std::make_shared<logic::map::TileMap>(parseWithState(state, mapData));
                utils::Concurrency::runOnGLThread([state, map]() {
                    state->editorScreen.loadMap(std::move(*map));
                });
            } catch (const logic::UncivShowableException& ex) {
                utils::Log::error("Could not load map", ex);
                utils::Concurrency::runOnGLThread([state, msg = ex.message()]() {
                    popups::ToastPopup::create(msg, state->editorScreen.getStage(), 4000);
                });
            } catch (const std::exception& ex) {
                utils::Log::error("Could not load map", ex);
                utils::Concurrency::runOnGLThread([state]() {
                    popups::ToastPopup::create(
                        "Could not load map!", state->editorScreen.getStage());
                });
            } catch (...) {
                utils::Log::error("Could not load map");
                utils::Concurrency::runOnGLThread([state]() {
                    popups::ToastPopup::create(
                        "Could not load map!", state->editorScreen.getStage());
                });
            }
        });
    state->setJob(std::move(job));
}

logic::map::TileMap MapEditorWesnothImporter::parseWithState(const std::shared_ptr<State>& state,
                                                             const std::string& mapData) {
    // First determine map dimensions. Skip optional header lines and blank lines.
    // Wesnoth maps have a non-playable 1-hex border - exclude it.
    std::vector<std::string> lines;
    for (const std::string& rawLine : gdx::str::lines(mapData)) {
        if (!gdx::str::isBlank(rawLine) && state->ignoreLines.count(rawLine) == 0) {
            lines.push_back(rawLine);
        }
    }

    const int height = static_cast<int>(lines.size()) - 1;
    const int width = (height <= 0) ? 0 : static_cast<int>(splitCommas(lines[0]).size()) - 2;
    if (width <= 0) {
        throw logic::UncivShowableException("That map is invalid!");
    }

    const models::ruleset::Ruleset& ruleset = state->getRuleset();
    logic::map::TileMap map(width, height, ruleset, false);
    map.mapParameters.type = logic::map::MapType::empty;
    map.mapParameters.shape = logic::map::MapShape::rectangular;
    map.mapParameters.mapSize = logic::map::MapSize(width, height);

    const int colOffset = 1 + width / 2;
    const int rowOffset = height / 2;
    for (int row = 0; row < static_cast<int>(lines.size()); ++row) {
        const std::vector<std::string> cells = splitCommas(lines[static_cast<std::size_t>(row)]);
        for (int column = 0; column < static_cast<int>(cells.size()); ++column) {
            const int effectiveRow = rowOffset - row + column % 2;
            const logic::map::HexCoord pos =
                logic::map::HexMath::getTileCoordsFromColumnRow(column - colOffset, effectiveRow);
            if (!map.contains(pos)) {
                continue;
            }
            paintFromWesnothCode(
                state, map[pos], gdx::str::trim(cells[static_cast<std::size_t>(column)]), map);
        }
    }

    return map;
}

std::optional<MapEditorWesnothImporter::ParsedTerrainCode>
MapEditorWesnothImporter::matchTerrainCode(std::string_view cellCode) {
    // Exact grammar matching:
    // ^(((?<start>\d+)|[A-Za-z\d_]+) )*(?<base>[A-Z_][a-z\\|/]{1,3})(\^(?<layer>[A-Z_][a-z\\|/]{1,3}))?$
    std::optional<std::string> start;
    std::size_t pos = 0;

    while (true) {
        const std::size_t spacePos = cellCode.find(' ', pos);
        if (spacePos == std::string_view::npos) {
            break;
        }
        const std::string_view prefix = cellCode.substr(pos, spacePos - pos);
        if (prefix.empty()) {
            return std::nullopt;
        }
        bool allDigits = true;
        for (char ch : prefix) {
            if (!isPrefixChar(ch)) {
                return std::nullopt;
            }
            if (!isAsciiDigit(ch)) {
                allDigits = false;
            }
        }
        if (allDigits) {
            start = std::string(prefix);
        }
        pos = spacePos + 1;
    }

    const std::string_view terrainPart = cellCode.substr(pos);
    const std::size_t caretPos = terrainPart.find('^');
    std::string_view basePart;
    std::optional<std::string> layerPart;

    if (caretPos == std::string_view::npos) {
        basePart = terrainPart;
    } else {
        basePart = terrainPart.substr(0, caretPos);
        const std::string_view rawLayer = terrainPart.substr(caretPos + 1);
        if (!isValidLayerCode(rawLayer)) {
            return std::nullopt;
        }
        layerPart = std::string(rawLayer);
    }

    if (!isValidLayerCode(basePart)) {
        return std::nullopt;
    }

    ParsedTerrainCode result;
    result.start = std::move(start);
    result.base = std::string(basePart);
    result.layer = std::move(layerPart);
    return result;
}

void MapEditorWesnothImporter::paintFromWesnothCode(const std::shared_ptr<State>& state,
                                                    logic::map::tile::Tile& tile,
                                                    const std::string& cellCode,
                                                    logic::map::TileMap& map) {
    // See https://wiki.wesnoth.org/TerrainCodesWML
    const auto matched = matchTerrainCode(cellCode);
    if (!matched.has_value()) {
        throw logic::UncivShowableException(
            "{That map is invalid!}\n{(\""
            "[" + cellCode + "]\" does not conform to TerrainCodesWML)}");
    }

    const models::ruleset::Ruleset& ruleset = state->getRuleset();

    // Build candidate ruleset element names in priority order: base, optional layer, fallback.
    std::vector<std::string> allStrings = translateTerrainWML(state, matched->base);
    if (matched->layer.has_value()) {
        const auto layerStrings = translateTerrainWML(state, matched->layer);
        allStrings.insert(allStrings.end(), layerStrings.begin(), layerStrings.end());
    }
    const auto& fallbackStrings = state->getFallback();
    allStrings.insert(allStrings.end(), fallbackStrings.begin(), fallbackStrings.end());

    struct CandidateObject {
        const models::ruleset::tile::Terrain* terrain = nullptr;
        const models::ruleset::tile::TileImprovement* improvement = nullptr;
    };

    std::vector<CandidateObject> allObjects;
    allObjects.reserve(allStrings.size());
    for (const std::string& token : allStrings) {
        if (const auto* imp = ruleset.tileImprovements.getPtr(token)) {
            allObjects.push_back(CandidateObject{nullptr, imp});
        } else if (const auto* terrain = ruleset.terrains.getPtr(token)) {
            allObjects.push_back(CandidateObject{terrain, nullptr});
        }
    }

    // Ensure Hills are always ordered before other features (preserving relative order otherwise).
    std::stable_sort(allObjects.begin(),
                     allObjects.end(),
                     [](const CandidateObject& a, const CandidateObject& b) {
                         const bool aNotHill =
                             (a.terrain != nullptr) ? !a.terrain->isHill() : true;
                         const bool bNotHill =
                             (b.terrain != nullptr) ? !b.terrain->isHill() : true;
                         return !aNotHill && bNotHill;
                     });

    // BaseTerrain is simply the first base-terrain candidate.
    bool foundBaseTerrain = false;
    for (const auto& obj : allObjects) {
        if (obj.terrain != nullptr && models::ruleset::tile::isBaseTerrain(obj.terrain->type)) {
            tile.baseTerrain = obj.terrain->name;
            foundBaseTerrain = true;
            break;
        }
    }
    if (!foundBaseTerrain) {
        throw logic::UncivShowableException("That map is invalid!");
    }

    // Terrain features are all valid candidates in order, with duplicates removed.
    std::vector<std::string> features;
    std::unordered_set<std::string> seenFeatures;
    for (const auto& obj : allObjects) {
        if (obj.terrain != nullptr &&
            obj.terrain->type == models::ruleset::tile::TerrainType::TerrainFeature) {
            if (seenFeatures.insert(obj.terrain->name).second) {
                features.push_back(obj.terrain->name);
            }
        }
    }
    if (!features.empty()) {
        tile.setTerrainTransients(); // Ensure baseTerrainObject is initialized before setTerrainFeatures
        tile.setTerrainFeatures(std::move(features));
    }

    // Optional improvement (mainly Wesnoth Villages -> Ancient ruins).
    for (const auto& obj : allObjects) {
        if (obj.improvement != nullptr) {
            tile.improvement = obj.improvement->name;
            break;
        }
    }

    // If a numeric side prefix is present, register an "Any" (Spectator) starting location.
    if (!matched->start.has_value()) {
        return;
    }
    map.addStartingLocation(Constants::spectator, tile);
}

std::vector<std::string> MapEditorWesnothImporter::translateTerrainWML(
    const std::shared_ptr<State>& state,
    const std::optional<std::string>& code) {
    std::vector<std::string> result;
    if (!code.has_value() || code->empty()) {
        return result;
    }
    const auto& codes = state->getTranslationCodes();
    for (std::size_t length = code->size(); length >= 1; --length) {
        if (const auto* hits = codes.getPtr(code->substr(0, length))) {
            result.insert(result.end(), hits->begin(), hits->end());
        }
    }
    return result;
}

} // namespace unciv::ui::screens::mapeditorscreen
