#pragma once

#include "gdx/Graphics.hpp"

#include <cstdint>
#include <nlohmann/json.hpp>

namespace unciv::models {

/**
 * Immutable Color subclass mirroring com.unciv.models.ImmutableColor.
 * Any attempt to mutate it in place throws std::logic_error; callers must use
 * .cpy() first to obtain a mutable gdx::Color copy.
 */
struct ImmutableColor : public gdx::Color {
    constexpr ImmutableColor() : gdx::Color() {}
    constexpr explicit ImmutableColor(const gdx::Color& color)
        : gdx::Color(color.r, color.g, color.b, color.a) {}
    constexpr ImmutableColor(float nr, float ng, float nb, float na = 1.0f)
        : gdx::Color(nr, ng, nb, na) {}
    explicit ImmutableColor(std::uint32_t rgba8888) : gdx::Color(rgba8888) {}

    /** Returns a mutable gdx::Color copy of this color. */
    gdx::Color cpy() const { return gdx::Color(r, g, b, a); }

    /** Returns a mutable gdx::Color copy of this color. */
    gdx::Color toColor() const { return gdx::Color(r, g, b, a); }

    // Mutating operations all throw to enforce immutability.
    gdx::Color& set(const gdx::Color& color);
    gdx::Color& set(const gdx::Color* color);
    gdx::Color& set(float nr, float ng, float nb, float na = 1.0f);
    gdx::Color& set(int rgba);
    gdx::Color& set(std::uint32_t rgba);
    gdx::Color& add(const gdx::Color& color);
    gdx::Color& add(const gdx::Color* color);
    gdx::Color& add(float nr, float ng, float nb, float na);
    gdx::Color& mul(const gdx::Color& color);
    gdx::Color& mul(const gdx::Color* color);
    gdx::Color& mul(float nr, float ng, float nb, float na);
    gdx::Color& mul(float value);
    gdx::Color& sub(const gdx::Color& color);
    gdx::Color& sub(const gdx::Color* color);
    gdx::Color& sub(float nr, float ng, float nb, float na);
    gdx::Color& premultiplyAlpha();
    gdx::Color& lerp(const gdx::Color& target, float t);
    gdx::Color& lerp(const gdx::Color* target, float t);
    gdx::Color& lerp(float nr, float ng, float nb, float na, float t);
    gdx::Color& clamp();
    gdx::Color& fromHsv(float h, float s, float v);

    nlohmann::json toJson() const;
    static ImmutableColor fromJson(const nlohmann::json& j);

private:
    [[noreturn]] static void throwModificationError();
};

void to_json(nlohmann::json& j, const ImmutableColor& color);
void from_json(const nlohmann::json& j, ImmutableColor& color);

} // namespace unciv::models
