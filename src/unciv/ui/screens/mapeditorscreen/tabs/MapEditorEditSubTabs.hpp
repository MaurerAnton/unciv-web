#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/ui/components/NonTransformGroup.hpp"
#include "unciv/ui/components/tilegroups/TileGroup.hpp"
#include "unciv/ui/components/widgets/TabbedPager.hpp"
#include "unciv/ui/objectdescriptions/FormattedLineListBuilder.hpp"
#include "unciv/ui/screens/mapeditorscreen/tabs/MapEditorOptionsTab.hpp"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace unciv::ui::screens::mapeditorscreen::tabs {

class MapEditorEditTab;

/**
 * Icon display mode mirroring `FormattedLine.IconDisplay`.
 */
enum class MarkupIconDisplay {
    All,
    NoLink,
    None
};

/**
 * Optional runtime hooks bridging `FormattedLine::render` and `MarkupRenderer::render`
 * across map editor tabs until `civilopediascreen` is translated.
 */
struct MapEditorMarkupRuntimeHooks {
    std::function<std::shared_ptr<gdx::Actor>(
        const objectdescriptions::FormattedLineData& line,
        float labelWidth,
        MarkupIconDisplay iconDisplay)>
        renderFormattedLine;

    std::function<std::shared_ptr<gdx::Table>(
        const std::vector<objectdescriptions::FormattedLineData>& lines,
        float labelWidth,
        float padding,
        MarkupIconDisplay iconDisplay,
        std::function<void(const std::string&)> linkAction)>
        renderMarkup;
};

void setMapEditorMarkupRuntimeHooks(MapEditorMarkupRuntimeHooks hooks);
MapEditorMarkupRuntimeHooks getMapEditorMarkupRuntimeHooks();
void resetMapEditorMarkupRuntimeHooks();

/** Standalone fallback mirroring `FormattedLine.render(labelWidth, iconDisplay)`. */
std::shared_ptr<gdx::Actor> renderFormattedLineFallback(
    const objectdescriptions::FormattedLineData& line,
    float labelWidth = 0.0f,
    MarkupIconDisplay iconDisplay = MarkupIconDisplay::All);

/** Standalone fallback mirroring `MarkupRenderer.render(lines, labelWidth, padding, iconDisplay, linkAction)`. */
std::shared_ptr<gdx::Table> renderMarkupFallback(
    const std::vector<objectdescriptions::FormattedLineData>& lines,
    float labelWidth = 0.0f,
    float padding = 2.5f,
    MarkupIconDisplay iconDisplay = MarkupIconDisplay::All,
    std::function<void(const std::string&)> linkAction = nullptr);

/**
 * Common interface implemented by all Map Editor Edit sub-tabs.
 * Mirrors `internal interface IMapEditorEditSubTabs`.
 */
class IMapEditorEditSubTabs {
public:
    virtual ~IMapEditorEditSubTabs() = default;
    virtual bool isDisabled() const = 0;
};

/** Implements the Map editor Edit-Terrains UI Tab. */
class MapEditorEditTerrainTab : public gdx::Table, public IMapEditorEditSubTabs {
public:
    MapEditorEditTerrainTab(MapEditorEditTab& editTab, const models::ruleset::Ruleset& ruleset);
    ~MapEditorEditTerrainTab() override = default;

    bool isDisabled() const override;

private:
    std::vector<const models::ruleset::tile::Terrain*> allTerrains() const;
    std::vector<objectdescriptions::FormattedLineData> getTerrains() const;

    MapEditorEditTab& editTab_;
    const models::ruleset::Ruleset& ruleset_;
};

/** Implements the Map editor Edit-Features UI Tab. */
class MapEditorEditFeaturesTab : public gdx::Table, public IMapEditorEditSubTabs {
public:
    MapEditorEditFeaturesTab(MapEditorEditTab& editTab, const models::ruleset::Ruleset& ruleset);
    ~MapEditorEditFeaturesTab() override = default;

    bool isDisabled() const override;

private:
    void addFeatures(const models::ruleset::tile::Terrain& firstFeature);
    std::vector<const models::ruleset::tile::Terrain*> allowedFeatures() const;
    std::vector<objectdescriptions::FormattedLineData> getFeatures() const;

    MapEditorEditTab& editTab_;
    const models::ruleset::Ruleset& ruleset_;
};

/** Implements the Map editor Edit-NaturalWonders UI Tab. */
class MapEditorEditWondersTab : public gdx::Table, public IMapEditorEditSubTabs {
public:
    MapEditorEditWondersTab(MapEditorEditTab& editTab, const models::ruleset::Ruleset& ruleset);
    ~MapEditorEditWondersTab() override = default;

    bool isDisabled() const override;

private:
    std::vector<const models::ruleset::tile::Terrain*> allowedWonders() const;
    std::vector<objectdescriptions::FormattedLineData> getWonders() const;

    MapEditorEditTab& editTab_;
    const models::ruleset::Ruleset& ruleset_;
};

/** Implements the Map editor Edit-Resources UI Tab. */
class MapEditorEditResourcesTab : public gdx::Table, public IMapEditorEditSubTabs {
public:
    MapEditorEditResourcesTab(MapEditorEditTab& editTab, const models::ruleset::Ruleset& ruleset);
    ~MapEditorEditResourcesTab() override = default;

    bool isDisabled() const override;

private:
    void addResources(const models::ruleset::tile::TileResource& firstResource);
    std::vector<const models::ruleset::tile::TileResource*> allowedResources() const;
    std::vector<objectdescriptions::FormattedLineData> getResources() const;

    MapEditorEditTab& editTab_;
    const models::ruleset::Ruleset& ruleset_;
};

/** Implements the Map editor Edit-Improvements UI Tab. */
class MapEditorEditImprovementsTab : public gdx::Table, public IMapEditorEditSubTabs {
public:
    MapEditorEditImprovementsTab(MapEditorEditTab& editTab,
                                 const models::ruleset::Ruleset& ruleset);
    ~MapEditorEditImprovementsTab() override = default;

    bool isDisabled() const override;

    static int improvementGroup(const models::ruleset::tile::TileImprovement& improvement);

private:
    void addImprovements(const models::ruleset::tile::TileImprovement& firstImprovement);
    std::vector<const models::ruleset::tile::TileImprovement*> allowedImprovements() const;
    std::vector<objectdescriptions::FormattedLineData> getImprovements() const;

    MapEditorEditTab& editTab_;
    const models::ruleset::Ruleset& ruleset_;
};

/** Implements the Map editor Edit-StartingLocations UI Tab. */
class MapEditorEditStartsTab : public gdx::Table, public IMapEditorEditSubTabs {
public:
    MapEditorEditStartsTab(MapEditorEditTab& editTab, const models::ruleset::Ruleset& ruleset);
    ~MapEditorEditStartsTab() override = default;

    bool isDisabled() const override;

private:
    static std::string spectatorToAnyCiv(const std::string& nationName);

    void addNations(const models::ruleset::nation::Nation& firstNation);
    std::vector<const models::ruleset::nation::Nation*> allowedNations() const;
    std::vector<objectdescriptions::FormattedLineData> getNations() const;
    void addUsage();

    MapEditorEditTab& editTab_;
    const models::ruleset::Ruleset& ruleset_;
    models::metadata::LocaleCollator collator_;
    ButtonGroup<gdx::CheckBox> usageOptionGroup_;
};

/** Implements the Map editor Edit-Rivers UI Tab. */
class MapEditorEditRiversTab : public gdx::Table,
                               public IMapEditorEditSubTabs,
                               public components::widgets::TabbedPager::IPageExtensions {
public:
    MapEditorEditRiversTab(MapEditorEditTab& editTab, const models::ruleset::Ruleset& ruleset);
    ~MapEditorEditRiversTab() override = default;

    bool isDisabled() const override;

    void activated(int index,
                   const std::string& caption,
                   components::widgets::TabbedPager& pager) override;

private:
    enum class RiverEdge {
        Left,
        Bottom,
        Right,
        All
    };

    static models::ruleset::tile::Terrain selectShowOnTerrain(
        const models::ruleset::Ruleset& ruleset);

    std::shared_ptr<components::tilegroups::TileGroup> makeTileGroup(
        logic::map::tile::Tile tile) const;
    std::shared_ptr<components::tilegroups::TileGroup> getTileGroupWithRivers(
        RiverEdge edge) const;
    std::shared_ptr<gdx::Group> getRemoveRiverIcon() const;
    std::shared_ptr<components::NonTransformGroup> getRiverIcon(RiverEdge edge) const;

    MapEditorEditTab& editTab_;
    const models::ruleset::Ruleset& ruleset_;
    float iconSize_ = 50.0f;
    models::ruleset::tile::Terrain showOnTerrain_;
};

/** Implements the Map editor Edit-Units UI Tab. */
class MapEditorEditUnitsTab : public gdx::Table, public IMapEditorEditSubTabs {
public:
    MapEditorEditUnitsTab(MapEditorEditTab& editTab, const models::ruleset::Ruleset& ruleset);
    ~MapEditorEditUnitsTab() override = default;

    bool isDisabled() const override;

private:
    MapEditorEditTab& editTab_;
    const models::ruleset::Ruleset& ruleset_;
};

} // namespace unciv::ui::screens::mapeditorscreen::tabs
