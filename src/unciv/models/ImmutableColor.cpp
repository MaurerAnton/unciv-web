#include "unciv/models/ImmutableColor.hpp"

#include <stdexcept>
#include <string>

namespace unciv::models {

[[noreturn]] void ImmutableColor::throwModificationError() {
    throw std::logic_error(
        "ImmutableColor cannot be modified - use .cpy() first to create a mutable copy");
}

gdx::Color& ImmutableColor::set(const gdx::Color&) {
    throwModificationError();
}

gdx::Color& ImmutableColor::set(const gdx::Color*) {
    throwModificationError();
}

gdx::Color& ImmutableColor::set(float, float, float, float) {
    throwModificationError();
}

gdx::Color& ImmutableColor::set(int) {
    throwModificationError();
}

gdx::Color& ImmutableColor::set(std::uint32_t) {
    throwModificationError();
}

gdx::Color& ImmutableColor::add(const gdx::Color&) {
    throwModificationError();
}

gdx::Color& ImmutableColor::add(const gdx::Color*) {
    throwModificationError();
}

gdx::Color& ImmutableColor::add(float, float, float, float) {
    throwModificationError();
}

gdx::Color& ImmutableColor::mul(const gdx::Color&) {
    throwModificationError();
}

gdx::Color& ImmutableColor::mul(const gdx::Color*) {
    throwModificationError();
}

gdx::Color& ImmutableColor::mul(float, float, float, float) {
    throwModificationError();
}

gdx::Color& ImmutableColor::mul(float) {
    throwModificationError();
}

gdx::Color& ImmutableColor::sub(const gdx::Color&) {
    throwModificationError();
}

gdx::Color& ImmutableColor::sub(const gdx::Color*) {
    throwModificationError();
}

gdx::Color& ImmutableColor::sub(float, float, float, float) {
    throwModificationError();
}

gdx::Color& ImmutableColor::premultiplyAlpha() {
    throwModificationError();
}

gdx::Color& ImmutableColor::lerp(const gdx::Color&, float) {
    throwModificationError();
}

gdx::Color& ImmutableColor::lerp(const gdx::Color*, float) {
    throwModificationError();
}

gdx::Color& ImmutableColor::lerp(float, float, float, float, float) {
    throwModificationError();
}

gdx::Color& ImmutableColor::clamp() {
    throwModificationError();
}

gdx::Color& ImmutableColor::fromHsv(float, float, float) {
    throwModificationError();
}

nlohmann::json ImmutableColor::toJson() const {
    return nlohmann::json{{"r", r}, {"g", g}, {"b", b}, {"a", a}};
}

ImmutableColor ImmutableColor::fromJson(const nlohmann::json& j) {
    if (j.is_string()) {
        return ImmutableColor(gdx::Color::valueOf(j.get<std::string>()));
    }
    if (j.is_array() && j.size() >= 3 &&
        j[0].is_number() && j[1].is_number() && j[2].is_number()) {
        const int cr = static_cast<int>(j[0].get<double>());
        const int cg = static_cast<int>(j[1].get<double>());
        const int cb = static_cast<int>(j[2].get<double>());
        const int ca = (j.size() >= 4 && j[3].is_number())
                           ? static_cast<int>(j[3].get<double>())
                           : 255;
        return ImmutableColor(gdx::Color::fromRGB(cr, cg, cb, ca));
    }
    if (j.is_object()) {
        return ImmutableColor(
            j.value("r", 1.0f),
            j.value("g", 1.0f),
            j.value("b", 1.0f),
            j.value("a", 1.0f));
    }
    return ImmutableColor(gdx::Color::WHITE);
}

void to_json(nlohmann::json& j, const ImmutableColor& color) {
    j = color.toJson();
}

void from_json(const nlohmann::json& j, ImmutableColor& color) {
    color = ImmutableColor::fromJson(j);
}

} // namespace unciv::models
