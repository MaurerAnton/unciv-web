#pragma once

#include <string>
#include <unordered_map>
#include <nlohmann/json.hpp>

#include "models/CivStats.hpp"

namespace unciv {

// FullStats - matches the original project's FullStats class.
// In the original Java this is "public class FullStats extends CivStats"
// (it is also used for hex stats, since it is basically the same), so here it
// derives from CivStats and simply adds the two tile-only yields plus the
// percentage bonuses later revisions introduced ("50" == +50%).
struct FullStats : CivStats {
    // Percent bonuses applied on top of the flat values in CivStats.
    CivStats percentageStats;

    FullStats() = default;
    explicit FullStats(const CivStats& base);

    FullStats& operator+=(const FullStats& other);
    FullStats operator+(const FullStats& other) const;
    FullStats operator*(float scalar) const;

    // d81cb8cda: the same stats with every sign flipped - used wherever a sum
    // of yields has to be taken away again.
    FullStats minus() const;

    // Adds another FullStats into this one (original: FullStats.add(FullStats))
    void add(const FullStats& other);

    // Stats the game actually applies: flat values + percentage bonus.
    CivStats total() const;

    // 7cbddd883: the yields as a name -> amount table, the way the tile yields
    // are handed to whoever draws them (upstream FullStats.toDict).
    std::unordered_map<std::string, int> toDict() const;

    // ", +3 Production" - used by the original FullStats.display()
    static std::string display(float value, const std::string& name);

    // Human readable summary, original FullStats.toString(): only non-zero parts.
    std::string toString() const;

    nlohmann::json toJson() const;
    static FullStats fromJson(const nlohmann::json& j);
};

} // namespace unciv
