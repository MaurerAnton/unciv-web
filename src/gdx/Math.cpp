#include "gdx/Math.hpp"
#include "gdx/KotlinCompat.hpp"

#include <sstream>

namespace gdx {

namespace MathUtils {

float random() { return Random::Default().nextFloat(); }
float random(float range) { return Random::Default().nextFloat() * range; }
float random(float start, float end) { return start + Random::Default().nextFloat() * (end - start); }
int random(int range) { return range <= 0 ? 0 : Random::Default().nextInt(range + 1); }
int random(int start, int end) {
    if (end <= start) return start;
    return start + Random::Default().nextInt(end - start + 1);
}

} // namespace MathUtils

const Vector2 Vector2::Zero{0.0f, 0.0f};
const Vector2 Vector2::X{1.0f, 0.0f};
const Vector2 Vector2::Y{0.0f, 1.0f};

std::string Vector2::toString() const {
    std::ostringstream oss;
    oss << "(" << x << "," << y << ")";
    return oss.str();
}

nlohmann::json Vector2::toJson() const {
    return nlohmann::json{{"x", x}, {"y", y}};
}

Vector2 Vector2::fromJson(const nlohmann::json& j) {
    if (!j.is_object()) return Vector2::Zero;
    return Vector2{j.value("x", 0.0f), j.value("y", 0.0f)};
}

const Interpolation Interpolation::linear{[](float a) { return a; }};
const Interpolation Interpolation::smooth{[](float a) { return a * a * (3.0f - 2.0f * a); }};
const Interpolation Interpolation::fade{[](float a) {
    return MathUtils::clamp(a * a * a * (a * (a * 6.0f - 15.0f) + 10.0f), 0.0f, 1.0f);
}};
const Interpolation Interpolation::pow2{[](float a) {
    return a <= 0.5f ? (a * 2.0f) * (a * 2.0f) * 0.5f
                     : 1.0f - ((1.0f - a) * 2.0f) * ((1.0f - a) * 2.0f) * 0.5f;
}};
const Interpolation Interpolation::pow2In{[](float a) { return a * a; }};
const Interpolation Interpolation::pow2Out{[](float a) {
    float inv = 1.0f - a;
    return 1.0f - inv * inv;
}};
const Interpolation Interpolation::sine{[](float a) {
    return (1.0f - std::cos(a * MathUtils::PI)) * 0.5f;
}};
const Interpolation Interpolation::exp5Out{[](float a) {
    return a >= 1.0f ? 1.0f : 1.0f - std::pow(2.0f, -5.0f * a);
}};

} // namespace gdx
