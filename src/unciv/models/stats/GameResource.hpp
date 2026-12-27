#pragma once

#include "unciv/ForwardDecls.hpp"

#include <optional>
#include <string>

namespace unciv::models::stats {

/**
 * Common interface for stockpiled or spendable game resources in Unciv:
 * [Stat], [SubStat], and [TileResource].
 *
 * Mirrors `com.unciv.models.stats.GameResource`.
 * Because C++ scoped enums (`Stat`, `SubStat`) cannot inherit from a class,
 * singleton adapters are exposed via `GameResource::fromStat` /
 * `GameResource::fromSubStat` (and `asGameResource`), while `TileResource`
 * inherits from `GameResource` directly.
 */
class GameResource {
public:
    enum class Kind {
        Stat,
        SubStat,
        TileResource
    };

    virtual ~GameResource() = default;

    /** Canonical resource name (mirrors Kotlin `val name: String`). */
    virtual const std::string& getName() const = 0;

    /** Runtime discriminator allowing callers to dispatch without RTTI overhead. */
    virtual Kind getKind() const { return Kind::TileResource; }

    bool isStat() const { return getKind() == Kind::Stat; }
    bool isSubStat() const { return getKind() == Kind::SubStat; }
    bool isTileResource() const { return getKind() == Kind::TileResource; }

    virtual std::optional<Stat> asStat() const { return std::nullopt; }
    virtual std::optional<SubStat> asSubStat() const { return std::nullopt; }

    /** Returns the static-lifetime `GameResource` adapter for a [Stat]. */
    static const GameResource& fromStat(Stat stat);

    /** Returns the static-lifetime `GameResource` adapter for a [SubStat]. */
    static const GameResource& fromSubStat(SubStat subStat);

    bool equals(const GameResource& other) const;
};

} // namespace unciv::models::stats
