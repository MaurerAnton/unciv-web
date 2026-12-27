#pragma once

#include "gdx/Graphics.hpp"
#include "unciv/models/Counter.hpp"
#include "unciv/models/stats/NamedStats.hpp"

#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset {

/**
 * Specialist definition loaded from `Specialists.json` (e.g. Scientist, Merchant, Artist, Engineer).
 *
 * Mirrors `com.unciv.models.ruleset.Specialist : NamedStats()`.
 */
class Specialist : public stats::NamedStats {
public:
    /** RGB color triplet `[r, g, b]` in 0..255 (mirrors `var color = ArrayList<Int>()`). */
    std::vector<int> color;

    /** Great Person points generated per turn (mirrors `var greatPersonPoints = Counter<String>()`). */
    Counter<std::string> greatPersonPoints;

    Specialist() = default;
    explicit Specialist(std::string nameValue);
    Specialist(const Specialist&) = default;
    Specialist& operator=(const Specialist&) = default;
    Specialist(Specialist&&) noexcept = default;
    Specialist& operator=(Specialist&&) noexcept = default;
    ~Specialist() override = default;

    /**
     * Lazily computed `gdx::Color` built from `color` via `colorFromRGB(color)`.
     * Mirrors `val colorObject by lazy { colorFromRGB(color) }`.
     */
    const gdx::Color& colorObject() const;

    /** Alias for `colorObject()`. */
    const gdx::Color& getColorObject() const { return colorObject(); }

    /** Clears the cached `colorObject` so the next lookup recomputes from `color`. */
    void invalidateColorCache() const;

    /** Converts 0..255 RGB integers to a `gdx::Color` with alpha 1.0f. */
    static gdx::Color colorFromRGB(int r, int g, int b);

    /** Converts an RGB integer list (`[r, g, b]`) to a `gdx::Color` with alpha 1.0f. */
    static gdx::Color colorFromRGB(const std::vector<int>& rgb);

    /** Returns a deep copy of this specialist including stats, color, and greatPersonPoints. */
    Specialist clone() const;

    using stats::NamedStats::equals;
    bool equals(const Specialist& other) const;
    bool operator==(const Specialist& other) const { return equals(other); }
    bool operator!=(const Specialist& other) const { return !equals(other); }

    nlohmann::json toJson() const override;
    void writeToJson(nlohmann::json& j) const override;
    void loadFromJson(const nlohmann::json& j) override;
    static Specialist fromJson(const nlohmann::json& j);

private:
    mutable std::optional<gdx::Color> colorObjectCache_;
    mutable std::vector<int> cachedColorSource_;
};

// nlohmann::json ADL serialization hooks for Specialist.
void to_json(nlohmann::json& j, const Specialist& specialist);
void from_json(const nlohmann::json& j, Specialist& specialist);

} // namespace unciv::models::ruleset
