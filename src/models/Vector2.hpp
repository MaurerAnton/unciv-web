#pragma once

#include <cmath>
#include <string>
#include <nlohmann/json.hpp>

namespace unciv {

// Vector2 - C++ stand-in for libGDX's com.badlogic.gdx.math.Vector2,
// which the original Kotlin/Java code uses for hex and world coordinates.
struct Vector2 {
    float x = 0.0f;
    float y = 0.0f;

    Vector2() = default;
    Vector2(float x, float y);

    Vector2& operator+=(const Vector2& other);
    Vector2& operator-=(const Vector2& other);
    Vector2& operator*=(float scalar);
    Vector2& operator/=(float scalar);

    Vector2 operator+(const Vector2& other) const;
    Vector2 operator-(const Vector2& other) const;
    Vector2 operator*(float scalar) const;
    Vector2 operator/(float scalar) const;
    bool operator==(const Vector2& other) const;
    bool operator!=(const Vector2& other) const;

    static Vector2 Zero();
    static Vector2 One();

    float length() const;

    float distanceTo(const Vector2& other) const;
    Vector2 normalized() const;

    std::string toString() const;

    nlohmann::json toJson() const;
    static Vector2 fromJson(const nlohmann::json& j);
};

inline Vector2::Vector2(float x, float y) : x(x), y(y) {}

inline Vector2& Vector2::operator+=(const Vector2& other) {
    x += other.x;
    y += other.y;
    return *this;
}

inline Vector2& Vector2::operator-=(const Vector2& other) {
    x -= other.x;
    y -= other.y;
    return *this;
}

inline Vector2& Vector2::operator*=(float scalar) {
    x *= scalar;
    y *= scalar;
    return *this;
}

inline Vector2& Vector2::operator/=(float scalar) {
    if (scalar != 0.0f) {
        x /= scalar;
        y /= scalar;
    }
    return *this;
}

inline Vector2 Vector2::operator+(const Vector2& other) const {
    Vector2 result = *this;
    result += other;
    return result;
}

inline Vector2 Vector2::operator-(const Vector2& other) const {
    Vector2 result = *this;
    result -= other;
    return result;
}

inline Vector2 Vector2::operator*(float scalar) const {
    Vector2 result = *this;
    result *= scalar;
    return result;
}

inline Vector2 Vector2::operator/(float scalar) const {
    Vector2 result = *this;
    result /= scalar;
    return result;
}

inline bool Vector2::operator==(const Vector2& other) const {
    return x == other.x && y == other.y;
}

inline bool Vector2::operator!=(const Vector2& other) const {
    return !(*this == other);
}

inline Vector2 Vector2::Zero() { return Vector2(0.0f, 0.0f); }

inline Vector2 Vector2::One() { return Vector2(1.0f, 1.0f); }

inline float Vector2::length() const {
    return std::sqrt(x * x + y * y);
}

inline float Vector2::distanceTo(const Vector2& other) const {
    return (*this - other).length();
}

inline Vector2 Vector2::normalized() const {
    Vector2 result;
    const float len = length();
    if (len > 0.0f) result = *this / len;
    return result;
}

inline std::string Vector2::toString() const {
    return "(" + std::to_string(x) + ", " + std::to_string(y) + ")";
}

inline nlohmann::json Vector2::toJson() const {
    nlohmann::json j;
    j["x"] = x;
    j["y"] = y;
    return j;
}

inline Vector2 Vector2::fromJson(const nlohmann::json& j) {
    Vector2 v;
    if (j.contains("x")) v.x = j["x"].get<float>();
    if (j.contains("y")) v.y = j["y"].get<float>();
    return v;
}

} // namespace unciv
