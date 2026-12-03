#include "render/UnitRenderer.hpp"

#include <cmath>

#include "game/ImageGetter.hpp"

namespace unciv {

namespace {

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
const SDL_Color kHealthGood = makeColor(70, 180, 70);
const SDL_Color kHealthMedium = makeColor(220, 190, 60);
const SDL_Color kHealthLow = makeColor(200, 70, 60);
const SDL_Color kHealthBackground = makeColor(30, 30, 30, 220);
const SDL_Color kCivilianColor = makeColor(235, 225, 190);
const SDL_Color kMilitaryColor = makeColor(120, 120, 130);
const SDL_Color kOutlineColor = makeColor(20, 20, 20);
// 4e7d1bfae: how much of a unit is left on screen once it has spent its turn.
const float kSpentUnitAlpha = 0.45f;

// 4e7d1bfae: the same colour, dimmed - every part of a unit that has used up its
// movement is drawn with this, so what can still be told to move stands out.
SDL_Color withAlpha(const SDL_Color& color, float alpha) {
    SDL_Color result = color;
    const float clamped = alpha < 0.0f ? 0.0f : (alpha > 1.0f ? 1.0f : alpha);
    result.a = static_cast<Uint8>(static_cast<int>(color.a) * clamped);
    return result;
}

SDL_Rect centeredRect(float centerX, float centerY, float size) {
    if (size <= 0.0f) {
        return makeRect(static_cast<int>(centerX), static_cast<int>(centerY), 1, 1);
    }
    return makeRect(static_cast<int>(centerX - size * 0.5f), static_cast<int>(centerY - size * 0.5f),
                    static_cast<int>(size), static_cast<int>(size));
}

} // namespace

UnitRenderer::UnitRenderer(Renderer& renderer) : renderer_(renderer) {
}

void UnitRenderer::setAssetRoot(const std::string& root) {
    assetRoot_ = root;
}

const std::string& UnitRenderer::assetRoot() const {
    return assetRoot_;
}

void UnitRenderer::setNationColor(int owner, const SDL_Color& color) {
    nationColors_[owner] = color;
}

SDL_Color UnitRenderer::nationColor(int owner) const {
    const auto it = nationColors_.find(owner);
    if (it != nationColors_.end()) {
        return it->second;
    }
    if (owner < 0) {
        return kMilitaryColor;
    }
    return kDefaultNationPalette[owner % kNationPaletteSize];
}

// ------------------------------------------------------------------- drawing

void UnitRenderer::drawUnit(UnitType type, int owner, float worldX, float worldY, float unitSize) {
    UnitVisual unit;
    unit.type = type;
    unit.owner = owner;
    drawUnit(unit, worldX, worldY, unitSize);
}

void UnitRenderer::drawUnit(const UnitVisual& unit, float worldX, float worldY, float unitSize) {
    if (unitSize <= 0.0f || !renderer_.isInitialized()) {
        return;
    }
    // c56a67211: units we are not supposed to see are not drawn at all - the map
    // keeps them, the screen does not.
    // 34c1047b6: nor one standing on ground nobody has ever walked. Upstream
    // first checked the tile's own dimming, which a tile inside a unit's sight
    // but never explored did not have, so enemy units gave themselves away.
    if (!unit.visible) {
        return;
    }

    const SDL_Rect body = centeredRect(worldX, worldY, unitSize);
    // 4e7d1bfae: only units that may still act are drawn at full strength.
    const float alpha = unit.movementLeft > 0.0f ? 1.0f : kSpentUnitAlpha;
    const SDL_Color nation = withAlpha(nationColor(unit.owner), alpha);

    std::string image = unit.image;
    if (image.empty() && !assetRoot_.empty()) {
        image = unciv::game::ImageGetter::getUnitImage(unitName(unit.type));
    }

    if (!tryDrawImage(image, body, nation)) {
        // Fallback: a nation-coloured plate that at least tells civilian from
        // military units when no tileset is installed.
        renderer_.drawRect(body, nation, true);
        renderer_.drawRect(body, withAlpha(kOutlineColor, alpha), false);

        const SDL_Rect inner = centeredRect(worldX, worldY, unitSize * 0.6f);
        renderer_.drawRect(inner, withAlpha(isCivilian(unit.type) ? kCivilianColor : kMilitaryColor, alpha), true);
        renderer_.drawRect(inner, withAlpha(kOutlineColor, alpha), false);
    }

    drawHealthBar(worldX, worldY + unitSize * 0.5f, unitSize, unit.health, unit.maxHealth, alpha);
    drawStatusMarkers(unit, worldX, worldY, unitSize, alpha);

    if (unit.selected) {
        drawSelectionRing(worldX, worldY, unitSize);
    }
}

void UnitRenderer::drawHealthBar(float worldX, float worldY, float width, int health, int maxHealth, float alpha) {
    if (width <= 0.0f || maxHealth <= 0) {
        return;
    }

    float fraction = static_cast<float>(health) / static_cast<float>(maxHealth);
    if (fraction < 0.0f) {
        fraction = 0.0f;
    }
    if (fraction > 1.0f) {
        fraction = 1.0f;
    }
    // Full health units carry no bar - same rule as the original TileGroup.
    if (fraction >= 0.999f) {
        return;
    }

    const int barWidth = static_cast<int>(width);
    const SDL_Rect background = makeRect(static_cast<int>(worldX - width * 0.5f), static_cast<int>(worldY),
                                         barWidth, 4);
    renderer_.drawRect(background, withAlpha(kHealthBackground, alpha), true);

    const SDL_Color fill = fraction > 0.6f ? kHealthGood : (fraction > 0.3f ? kHealthMedium : kHealthLow);
    const SDL_Rect value = makeRect(background.x, background.y, static_cast<int>(barWidth * fraction), 4);
    renderer_.drawRect(value, withAlpha(fill, alpha), true);
    renderer_.drawRect(background, withAlpha(kOutlineColor, alpha), false);
}

void UnitRenderer::drawSelectionRing(float worldX, float worldY, float unitSize) {
    const float radius = unitSize * 0.6f;
    const int centerX = static_cast<int>(worldX);
    const int centerY = static_cast<int>(worldY);
    const int steps = 24;

    SDL_Point previous = SDL_Point{centerX + static_cast<int>(radius), centerY};
    for (int i = 1; i <= steps; ++i) {
        const float angle = static_cast<float>(i) / static_cast<float>(steps) * 2.0f * 3.14159265358979f;
        const SDL_Point current = SDL_Point{centerX + static_cast<int>(radius * std::cos(angle)),
                                            centerY + static_cast<int>(radius * std::sin(angle))};
        renderer_.drawLine(previous.x, previous.y, current.x, current.y, kSelectionColor);
        previous = current;
    }
}

void UnitRenderer::drawStatusMarkers(const UnitVisual& unit, float worldX, float worldY, float unitSize, float alpha) {
    if (unit.hasActed || unit.movementLeft <= 0.0f) {
        // Greyed out with a translucent plate - the SDL stand-in for the
        // "unit has no moves left" dimming TileGroup applies.
        renderer_.drawRect(centeredRect(worldX, worldY, unitSize), makeColor(20, 20, 20, 110), true);
    }

    if (unit.sleeping || unit.fortified) {
        const SDL_Rect marker = centeredRect(worldX + unitSize * 0.35f, worldY - unitSize * 0.35f, unitSize * 0.22f);
        renderer_.drawRect(marker, makeColor(200, 200, 220), true);
        renderer_.drawRect(marker, kOutlineColor, false);
    }

    if (unit.embarked) {
        const SDL_Rect water = makeRect(static_cast<int>(worldX - unitSize * 0.5f),
                                        static_cast<int>(worldY + unitSize * 0.35f),
                                        static_cast<int>(unitSize), 2);
        renderer_.drawRect(water, withAlpha(makeColor(90, 160, 210), alpha), true);
    }
}

bool UnitRenderer::tryDrawImage(const std::string& relativePath, const SDL_Rect& destination, const SDL_Color& tint) {
    if (relativePath.empty() || assetRoot_.empty()) {
        return false;
    }

    const std::string fullPath = assetRoot_ + relativePath;
    SDL_Texture* texture = renderer_.loadTexture(fullPath);
    if (texture == nullptr) {
        return false;
    }
    return renderer_.drawTintedTexture(texture, destination, tint);
}

// ------------------------------------------------------------------ palettes

bool UnitRenderer::isCivilian(UnitType type) {
    switch (type) {
        case UnitType::SETTLER:
        case UnitType::WORKER:
        case UnitType::WORK_BOAT:
        case UnitType::GREAT_GENERAL:
        case UnitType::GREAT_ADMIRAL:
        case UnitType::GREAT_SCIENTIST:
        case UnitType::GREAT_ENGINEER:
        case UnitType::GREAT_MERCHANT:
        case UnitType::GREAT_ARTIST:
        case UnitType::GREAT_PROPHET:
        case UnitType::GREAT_MUSICIAN:
        case UnitType::GREAT_WRITER:
        case UnitType::MISSIONARY:
        case UnitType::INQUISITOR:
        case UnitType::ARCHAEOLOGIST:
        case UnitType::CARAVAN:
        case UnitType::CARGO_SHIP:
            return true;
        default:
            return false;
    }
}

const char* UnitRenderer::unitName(UnitType type) {
    switch (type) {
        case UnitType::SETTLER:
            return "Settler";
        case UnitType::WORKER:
            return "Worker";
        case UnitType::WORK_BOAT:
            return "Work Boat";
        case UnitType::GREAT_GENERAL:
            return "Great General";
        case UnitType::GREAT_ADMIRAL:
            return "Great Admiral";
        case UnitType::GREAT_SCIENTIST:
            return "Great Scientist";
        case UnitType::GREAT_ENGINEER:
            return "Great Engineer";
        case UnitType::GREAT_MERCHANT:
            return "Great Merchant";
        case UnitType::GREAT_ARTIST:
            return "Great Artist";
        case UnitType::GREAT_PROPHET:
            return "Great Prophet";
        case UnitType::GREAT_MUSICIAN:
            return "Great Musician";
        case UnitType::GREAT_WRITER:
            return "Great Writer";
        case UnitType::MISSIONARY:
            return "Missionary";
        case UnitType::INQUISITOR:
            return "Inquisitor";
        case UnitType::ARCHAEOLOGIST:
            return "Archaeologist";
        case UnitType::CARAVAN:
            return "Caravan";
        case UnitType::CARGO_SHIP:
            return "Cargo Ship";
        case UnitType::WARRIOR:
            return "Warrior";
        case UnitType::SPEARMAN:
            return "Spearman";
        case UnitType::ARCHER:
            return "Archer";
        case UnitType::SCOUT:
            return "Scout";
        case UnitType::CHARIOT_ARCHER:
            return "Chariot Archer";
        case UnitType::HOPLITE:
            return "Hoplite";
        case UnitType::IMMORTAL:
            return "Immortal";
        case UnitType::LEGION:
            return "Legion";
        case UnitType::COMPOSITE_BOWMAN:
            return "Composite Bowman";
        case UnitType::PICTISH_WARRIOR:
            return "Pictish Warrior";
        case UnitType::MAORI_WARRIOR:
            return "Maori Warrior";
        case UnitType::SWORDSMAN:
            return "Swordsman";
        case UnitType::CATAPULT:
            return "Catapult";
        case UnitType::HORSEMAN:
            return "Horseman";
        case UnitType::COMPANION_CAVALRY:
            return "Companion Cavalry";
        case UnitType::BALLISTA:
            return "Ballista";
        case UnitType::AFRICAN_FOREST_ELEPHANT:
            return "African Forest Elephant";
        case UnitType::CATAPHRACT:
            return "Cataphract";
        case UnitType::LONGSWORDSMAN:
            return "Longswordsman";
        case UnitType::CROSSBOWMAN:
            // cb537b0f8: upstream ran the unit icons through pngCrush and tidied the
            // table that lists them; the port draws its units as shapes, so there
            // is nothing smaller to make nor a table to straighten.
            return "Crossbowman";
        case UnitType::PIKEMAN:
            return "Pikeman";
        case UnitType::KNIGHT:
            return "Knight";
        case UnitType::TREBUCHET:
            return "Trebuchet";
        case UnitType::GALLEASS:
            return "Galleass";
        case UnitType::MONGOLIAN_KESHIK:
            return "Keshik";
        case UnitType::ARABIAN_MAMLUK:
            return "Mamluk";
        case UnitType::MUSKETMAN:
            return "Musketman";
        case UnitType::CANNON:
            return "Cannon";
        case UnitType::LANCER:
            return "Lancer";
        case UnitType::CAVALRY:
            return "Cavalry";
        case UnitType::FRIGATE:
            return "Frigate";
        case UnitType::PRIVATEER:
            return "Privateer";
        case UnitType::SHIP_OF_THE_LINE:
            return "Ship of the Line";
        case UnitType::RIFLEMAN:
            return "Rifleman";
        case UnitType::ARTILLERY:
            return "Artillery";
        case UnitType::CAVALRY_INDUSTRIAL:
            return "Cavalry";
        case UnitType::IRONCLAD:
            return "Ironclad";
        case UnitType::BATTLESHIP:
            return "Battleship";
        case UnitType::GREAT_WAR_INFANTRY:
            return "Great War Infantry";
        case UnitType::INFANTRY:
            return "Infantry";
        case UnitType::TANK:
            return "Tank";
        case UnitType::FIGHTER:
            return "Fighter";
        case UnitType::BOMBER:
            return "Bomber";
        case UnitType::DESTROYER:
            return "Destroyer";
        case UnitType::SUBMARINE:
            return "Submarine";
        case UnitType::AIRCRAFT_CARRIER:
            return "Aircraft Carrier";
        case UnitType::MECHANIZED_INFANTRY:
            return "Mechanized Infantry";
        case UnitType::MODERN_ARMOR:
            return "Modern Armor";
        case UnitType::JET_FIGHTER:
            return "Jet Fighter";
        case UnitType::STEALTH_BOMBER:
            return "Stealth Bomber";
        case UnitType::MISSILE_CRUISER:
            return "Missile Cruiser";
        case UnitType::NUCLEAR_SUBMARINE:
            return "Nuclear Submarine";
        case UnitType::XCOM_SQUAD:
            return "XCOM Squad";
        case UnitType::GIANT_DEATH_ROBOT:
            return "Giant Death Robot";
        case UnitType::ATOMIC_BOMB:
            return "Atomic Bomb";
        case UnitType::NUCLEAR_MISSILE:
            return "Nuclear Missile";
        default:
            return "Unknown";
    }
}

} // namespace unciv
