#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <string>
#include <nlohmann/json.hpp>

namespace gdx {

namespace MathUtils {

constexpr float PI = 3.14159265358979323846f;
constexpr float PI2 = PI * 2.0f;
constexpr float HALF_PI = PI * 0.5f;
constexpr float degreesToRadians = PI / 180.0f;
constexpr float radiansToDegrees = 180.0f / PI;
constexpr float FLOAT_ROUNDING_ERROR = 0.000001f;

inline float clamp(float value, float minVal, float maxVal) {
    return value < minVal ? minVal : (value > maxVal ? maxVal : value);
}
inline int clamp(int value, int minVal, int maxVal) {
    return value < minVal ? minVal : (value > maxVal ? maxVal : value);
}
inline double clamp(double value, double minVal, double maxVal) {
    return value < minVal ? minVal : (value > maxVal ? maxVal : value);
}
inline float lerp(float from, float to, float progress) {
    return from + (to - from) * progress;
}
inline bool isZero(float value, float tolerance = FLOAT_ROUNDING_ERROR) {
    return std::fabs(value) <= tolerance;
}
inline bool isEqual(float a, float b, float tolerance = FLOAT_ROUNDING_ERROR) {
    return std::fabs(a - b) <= tolerance;
}
inline int floor(float value) { return static_cast<int>(std::floor(value)); }
inline int ceil(float value) { return static_cast<int>(std::ceil(value)); }
inline int round(float value) { return static_cast<int>(std::lround(value)); }
float random();
float random(float range);
float random(float start, float end);
int random(int range);
int random(int start, int end);

} // namespace MathUtils

struct Vector2 {
    float x = 0.0f;
    float y = 0.0f;

    constexpr Vector2() = default;
    constexpr Vector2(float x, float y) : x(x), y(y) {}
    constexpr Vector2(int x, int y) : x(static_cast<float>(x)), y(static_cast<float>(y)) {}

    static const Vector2 Zero;
    static const Vector2 X;
    static const Vector2 Y;

    Vector2 cpy() const { return *this; }
    Vector2& set(float nx, float ny) { x = nx; y = ny; return *this; }
    Vector2& set(const Vector2& v) { x = v.x; y = v.y; return *this; }
    Vector2& setZero() { x = 0.0f; y = 0.0f; return *this; }

    Vector2& add(float dx, float dy) { x += dx; y += dy; return *this; }
    Vector2& add(const Vector2& v) { x += v.x; y += v.y; return *this; }
    Vector2& sub(float dx, float dy) { x -= dx; y -= dy; return *this; }
    Vector2& sub(const Vector2& v) { x -= v.x; y -= v.y; return *this; }
    Vector2& scl(float scalar) { x *= scalar; y *= scalar; return *this; }
    Vector2& scl(float sx, float sy) { x *= sx; y *= sy; return *this; }
    Vector2& scl(const Vector2& v) { x *= v.x; y *= v.y; return *this; }

    float len() const { return std::sqrt(x * x + y * y); }
    float len2() const { return x * x + y * y; }
    float dst(float ox, float oy) const {
        const float dx = ox - x, dy = oy - y;
        return std::sqrt(dx * dx + dy * dy);
    }
    float dst(const Vector2& v) const { return dst(v.x, v.y); }
    float dst2(float ox, float oy) const {
        const float dx = ox - x, dy = oy - y;
        return dx * dx + dy * dy;
    }
    float dst2(const Vector2& v) const { return dst2(v.x, v.y); }

    Vector2& nor() {
        const float l = len();
        if (l != 0.0f) { x /= l; y /= l; }
        return *this;
    }
    float dot(const Vector2& v) const { return x * v.x + y * v.y; }
    float crs(const Vector2& v) const { return x * v.y - y * v.x; }
    float angleDeg() const {
        float a = std::atan2(y, x) * MathUtils::radiansToDegrees;
        if (a < 0.0f) a += 360.0f;
        return a;
    }
    Vector2& rotateDeg(float degrees) {
        const float rad = degrees * MathUtils::degreesToRadians;
        const float c = std::cos(rad), s = std::sin(rad);
        const float nx = x * c - y * s;
        const float ny = x * s + y * c;
        x = nx; y = ny;
        return *this;
    }
    Vector2& lerp(const Vector2& target, float alpha) {
        const float inv = 1.0f - alpha;
        x = x * inv + target.x * alpha;
        y = y * inv + target.y * alpha;
        return *this;
    }
    bool isZero(float margin = MathUtils::FLOAT_ROUNDING_ERROR) const {
        return len2() < margin;
    }
    bool epsilonEquals(const Vector2& o, float eps = MathUtils::FLOAT_ROUNDING_ERROR) const {
        return std::fabs(x - o.x) <= eps && std::fabs(y - o.y) <= eps;
    }

    Vector2 operator+(const Vector2& o) const { return {x + o.x, y + o.y}; }
    Vector2 operator-(const Vector2& o) const { return {x - o.x, y - o.y}; }
    Vector2 operator*(float s) const { return {x * s, y * s}; }
    Vector2 operator/(float s) const { return {x / s, y / s}; }
    Vector2 operator-() const { return {-x, -y}; }
    bool operator==(const Vector2& o) const { return x == o.x && y == o.y; }
    bool operator!=(const Vector2& o) const { return !(*this == o); }
    bool operator<(const Vector2& o) const { return x != o.x ? x < o.x : y < o.y; }

    std::string toString() const;
    nlohmann::json toJson() const;
    static Vector2 fromJson(const nlohmann::json& j);
};

struct Vector3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;

    constexpr Vector3() = default;
    constexpr Vector3(float x, float y, float z) : x(x), y(y), z(z) {}
    Vector3& set(float nx, float ny, float nz) { x = nx; y = ny; z = nz; return *this; }
    Vector3& add(float dx, float dy, float dz) { x += dx; y += dy; z += dz; return *this; }
    Vector3& sub(float dx, float dy, float dz) { x -= dx; y -= dy; z -= dz; return *this; }
    float len() const { return std::sqrt(x * x + y * y + z * z); }
    bool operator==(const Vector3& o) const { return x == o.x && y == o.y && z == o.z; }
};

struct Rectangle {
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;

    constexpr Rectangle() = default;
    constexpr Rectangle(float x, float y, float w, float h) : x(x), y(y), width(w), height(h) {}

    Rectangle& set(float nx, float ny, float nw, float nh) {
        x = nx; y = ny; width = nw; height = nh; return *this;
    }
    bool contains(float px, float py) const {
        return x <= px && x + width >= px && y <= py && y + height >= py;
    }
    bool contains(const Vector2& pt) const { return contains(pt.x, pt.y); }
    bool overlaps(const Rectangle& r) const {
        return x < r.x + r.width && x + width > r.x && y < r.y + r.height && y + height > r.y;
    }
    Vector2 getCenter() const { return {x + width * 0.5f, y + height * 0.5f}; }
    Rectangle& setCenter(float cx, float cy) {
        x = cx - width * 0.5f; y = cy - height * 0.5f; return *this;
    }
    Rectangle& merge(const Rectangle& r) {
        float minX = std::min(x, r.x);
        float maxX = std::max(x + width, r.x + r.width);
        float minY = std::min(y, r.y);
        float maxY = std::max(y + height, r.y + r.height);
        x = minX; y = minY; width = maxX - minX; height = maxY - minY;
        return *this;
    }
};

struct Interpolation {
    std::function<float(float)> applyFn;

    float apply(float a) const { return applyFn ? applyFn(a) : a; }
    float apply(float start, float end, float a) const { return start + (end - start) * apply(a); }

    static const Interpolation linear;
    static const Interpolation smooth;
    static const Interpolation fade;
    static const Interpolation pow2;
    static const Interpolation pow2In;
    static const Interpolation pow2Out;
    static const Interpolation sine;
    static const Interpolation exp5Out;
};

} // namespace gdx

namespace std {
template <>
struct hash<gdx::Vector2> {
    std::size_t operator()(const gdx::Vector2& v) const noexcept {
        std::size_t h1 = std::hash<float>{}(v.x == 0.0f ? 0.0f : v.x);
        std::size_t h2 = std::hash<float>{}(v.y == 0.0f ? 0.0f : v.y);
        return h1 ^ (h2 * 2654435761ULL + 0x9e3779b9ULL + (h1 << 6) + (h1 >> 2));
    }
};
} // namespace std
