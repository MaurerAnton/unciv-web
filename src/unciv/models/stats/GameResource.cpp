#include "unciv/models/stats/GameResource.hpp"

#include "unciv/models/stats/Stat.hpp"
#include "unciv/models/stats/SubStat.hpp"

namespace unciv::models::stats {

const GameResource& GameResource::fromStat(Stat stat) {
    return asGameResource(stat);
}

const GameResource& GameResource::fromSubStat(SubStat subStat) {
    return asGameResource(subStat);
}

bool GameResource::equals(const GameResource& other) const {
    return getKind() == other.getKind() && getName() == other.getName();
}

} // namespace unciv::models::stats
