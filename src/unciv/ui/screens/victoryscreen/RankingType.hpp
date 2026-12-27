#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/logic/civilization/CivRankingHistory.hpp"

#include <memory>

namespace unciv::ui::screens::victoryscreen {

/**
 * Canonical ranking metric enum shared with `logic::civilization::CivRankingHistory`.
 *
 * Mirrors `com.unciv.ui.screens.victoryscreen.RankingType` 1:1 (aliased to avoid
 * duplicating the enum already defined in the logic layer).
 */
using RankingType = logic::civilization::RankingType;
using RankingTypeMetadata = logic::civilization::RankingTypeMetadata;
using RankingTypeUtil = logic::civilization::RankingTypeUtil;

/**
 * Returns the icon associated with [type], or `nullptr` when the metric relies on
 * text/stat glyph translation instead of a dedicated image.
 *
 * Mirrors `RankingType::getImage` 1:1.
 */
std::shared_ptr<gdx::Image> getRankingTypeImage(RankingType type);

} // namespace unciv::ui::screens::victoryscreen
