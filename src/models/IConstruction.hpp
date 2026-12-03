#pragma once

#include <string>

namespace unciv {

// Everything a city can spend its production on. The name comes from
// ICivilopedia, which both buildings and units already implement. Upstream split buildings and
// units into two types that both answer these questions themselves
// (f30ade602), so that a city only has to hold its own state:
// may I build it, what does it cost, and what happens when it is finished.
class IConstruction {
public:
    virtual ~IConstruction() = default;

    // How much production the construction needs before it is finished.
    virtual int getProductionCost() const = 0;
    // What buying it outright costs - the same rounded formula for everything.
    virtual int getGoldCost() const = 0;
    virtual bool isBuildable(class CityBuildings* constructions) const = 0;
    virtual void postBuildEvent(class CityBuildings* constructions) const = 0;
};

} // namespace unciv
