#include "models/HexMath.hpp"
#include <cmath>

namespace unciv {

Vector2 HexMath::GetVectorForAngle(float angle) {
    return Vector2(std::sin(angle), std::cos(angle));
}

Vector2 HexMath::GetVectorByClockHour(int hour) {
    return GetVectorForAngle((float)(2 * M_PI * (hour / 12.0)));
}

Vector2 HexMath::Hex2WorldCoords(Vector2 hexCoord) {
    Vector2 xVector = GetVectorByClockHour(10);
    xVector = xVector * (float)std::sqrt(3);
    Vector2 yVector = GetVectorByClockHour(2);
    yVector = yVector * (float)std::sqrt(3);
    return xVector * hexCoord.x + yVector * hexCoord.y;
}

std::vector<Vector2> HexMath::GetAdjacentVectors(Vector2 origin) {
    std::vector<Vector2> vectors;
    vectors.push_back(Vector2(1, 0));
    vectors.push_back(Vector2(1, 1));
    vectors.push_back(Vector2(0, 1));
    vectors.push_back(Vector2(-1, 0));
    vectors.push_back(Vector2(-1, -1));
    vectors.push_back(Vector2(0, -1));
    for (auto& vec : vectors) vec += origin;
    return vectors;
}

std::vector<Vector2> HexMath::GetVectorsInDistance(Vector2 origin, int distance) {
    std::vector<Vector2> hexesToReturn;
    std::vector<Vector2> oldHexes;
    std::vector<Vector2> newHexes;
    
    hexesToReturn.push_back(origin);
    newHexes.push_back(origin);
    
    for (int i = 0; i < distance; i++) {
        oldHexes = newHexes;
        newHexes.clear();
        for (auto& vec : oldHexes) {
            for (auto& adjacentVec : GetAdjacentVectors(vec)) {
                bool exists = false;
                for (auto& h : hexesToReturn) {
                    if (h.x == adjacentVec.x && h.y == adjacentVec.y) {
                        exists = true;
                        break;
                    }
                }
                if (!exists) {
                    hexesToReturn.push_back(adjacentVec);
                    newHexes.push_back(adjacentVec);
                }
            }
        }
    }
    
    return hexesToReturn;
}

int HexMath::GetDistance(Vector2 origin, Vector2 destination) {
    int distance = 0;
    while (true) {
        std::vector<Vector2> vectors = GetVectorsInDistance(origin, distance);
        bool found = false;
        for (auto& vec : vectors) {
            if (vec.x == destination.x && vec.y == destination.y) {
                found = true;
                break;
            }
        }
        if (found) return distance;
        distance++;
    }
}

} // namespace unciv