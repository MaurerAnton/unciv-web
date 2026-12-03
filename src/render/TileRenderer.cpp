#include "render/TileRenderer.hpp"

#include <cmath>

#include "game/ImageGetter.hpp"

namespace unciv {

namespace {

// Roughly what the Unciv tilesets use; close enough for a readable map when no
// image assets are present.
const SDL_Color kGrassland = makeColor(104, 154, 68);
const SDL_Color kPlains = makeColor(150, 165, 84);
// 872872cdf: the desert used to be a dull khaki that could be mistaken for
// plains from a distance; upstream repainted it the yellow it keeps ever after.
const SDL_Color kDesert = makeColor(255, 255, 102);
const SDL_Color kTundra = makeColor(150, 150, 140);
const SDL_Color kSnow = makeColor(230, 235, 240);
const SDL_Color kHills = makeColor(122, 122, 84);
const SDL_Color kMountains = makeColor(120, 110, 100);
const SDL_Color kCoast = makeColor(86, 143, 194);
const SDL_Color kOcean = makeColor(48, 96, 160);

const SDL_Color kDefaultNationPalette[] = {
    makeColor(80, 130, 220),
    makeColor(210, 80, 80),
    makeColor(90, 180, 110),
    makeColor(220, 170, 60),
    makeColor(160, 110, 210),
    makeColor(70, 190, 190)
};

constexpr int kNationPaletteSize = static_cast<int>(sizeof(kDefaultNationPalette) / sizeof(kDefaultNationPalette[0]));

const SDL_Color kSelectionColor = makeColor(255, 240, 0);
const SDL_Color kCityCenterColor = makeColor(245, 245, 245);
const SDL_Color kWorkedColor = makeColor(20, 20, 20);
const SDL_Color kRoadColor = makeColor(150, 140, 120);
// 52b2fa1ef: ground we have been to but cannot see right now fades towards
// black, not towards the sea behind the map, which left everything blueish.
const SDL_Color kFogColor = makeColor(0, 0, 0, 140);

SDL_Rect centeredRect(float centerX, float centerY, float fraction, float hexSize) {
    const float size = hexSize * fraction;
    if (size <= 0.0f) {
        return makeRect(static_cast<int>(centerX), static_cast<int>(centerY), 1, 1);
    }
    return makeRect(static_cast<int>(centerX - size * 0.5f), static_cast<int>(centerY - size * 0.5f),
                    static_cast<int>(size), static_cast<int>(size));
}

} // namespace

TileRenderer::TileRenderer(Renderer& renderer) : renderer_(renderer) {
}

void TileRenderer::setAssetRoot(const std::string& root) {
    assetRoot_ = root;
}

const std::string& TileRenderer::assetRoot() const {
    return assetRoot_;
}

void TileRenderer::setNationColor(int owner, const SDL_Color& color) {
    nationColors_[owner] = color;
}

SDL_Color TileRenderer::nationColor(int owner) const {
    const auto it = nationColors_.find(owner);
    if (it != nationColors_.end()) {
        return it->second;
    }
    if (owner < 0) {
        return kRoadColor;
    }
    return kDefaultNationPalette[owner % kNationPaletteSize];
}

// ------------------------------------------------------------------ geometry

float TileRenderer::tileWidth(float hexSize) {
    return std::sqrt(3.0f) * hexSize;
}

float TileRenderer::tileHeight(float hexSize) {
    return 2.0f * hexSize;
}

SDL_Rect TileRenderer::tileBounds(float worldX, float worldY, float hexSize) {
    const int width = static_cast<int>(tileWidth(hexSize));
    const int height = static_cast<int>(tileHeight(hexSize));
    return makeRect(static_cast<int>(worldX - width * 0.5f), static_cast<int>(worldY - height * 0.5f),
                    width, height);
}

std::array<SDL_Point, 7> TileRenderer::hexagonCorners(float centerX, float centerY, float hexSize) {
    std::array<SDL_Point, 7> corners{};
    // Pointy-top layout: corner k sits at 60*k - 30 degrees.
    for (int i = 0; i < 6; ++i) {
        const float angle = static_cast<float>(3.14159265358979) / 180.0f * (60.0f * static_cast<float>(i) - 30.0f);
        corners[static_cast<std::size_t>(i)].x = static_cast<int>(centerX + hexSize * std::cos(angle));
        corners[static_cast<std::size_t>(i)].y = static_cast<int>(centerY + hexSize * std::sin(angle));
    }
    // Repeat the first corner so the outline closes.
    corners[6] = corners[0];
    return corners;
}

// ------------------------------------------------------------------- drawing

void TileRenderer::fillHexagon(float centerX, float centerY, float hexSize, const SDL_Color& color) {
    SDL_Renderer* sdl = renderer_.sdlRenderer();
    if (sdl == nullptr || hexSize <= 0.0f) {
        return;
    }
    if (!renderer_.setDrawColor(color)) {
        return;
    }

    // SDL has no polygon fill: the hexagon is filled with one horizontal line
    // per pixel row. Half width is constant between the two "shoulders"
    // (|dy| <= radius/2) and shrinks linearly towards the tips.
    const float maxExtent = std::sqrt(3.0f) * 0.5f * hexSize;
    const int rowFrom = static_cast<int>(centerY - hexSize);
    const int rowTo = static_cast<int>(centerY + hexSize);
    for (int y = rowFrom; y <= rowTo; ++y) {
        const float distance = std::fabs(static_cast<float>(y) - centerY);
        float scale = 2.0f - 2.0f * distance / hexSize;
        if (scale > 1.0f) {
            scale = 1.0f;
        }
        if (scale <= 0.0f) {
            continue;
        }
        const int halfWidth = static_cast<int>(maxExtent * scale);
        if (halfWidth <= 0) {
            continue;
        }
        SDL_RenderDrawLine(sdl, static_cast<int>(centerX) - halfWidth, y,
                           static_cast<int>(centerX) + halfWidth, y);
    }
}

void TileRenderer::drawHexagonOutline(float centerX, float centerY, float hexSize, const SDL_Color& color) {
    if (hexSize <= 0.0f) {
        return;
    }
    const std::array<SDL_Point, 7> corners = hexagonCorners(centerX, centerY, hexSize);
    renderer_.drawLines(corners.data(), static_cast<int>(corners.size()), color);
}

void TileRenderer::drawOwnerBorder(float centerX, float centerY, float hexSize, int owner) {
    if (owner < 0) {
        return;
    }
    drawHexagonOutline(centerX, centerY, hexSize, nationColor(owner));
}

void TileRenderer::drawSelectionBorder(float centerX, float centerY, float hexSize) {
    drawHexagonOutline(centerX, centerY, hexSize, kSelectionColor);
}

void TileRenderer::drawFog(float centerX, float centerY, float hexSize) {
    fillHexagon(centerX, centerY, hexSize, kFogColor);
}

void TileRenderer::drawTerrain(TerrainType terrain, float worldX, float worldY, float hexSize) {
    TileVisual tile;
    tile.terrain = terrain;
    drawTile(tile, worldX, worldY, hexSize);
}

void TileRenderer::drawTile(const TileVisual& tile, float worldX, float worldY, float hexSize) {
    if (hexSize <= 0.0f || !renderer_.isInitialized()) {
        return;
    }

    drawTerrainLayer(tile, worldX, worldY, hexSize);
    drawFeatureLayer(tile, worldX, worldY, hexSize);
    drawResourceLayer(tile, worldX, worldY, hexSize);
    drawImprovementLayer(tile, worldX, worldY, hexSize);
    drawOverlayLayer(tile, worldX, worldY, hexSize);
}

void TileRenderer::drawTerrainLayer(const TileVisual& tile, float worldX, float worldY, float hexSize) {
    std::string image = tile.terrainImage;
    if (image.empty() && !assetRoot_.empty()) {
        image = unciv::game::ImageGetter::getTerrainImage(terrainName(tile.terrain));
    }
    if (!tryDrawImage(image, tileBounds(worldX, worldY, hexSize))) {
        fillHexagon(worldX, worldY, hexSize, terrainColor(tile.terrain));
    }
    // Always keep the cell outline so neighbouring tiles stay distinguishable.
    drawHexagonOutline(worldX, worldY, hexSize, makeColor(0, 0, 0, 90));
}

void TileRenderer::drawFeatureLayer(const TileVisual& tile, float worldX, float worldY, float hexSize) {
    if (tile.feature == FeatureType::NONE) {
        return;
    }

    std::string image = tile.featureImage;
    if (image.empty() && !assetRoot_.empty()) {
        image = unciv::game::ImageGetter::getFeatureImage(featureName(tile.feature));
    }
    if (!tryDrawImage(image, centeredRect(worldX, worldY, 0.7f, hexSize))) {
        fillHexagon(worldX, worldY, hexSize * 0.7f, featureColor(tile.feature));
    }
}

void TileRenderer::drawResourceLayer(const TileVisual& tile, float worldX, float worldY, float hexSize) {
    if (tile.resource == ResourceType::NONE || !tile.resourceRevealed) {
        return;
    }

    const SDL_Rect destination = makeRect(static_cast<int>(worldX - hexSize * 0.2f),
                                          static_cast<int>(worldY + hexSize * 0.25f),
                                          static_cast<int>(hexSize * 0.4f),
                                          static_cast<int>(hexSize * 0.4f));
    std::string image = tile.resourceImage;
    if (image.empty() && !assetRoot_.empty()) {
        image = unciv::game::ImageGetter::getResourceImage(resourceName(tile.resource));
    }
    if (!tryDrawImage(image, destination)) {
        renderer_.drawRect(destination, resourceColor(tile.resource), true);
    }
}

void TileRenderer::drawImprovementLayer(const TileVisual& tile, float worldX, float worldY, float hexSize) {
    if (tile.improvement == ImprovementType::NONE) {
        return;
    }

    // Improvements are drawn as a small marker in the lower part of the cell -
    // the SDL stand-in for the improvement icon TileGroup overlays.
    const SDL_Rect destination = centeredRect(worldX, worldY + hexSize * 0.45f, 0.35f, hexSize);
    renderer_.drawRect(destination, makeColor(230, 220, 190), true);
    renderer_.drawRect(destination, makeColor(40, 40, 40), false);

    if (tile.hasRoad || tile.hasRailroad) {
        const SDL_Rect road = makeRect(static_cast<int>(worldX - hexSize * 0.5f),
                                       static_cast<int>(worldY - 1.0f),
                                       static_cast<int>(hexSize), 2);
        renderer_.drawRect(road, kRoadColor, true);
    }
}

void TileRenderer::drawOverlayLayer(const TileVisual& tile, float worldX, float worldY, float hexSize) {
    if (tile.owner >= 0) {
        drawOwnerBorder(worldX, worldY, hexSize, tile.owner);
    }

    if (tile.worked) {
        const SDL_Rect marker = centeredRect(worldX, worldY - hexSize * 0.55f, 0.18f, hexSize);
        renderer_.drawRect(marker, kWorkedColor, true);
    }

    if (tile.cityCenter) {
        const SDL_Rect center = centeredRect(worldX, worldY, 0.45f, hexSize);
        renderer_.drawRect(center, kCityCenterColor, true);
        renderer_.drawRect(center, makeColor(30, 30, 30), false);
    }

    if (tile.selected) {
        drawSelectionBorder(worldX, worldY, hexSize);
    }

    if (tile.fogged) {
        drawFog(worldX, worldY, hexSize);
    }
}

bool TileRenderer::tryDrawImage(const std::string& relativePath, const SDL_Rect& destination) {
    if (relativePath.empty() || assetRoot_.empty()) {
        return false;
    }

    const std::string fullPath = assetRoot_ + relativePath;
    SDL_Texture* texture = renderer_.loadTexture(fullPath);
    if (texture == nullptr) {
        return false;
    }
    return renderer_.drawTexture(texture, destination);
}

// ------------------------------------------------------------------ palettes

SDL_Color TileRenderer::terrainColor(TerrainType terrain) {
    switch (terrain) {
        case TerrainType::GRASSLAND:
            return kGrassland;
        case TerrainType::PLAINS:
            return kPlains;
        case TerrainType::DESERT:
            return kDesert;
        case TerrainType::TUNDRA:
            return kTundra;
        case TerrainType::SNOW:
            return kSnow;
        case TerrainType::HILLS:
            return kHills;
        case TerrainType::MOUNTAINS:
            return kMountains;
        case TerrainType::COAST:
            return kCoast;
        case TerrainType::OCEAN:
        default:
            return kOcean;
    }
}

SDL_Color TileRenderer::featureColor(FeatureType feature) {
    switch (feature) {
        case FeatureType::FOREST:
        case FeatureType::JUNGLE:
            return makeColor(34, 92, 42);
        case FeatureType::MARSH:
            return makeColor(84, 108, 66);
        case FeatureType::OASIS:
            return makeColor(120, 190, 130);
        case FeatureType::FLOOD_PLAINS:
            return makeColor(170, 175, 120);
        case FeatureType::ICE:
            return makeColor(224, 240, 250);
        case FeatureType::ATOLL:
            return makeColor(120, 180, 200);
        case FeatureType::NONE:
        default:
            return makeColor(0, 0, 0, 0);
    }
}

SDL_Color TileRenderer::resourceColor(ResourceType resource) {
    switch (resource) {
        case ResourceType::WHEAT:
        case ResourceType::BANANAS:
            return makeColor(226, 200, 90);
        case ResourceType::CATTLE:
        case ResourceType::SHEEP:
        case ResourceType::DEER:
            return makeColor(210, 170, 140);
        case ResourceType::FISH:
            return makeColor(120, 200, 220);
        case ResourceType::STONE:
        case ResourceType::MARBLE:
            return makeColor(180, 180, 180);
        case ResourceType::GOLD:
        case ResourceType::SILVER:
            return makeColor(225, 200, 90);
        case ResourceType::GEMS:
            return makeColor(120, 200, 220);
        case ResourceType::HORSES:
        case ResourceType::IRON:
            return makeColor(140, 140, 150);
        case ResourceType::COAL:
        case ResourceType::OIL:
            return makeColor(60, 60, 70);
        case ResourceType::ALUMINUM:
        case ResourceType::URANIUM:
            return makeColor(110, 200, 130);
        case ResourceType::SILK:
        case ResourceType::COTTON:
        case ResourceType::DYES:
        case ResourceType::FURS:
        case ResourceType::IVORY:
        case ResourceType::INCENSE:
        case ResourceType::SPICES:
        case ResourceType::SUGAR:
        case ResourceType::WINE:
        case ResourceType::PORCELAIN:
            return makeColor(190, 120, 190);
        case ResourceType::NONE:
        default:
            return makeColor(0, 0, 0, 0);
    }
}

const char* TileRenderer::terrainName(TerrainType terrain) {
    switch (terrain) {
        case TerrainType::OCEAN:
            return "Ocean";
        case TerrainType::COAST:
            return "Coast";
        case TerrainType::GRASSLAND:
            return "Grassland";
        case TerrainType::PLAINS:
            return "Plains";
        case TerrainType::DESERT:
            return "Desert";
        case TerrainType::TUNDRA:
            return "Tundra";
        case TerrainType::SNOW:
            return "Snow";
        case TerrainType::HILLS:
            return "Hills";
        case TerrainType::MOUNTAINS:
            return "Mountains";
        default:
            return "Unknown";
    }
}

const char* TileRenderer::featureName(FeatureType feature) {
    switch (feature) {
        case FeatureType::FOREST:
            return "Forest";
        case FeatureType::JUNGLE:
            return "Jungle";
        case FeatureType::MARSH:
            return "Marsh";
        case FeatureType::OASIS:
            return "Oasis";
        case FeatureType::FLOOD_PLAINS:
            return "Flood plains";
        case FeatureType::ICE:
            return "Ice";
        case FeatureType::ATOLL:
            return "Atoll";
        case FeatureType::NONE:
        default:
            return "";
    }
}

const char* TileRenderer::resourceName(ResourceType resource) {
    switch (resource) {
        case ResourceType::WHEAT:
            return "Wheat";
        case ResourceType::CATTLE:
            return "Cattle";
        case ResourceType::SHEEP:
            return "Sheep";
        case ResourceType::DEER:
            return "Deer";
        case ResourceType::BANANAS:
            return "Bananas";
        case ResourceType::FISH:
            return "Fish";
        case ResourceType::STONE:
            return "Stone";
        case ResourceType::SILK:
            return "Silk";
        case ResourceType::COTTON:
            return "Cotton";
        case ResourceType::DYES:
            return "Dyes";
        case ResourceType::FURS:
            return "Furs";
        case ResourceType::IVORY:
            return "Ivory";
        case ResourceType::INCENSE:
            return "Incense";
        case ResourceType::MARBLE:
            return "Marble";
        case ResourceType::GOLD:
            return "Gold";
        case ResourceType::SILVER:
            return "Silver";
        case ResourceType::GEMS:
            return "Gems";
        case ResourceType::SPICES:
            return "Spices";
        case ResourceType::SUGAR:
            return "Sugar";
        case ResourceType::WINE:
            return "Wine";
        case ResourceType::PORCELAIN:
            return "Porcelain";
        case ResourceType::HORSES:
            return "Horses";
        case ResourceType::IRON:
            return "Iron";
        case ResourceType::COAL:
            return "Coal";
        case ResourceType::OIL:
            return "Oil";
        case ResourceType::ALUMINUM:
            return "Aluminum";
        case ResourceType::URANIUM:
            return "Uranium";
        case ResourceType::NONE:
        default:
            return "";
    }
}

const char* TileRenderer::improvementName(ImprovementType improvement) {
    switch (improvement) {
        case ImprovementType::FARM:
            return "Farm";
        case ImprovementType::MINE:
            return "Mine";
        case ImprovementType::LUMBER_MILL:
            return "Lumber mill";
        case ImprovementType::PASTURE:
            return "Pasture";
        case ImprovementType::PLANTATION:
            return "Plantation";
        case ImprovementType::CAMP:
            return "Camp";
        case ImprovementType::QUARRY:
            return "Quarry";
        case ImprovementType::TRADING_POST:
            return "Trading post";
        case ImprovementType::ROAD:
            return "Road";
        case ImprovementType::RAILROAD:
            return "Railroad";
        case ImprovementType::FORT:
            return "Fort";
        case ImprovementType::CITADEL:
            return "Citadel";
        case ImprovementType::ACADEMY:
            return "Academy";
        case ImprovementType::CUSTOMS_HOUSE:
            return "Customs house";
        case ImprovementType::MANUFACTORY:
            return "Manufactory";
        case ImprovementType::LANDMARK:
            return "Landmark";
        case ImprovementType::NONE:
        default:
            return "";
    }
}

} // namespace unciv
