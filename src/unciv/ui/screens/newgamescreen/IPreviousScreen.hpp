#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/models/metadata/GameSetupInfo.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"

namespace unciv::ui::screens::newgamescreen {

/**
 * Interface to implement for all screens using `GameOptionsTable` and `PlayerPickerTable`
 * for universal usage of those two tables.
 *
 * Mirrors `com.unciv.ui.screens.newgamescreen.IPreviousScreen` 1:1.
 */
class IPreviousScreen {
public:
    virtual ~IPreviousScreen();

    virtual models::metadata::GameSetupInfo& getGameSetupInfo() = 0;
    virtual const models::metadata::GameSetupInfo& getGameSetupInfo() const = 0;

    virtual gdx::Stage& getStage() = 0;
    virtual const gdx::Stage& getStage() const = 0;

    virtual models::ruleset::Ruleset& getRuleset() = 0;
    virtual const models::ruleset::Ruleset& getRuleset() const = 0;

    // Convenience Kotlin-style accessors mirroring `gameSetupInfo`, `stage`, and `ruleset`.
    models::metadata::GameSetupInfo& gameSetupInfo() { return getGameSetupInfo(); }
    const models::metadata::GameSetupInfo& gameSetupInfo() const { return getGameSetupInfo(); }

    gdx::Stage& stage() { return getStage(); }
    const gdx::Stage& stage() const { return getStage(); }

    models::ruleset::Ruleset& ruleset() { return getRuleset(); }
    const models::ruleset::Ruleset& ruleset() const { return getRuleset(); }
};

} // namespace unciv::ui::screens::newgamescreen
