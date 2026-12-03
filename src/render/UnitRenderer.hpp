#pragma once

// UnitRenderer - replaces the unit part of TileGroup / WorldTileGroup: in the
// original Unciv every unit is an Image actor inside its tile group, plus a
// nation-coloured background, a health bar and the "sleeping"/"fortified"/
// "no moves left" icons. All of those become a few SDL draw calls issued at a
// world position. Like TileRenderer it only knows primitive unit data.

#include <string>
#include <unordered_map>

#include <SDL.h>

#include "models/Enums.hpp"
#include "render/Renderer.hpp"

namespace unciv {

// Plain description of one unit to draw.
struct UnitVisual {
    UnitType type = UnitType::WARRIOR;
    int owner = 0;
    int health = 100;
    int maxHealth = 100;
    int movementLeft = 0;

    // c56a67211: upstream WorldTileGroup stops drawing a unit once the tile it
    // stands on is not one our people can see - TileMap.isVisibleTo decides.
    bool visible = true;
    bool selected = false;
    bool fortified = false;
    bool sleeping = false;
    bool embarked = false;
    bool hasActed = false;      // greyed out this turn

    // Optional explicit texture path (relative to the asset root). Empty means
    // the name is derived from UnitType.
    std::string image;
};

class UnitRenderer {
public:
    explicit UnitRenderer(Renderer& renderer);

    void setAssetRoot(const std::string& root);
    const std::string& assetRoot() const;

    void setNationColor(int owner, const SDL_Color& color);
    SDL_Color nationColor(int owner) const;

    // -------------------------------------------------------------- drawing

    // Draws the unit (and its decorations) centred on (worldX, worldY);
    // unitSize is the edge length of the square the unit occupies - normally a
    // fraction (about 0.6) of the tile radius used by TileRenderer.
    void drawUnit(const UnitVisual& unit, float worldX, float worldY, float unitSize);
    // Convenience overload for callers that only know the unit type.
    void drawUnit(UnitType type, int owner, float worldX, float worldY, float unitSize);

    // 4e7d1bfae: alpha is how much of the unit is left visible - 1 for a unit
    // that may still act, kSpentUnitAlpha for one that has spent its movement.
    void drawHealthBar(float worldX, float worldY, float width, int health, int maxHealth, float alpha = 1.0f);
    void drawSelectionRing(float worldX, float worldY, float unitSize);
    void drawStatusMarkers(const UnitVisual& unit, float worldX, float worldY, float unitSize, float alpha = 1.0f);

    // -------------------------------------------------------------- palettes

    static const char* unitName(UnitType type);
    static bool isCivilian(UnitType type);

private:
    bool tryDrawImage(const std::string& relativePath, const SDL_Rect& destination, const SDL_Color& tint);

    Renderer& renderer_;
    std::string assetRoot_;
    std::unordered_map<int, SDL_Color> nationColors_;
};

} // namespace unciv
