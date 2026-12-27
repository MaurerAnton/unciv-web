#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"
#include "gdx/Math.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/ui/components/UncivTooltip.hpp"
#include "unciv/ui/components/tilegroups/TileSetStrings.hpp"
#include "unciv/ui/components/tilegroups/WorldTileGroup.hpp"
#include "unciv/ui/components/widgets/ZoomableScrollPane.hpp"
#include "unciv/view/CombatantView.hpp"
#include "unciv/view/TileView.hpp"

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace unciv::ui::screens::worldscreen::bottombar {

/**
 * Combat animation actions, damage label rendering, and animated health bar builder
 * used by `BattleTable`.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.bottombar.BattleTableHelpers` 1:1.
 */
class BattleTableHelpers {
public:
    BattleTableHelpers() = delete;

    /**
     * Runtime callbacks decoupling `BattleTableHelpers` from the not-yet-translated
     * `WorldScreen` and `WorldMapHolder`.
     */
    struct RuntimeHooks {
        /** Mirrors `worldScreen.mapHolder.tileGroups[tileView]`. */
        std::function<components::tilegroups::WorldTileGroup*(
            WorldScreen& worldScreen, const view::TileView& tileView)>
            getTileGroup;

        /** Mirrors `worldScreen.mapHolder.currentTileSetStrings`. */
        std::function<components::tilegroups::TileSetStrings*(WorldScreen& worldScreen)>
            getCurrentTileSetStrings;

        /** Mirrors `worldScreen.stage`. */
        std::function<gdx::Stage*(WorldScreen& worldScreen)> getWorldScreenStage;
    };

    /**
     * Smoothly lerps a set of actors between their original colors and `Color::RED`.
     * Mirrors `BattleTableHelpers.FlashRedAction : FloatAction`.
     */
    class FlashRedAction : public components::widgets::ZoomableScrollPane::FloatAction {
    public:
        FlashRedAction(
            float start,
            float end,
            gdx::OrderedMap<std::shared_ptr<gdx::Actor>, gdx::Color> actorsToOriginalColors);
        ~FlashRedAction() override = default;

    protected:
        void update(float percent) override;

    private:
        void updateRedPercent(float percent);

        gdx::OrderedMap<std::shared_ptr<gdx::Actor>, gdx::Color> actorsToOriginalColors_;
    };

    /**
     * Displaces a list of actors along a movement vector using sine interpolation.
     * Mirrors `BattleTableHelpers.MoveActorsAction : RelativeTemporalAction`.
     */
    class MoveActorsAction : public components::TemporalAction {
    public:
        MoveActorsAction(std::vector<std::shared_ptr<gdx::Actor>> actorsToMove,
                         gdx::Vector2 movementVector);
        ~MoveActorsAction() override = default;

    protected:
        void begin() override;
        void update(float percent) override;
        void updateRelative(float percentDelta);

    private:
        std::vector<std::shared_ptr<gdx::Actor>> actorsToMove_;
        gdx::Vector2 movementVector_;
        float lastPercent_ = 0.0f;
    };

    /**
     * Sequential frame-by-frame attack sprite animation played over defender actors when
     * the active tileset/unitset provides `-attack-1`, `-attack-2`, ... textures.
     * Mirrors `BattleTableHelpers.AttackAnimationAction : SequenceAction`.
     */
    class AttackAnimationAction : public gdx::Action {
    public:
        AttackAnimationAction(std::shared_ptr<const view::CombatantView> attacker,
                              const std::vector<std::shared_ptr<gdx::Actor>>& defenderActors,
                              components::tilegroups::TileSetStrings& currentTileSetStrings);
        ~AttackAnimationAction() override = default;

        void addAction(std::shared_ptr<gdx::Action> action);
        bool act(float delta) override;

    private:
        std::optional<std::string> getAttackAnimationLocation();

        std::shared_ptr<const view::CombatantView> attacker_;
        components::tilegroups::TileSetStrings& currentTileSetStrings_;
        std::vector<std::shared_ptr<gdx::Action>> actions_;
        std::size_t currentIndex_ = 0;
    };

    /**
     * Schedules the battle animation on the GL thread so it runs after `WorldScreen::update()`,
     * when the attacker's sprite group has been created on its post-move tile.
     * Mirrors `fun WorldScreen.battleAnimationDeferred(...)`.
     */
    static void battleAnimationDeferred(WorldScreen& worldScreen,
                                        std::shared_ptr<view::CombatantView> attacker,
                                        int damageToAttacker,
                                        std::shared_ptr<view::CombatantView> defender,
                                        int damageToDefender);

    /**
     * Builds an animated battle preview health bar showing remaining, uncertain, damaged,
     * and already-missing health segments.
     */
    static std::shared_ptr<gdx::Table> getHealthBar(int maxHealth,
                                                    int currentHealth,
                                                    int maxRemainingHealth,
                                                    int minRemainingHealth,
                                                    bool forDefender = false);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    /** Duration of the red-tint transition, used once per direction. */
    static constexpr float flashRedDuration_ = 0.2f;
    /** Duration of the attacker displacement, used once per direction. */
    static constexpr float moveActorsDuration_ = 0.3f;
    /** Max distance of the attacker displacement, in world coords. */
    static constexpr float moveActorsDisplacement_ = 10.0f;
    /** If a mod provides attack animations (e.g. swinging a sword), they're played with this duration per frame. */
    static constexpr float attackAnimationFrameDuration_ = 0.1f;
    /** Duration a damage number label is visible. */
    static constexpr float damageLabelDuration_ = 1.2f;
    /** Size of a damage number label - currently fixed independent of map zoom. */
    static constexpr int damageLabelFontSize_ = 40;
    /** Total distance a damage number label is displaced upwards during that time in world coords. */
    static constexpr float damageLabelDisplacement_ = 90.0f;

    /** The animation for the Damage labels. */
    class DamageLabelAnimation : public components::TemporalAction {
    public:
        explicit DamageLabelAnimation(const gdx::WidgetGroup& actor);
        ~DamageLabelAnimation() override = default;

    protected:
        void update(float percent) override;
        void end() override;

    private:
        float startX_ = 0.0f;
        float startY_ = 0.0f;
    };

    static void battleAnimation(WorldScreen& worldScreen,
                                const std::shared_ptr<view::CombatantView>& attacker,
                                int damageToAttacker,
                                const std::shared_ptr<view::CombatantView>& defender,
                                int damageToDefender);

    static void createDamageLabel(int damage, gdx::Actor& target);
};

} // namespace unciv::ui::screens::worldscreen::bottombar
