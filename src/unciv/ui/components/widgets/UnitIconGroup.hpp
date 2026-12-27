#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/ui/components/NonTransformGroup.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace unciv::view {
class ForeignMapUnitView;
} // namespace unciv::view

namespace unciv::ui::components::widgets {

/**
 * Abstract read-only view adapter decoupling UnitIconGroup from ForeignMapUnitView /
 * MapUnitView until those view headers are translated, while supporting direct MapUnit
 * construction as well as ForeignMapUnitView hook bridging.
 */
struct UnitIconViewData {
    std::string name;
    const models::ruleset::unit::BaseUnit* baseUnit = nullptr;
    std::string civID;
    gdx::Color civInnerColor = gdx::Color::BLACK;
    gdx::Color civOuterColor = gdx::Color::WHITE;
    int unitHealth = 100;
    bool isEmbarked = false;
    bool isFortified = false;
    bool isGuarding = false;
    bool isCivilian = false;
    bool isIdle = false;
    bool hasMovement = false;

    // Own-unit / MapUnitView-visible action state (populated only when tryGetMapUnitView() is non-null).
    bool hasOwnUnitView = false;
    std::optional<std::string> action;
    bool canBuildCurrentImprovement = false;
    std::optional<std::string> improvementInProgress;
    bool isEscorting = false;
    bool isMoving = false;
    bool isExploring = false;
    bool isAutomated = false;

    /** Builds UnitIconViewData directly from a MapUnit (useful for tests and standalone engine UI). */
    static UnitIconViewData fromMapUnit(const logic::map::mapunit::MapUnit& unit,
                                        bool includeOwnUnitActions = true);
};

/**
 * Displays a unit's icon, flag background, selection glow, health bar, and current action badge.
 *
 * Mirrors com.unciv.ui.components.widgets.UnitIconGroup 1:1.
 */
class UnitIconGroup : public NonTransformGroup {
public:
    /**
     * Optional runtime callbacks decoupling UnitIconGroup from ForeignMapUnitView (not yet
     * translated in this batch) when constructed from a ForeignMapUnitView pointer/reference.
     */
    struct RuntimeHooks {
        /** Extracts all view fields needed by UnitIconGroup from a ForeignMapUnitView. */
        std::function<UnitIconViewData(const view::ForeignMapUnitView& unitView)>
            extractUnitViewData;

        /** Re-reads dynamic fields (isIdle, hasMovement) at selectUnit() time. */
        std::function<void(const view::ForeignMapUnitView& unitView, UnitIconViewData& outData)>
            refreshDynamicUnitState;
    };

    /**
     * Private-in-upstream FlagBackground image widget exposed as a nested class for clarity and testing.
     * Renders optional outline, outer flag tint, and inner flag (either scaled or dedicated Inner drawable).
     */
    class FlagBackground : public gdx::Image {
    public:
        std::shared_ptr<gdx::TextureRegionDrawable> drawableInner;

        gdx::Color innerColor = gdx::Color::WHITE;
        gdx::Color outerColor = gdx::Color::RED;
        gdx::Color outlineColor = gdx::Color::WHITE;

        bool drawOutline = false;

        FlagBackground(std::shared_ptr<gdx::TextureRegionDrawable> drawable, float size);
        ~FlagBackground() override = default;

        std::shared_ptr<gdx::TextureRegionDrawable> getTextureDrawable() const;
        void draw(gdx::SpriteBatch& batch, float parentAlpha) override;

    private:
        static constexpr float innerMultiplier_ = 0.88f;
        static constexpr float outlineMultiplier_ = 1.08f;

        float innerWidth_ = 0.0f;
        float innerHeight_ = 0.0f;
        float innerOffsetX_ = 0.0f;
        float innerOffsetY_ = 0.0f;

        float outlineWidth_ = 0.0f;
        float outlineHeight_ = 0.0f;
        float outlineOffsetX_ = 0.0f;
        float outlineOffsetY_ = 0.0f;
    };

    std::shared_ptr<gdx::Group> actionGroup;
    const float size;

    /** Primary constructor mirroring UnitIconGroup(unitView: ForeignMapUnitView, size: Float). */
    UnitIconGroup(const view::ForeignMapUnitView* unitView, float sizeVal);

    /** Convenience constructor using a direct UnitIconViewData snapshot. */
    UnitIconGroup(UnitIconViewData viewData, float sizeVal);

    /** Convenience constructor directly from a MapUnit. */
    UnitIconGroup(const logic::map::mapunit::MapUnit& unit,
                  float sizeVal,
                  bool includeOwnUnitActions = true);

    ~UnitIconGroup() override = default;

    const view::ForeignMapUnitView* getUnitView() const noexcept { return unitViewPtr_; }
    const UnitIconViewData& getViewData() const noexcept { return viewData_; }

    void highlightRed();
    void selectUnit();

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    void initializeWidget();
    std::shared_ptr<gdx::TextureRegionDrawable> getBackgroundDrawableForUnit() const;
    std::shared_ptr<gdx::TextureRegionDrawable> getBackgroundInnerDrawableForUnit() const;
    std::shared_ptr<gdx::Image> getBackgroundMaskForUnit() const;
    std::shared_ptr<gdx::Image> getBackgroundSelectionForUnit() const;
    std::shared_ptr<gdx::Image> getActionImage() const;

    const view::ForeignMapUnitView* unitViewPtr_ = nullptr;
    UnitIconViewData viewData_;

    std::shared_ptr<gdx::Image> flagIcon_;
    std::shared_ptr<FlagBackground> flagBg_;
    std::shared_ptr<gdx::Image> flagSelection_;
    std::shared_ptr<gdx::Image> flagMask_;
};

} // namespace unciv::ui::components::widgets
