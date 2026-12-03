#pragma once

#include <string>
#include <vector>
#include <nlohmann/json.hpp>

#include "models/Vector2.hpp"

namespace unciv {

// HexMath - matches original project's HexMath class
class HexMath {
public:
    static Vector2 GetVectorForAngle(float angle);
    static Vector2 GetVectorByClockHour(int hour);
    static Vector2 Hex2WorldCoords(Vector2 hexCoord);
    static std::vector<Vector2> GetAdjacentVectors(Vector2 origin);
    static std::vector<Vector2> GetVectorsInDistance(Vector2 origin, int distance);
    static int GetDistance(Vector2 origin, Vector2 destination);
};

} // namespace unciv