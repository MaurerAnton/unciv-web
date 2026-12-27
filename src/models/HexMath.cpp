#include "models/HexMath.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace unciv {

namespace {

inline void oddQToCube(int x, int y, int& q, int& r, int& s) {
    q = x;
    r = y - (x - (x & 1)) / 2;
    s = -q - r;
}

inline Vector2 cubeToOddQ(int q, int r) {
    return Vector2(static_cast<float>(q), static_cast<float>(r + (q - (q & 1)) / 2));
}

} // namespace

Vector2 HexMath::GetVectorForAngle(float angle) {
    return Vector2(std::sin(angle), std::cos(angle));
}

Vector2 HexMath::GetVectorByClockHour(int hour) {
    return GetVectorForAngle((float)(2 * M_PI * (hour / 12.0)));
}

Vector2 HexMath::Hex2WorldCoords(Vector2 hexCoord) {
    const int x = static_cast<int>(hexCoord.x);
    const float worldX = 1.5f * hexCoord.x;
    const float worldY = static_cast<float>(std::sqrt(3.0)) * (hexCoord.y + 0.5f * static_cast<float>(x & 1));
    return Vector2(worldX, worldY);
}

// Odd-q flat-top offset neighbor vectors matching TileMap::getNeighbors,
// TileInfo::getNeighbors, TileMap::hexDistance, and the web canvas layout.
std::vector<Vector2> HexMath::GetAdjacentVectors(Vector2 origin) {
    static const int evenDx[6] = {+1, +1,  0, -1, -1,  0};
    static const int evenDy[6] = { 0, -1, -1, -1,  0, +1};
    static const int oddDx[6]  = {+1, +1,  0, -1, -1,  0};
    static const int oddDy[6]  = {+1,  0, -1,  0, +1, +1};

    const int x = static_cast<int>(origin.x);
    const int y = static_cast<int>(origin.y);
    const bool odd = (x & 1) != 0;
    const int* dx = odd ? oddDx : evenDx;
    const int* dy = odd ? oddDy : evenDy;

    std::vector<Vector2> vectors;
    vectors.reserve(6);
    for (int i = 0; i < 6; ++i) {
        vectors.emplace_back(static_cast<float>(x + dx[i]), static_cast<float>(y + dy[i]));
    }
    return vectors;
}

std::vector<Vector2> HexMath::GetVectorsInDistance(Vector2 origin, int distance) {
    std::vector<Vector2> hexesToReturn;
    if (distance < 0) return hexesToReturn;
    int q0 = 0, r0 = 0, s0 = 0;
    oddQToCube(static_cast<int>(origin.x), static_cast<int>(origin.y), q0, r0, s0);
    hexesToReturn.reserve(static_cast<std::size_t>(1 + 3 * distance * (distance + 1)));
    for (int dq = -distance; dq <= distance; ++dq) {
        const int rMin = std::max(-distance, -dq - distance);
        const int rMax = std::min(distance, -dq + distance);
        for (int dr = rMin; dr <= rMax; ++dr) {
            hexesToReturn.push_back(cubeToOddQ(q0 + dq, r0 + dr));
        }
    }
    return hexesToReturn;
}

int HexMath::GetDistance(Vector2 origin, Vector2 destination) {
    int q1 = 0, r1 = 0, s1 = 0;
    int q2 = 0, r2 = 0, s2 = 0;
    oddQToCube(static_cast<int>(origin.x), static_cast<int>(origin.y), q1, r1, s1);
    oddQToCube(static_cast<int>(destination.x), static_cast<int>(destination.y), q2, r2, s2);
    return std::max({std::abs(q1 - q2), std::abs(r1 - r2), std::abs(s1 - s2)});
}

} // namespace unciv