#pragma once

// TileRenderer - replaces com.unciv.ui.tilegroups.TileGroup and its subclasses
// (WorldTileGroup, CityTileGroup, ...). Those are libGDX Groups stacking one
// Actor per tile layer - terrain image, feature overlay, resource icon,
// improvement, nation border sprites, worked marker, fog/highlight - which are
// then positioned inside a hexagonal cell. Here each layer is one SDL draw call
// issued at a world position; the class deliberately only knows primitive tile
// data (enums + ints + strings) so it stays usable without the game logic.

#include <array>
#include <string>
#include <unordered_map>

#include <SDL.h>

#include "models/Enums.hpp"
#include "render/Renderer.hpp"

namespace unciv {

// Plain description of what a single tile should look like. Maps 1:1 onto the
// fields TileGroup reads when it rebuilds its actors.
struct TileVisual {
    TerrainType terrain = TerrainType::OCEAN;
    FeatureType feature = FeatureType::NONE;
    ResourceType resource = ResourceType::NONE;
    ImprovementType improvement = ImprovementType::NONE;

    int owner = -1;             // negative index = neutral / unowned
    bool resourceRevealed = true;
    bool worked = false;        // worked by a nearby city
    bool cityCenter = false;
    bool hasRoad = false;
    bool hasRailroad = false;
    bool selected = false;
    bool fogged = false;        // not currently visible -> drawn dimmed

    // Optional explicit texture paths (relative to the asset root). Empty means
    // the renderer derives the name from the enum above.
    std::string terrainImage;
    std::string featureImage;
    std::string resourceImage;
};

class TileRenderer {
public:
    explicit TileRenderer(Renderer& renderer);

    // Assets live below this prefix, e.g. "data/images/" - combined with the
    // names ImageGetter builds ("TerrainIcons/Grassland.png").
    void setAssetRoot(const std::string& root);
    const std::string& assetRoot() const;

    // Per-nation border/search colours; anything unregistered falls back to a
    // small default palette keyed by the civ index.
    void setNationColor(int owner, const SDL_Color& color);
    SDL_Color nationColor(int owner) const;

    // ------------------------------------------------------------- geometry

    // Pointy-top hexagon, hexSize = centre-to-corner distance (what Unciv calls
    // the tile "radius"). Width is sqrt(3) * radius, height is 2 * radius.
    static float tileWidth(float hexSize);
    static float tileHeight(float hexSize);
    static SDL_Rect tileBounds(float worldX, float worldY, float hexSize);
    // Seven points: six corners plus the first one again, so SDL can close the
    // outline with a single polyline call.
    static std::array<SDL_Point, 7> hexagonCorners(float centerX, float centerY, float hexSize);

    // -------------------------------------------------------------- drawing

    // Full tile: terrain, feature, resource, improvement, borders, overlays.
    void drawTile(const TileVisual& tile, float worldX, float worldY, float hexSize);
    // Convenience overload for callers that only know the terrain.
    void drawTerrain(TerrainType terrain, float worldX, float worldY, float hexSize);

    void fillHexagon(float centerX, float centerY, float hexSize, const SDL_Color& color);
    void drawHexagonOutline(float centerX, float centerY, float hexSize, const SDL_Color& color);
    void drawOwnerBorder(float centerX, float centerY, float hexSize, int owner);
    void drawSelectionBorder(float centerX, float centerY, float hexSize);
    void drawFog(float centerX, float centerY, float hexSize);

    // -------------------------------------------------------------- palettes

    static SDL_Color terrainColor(TerrainType terrain);
    static SDL_Color featureColor(FeatureType feature);
    static SDL_Color resourceColor(ResourceType resource);

    static const char* terrainName(TerrainType terrain);
    static const char* featureName(FeatureType feature);
    static const char* resourceName(ResourceType resource);
    static const char* improvementName(ImprovementType improvement);

private:
    void drawTerrainLayer(const TileVisual& tile, float worldX, float worldY, float hexSize);
    void drawFeatureLayer(const TileVisual& tile, float worldX, float worldY, float hexSize);
    void drawResourceLayer(const TileVisual& tile, float worldX, float worldY, float hexSize);
    void drawImprovementLayer(const TileVisual& tile, float worldX, float worldY, float hexSize);
    void drawOverlayLayer(const TileVisual& tile, float worldX, float worldY, float hexSize);

    // Tries assetRoot + relativePath; returns false when no texture could be
    // loaded so the caller can draw its coloured fallback instead.
    bool tryDrawImage(const std::string& relativePath, const SDL_Rect& destination);

    Renderer& renderer_;
    std::string assetRoot_;
    std::unordered_map<int, SDL_Color> nationColors_;
};

} // namespace unciv
