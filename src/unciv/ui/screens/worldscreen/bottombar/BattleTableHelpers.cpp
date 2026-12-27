#include "unciv/ui/screens/worldscreen/bottombar/BattleTableHelpers.hpp"

#include "unciv/UncivGame.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/tilegroups/layers/TileLayerMisc.hpp"
#include "unciv/ui/components/tilegroups/layers/TileLayerUnitSprite.hpp"
#include "unciv/ui/components/widgets/ShadowedLabel.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/utils/Concurrency.hpp"
#include "unciv/view/ForeignMapUnitView.hpp"

#include <algorithm>
#include <mutex>
#include <utility>

namespace unciv::ui::screens::worldscreen::bottombar {

namespace {

std::mutex& battleTableHelpersHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

BattleTableHelpers::RuntimeHooks& battleTableHelpersHooksSlot() {
    static BattleTableHelpers::RuntimeHooks hooks;
    return hooks;
}

BattleTableHelpers::RuntimeHooks currentBattleTableHelpersHooks() {
    std::lock_guard<std::mutex> lock(battleTableHelpersHooksMutex());
    return battleTableHelpersHooksSlot();
}

/** LibGDX-equivalent SizeByAction (relative width/height change over duration). */
class SizeByAction final : public components::TemporalAction {
public:
    SizeByAction(float amountWidth, float amountHeight, float duration = 0.0f)
        : components::TemporalAction(duration),
          amountWidth_(amountWidth),
          amountHeight_(amountHeight) {}

protected:
    void begin() override { lastPercent_ = 0.0f; }

    void update(float percent) override {
        const float percentDelta = percent - lastPercent_;
        lastPercent_ = percent;
        if (gdx::Actor* target = getActor()) {
            target->setSize(
                target->getWidth() + amountWidth_ * percentDelta,
                target->getHeight() + amountHeight_ * percentDelta);
        }
    }

private:
    float amountWidth_ = 0.0f;
    float amountHeight_ = 0.0f;
    float lastPercent_ = 0.0f;
};

/** LibGDX-equivalent MoveByAction (relative x/y change over duration). */
class MoveByAction final : public components::TemporalAction {
public:
    MoveByAction(float amountX, float amountY, float duration = 0.0f)
        : components::TemporalAction(duration),
          amountX_(amountX),
          amountY_(amountY) {}

protected:
    void begin() override { lastPercent_ = 0.0f; }

    void update(float percent) override {
        const float percentDelta = percent - lastPercent_;
        lastPercent_ = percent;
        if (gdx::Actor* target = getActor()) {
            target->moveBy(amountX_ * percentDelta, amountY_ * percentDelta);
        }
    }

private:
    float amountX_ = 0.0f;
    float amountY_ = 0.0f;
    float lastPercent_ = 0.0f;
};

/** LibGDX-equivalent ColorAction (interpolates actor color to endColor over duration). */
class ColorAction final : public components::TemporalAction {
public:
    ColorAction(gdx::Color endColor, float duration)
        : components::TemporalAction(duration), endColor_(endColor) {}

protected:
    void begin() override {
        if (const gdx::Actor* target = getActor()) {
            startColor_ = target->getColor();
        }
    }

    void update(float percent) override {
        gdx::Actor* target = getActor();
        if (target == nullptr) {
            return;
        }
        if (percent == 0.0f) {
            target->setColor(startColor_);
        } else if (percent == 1.0f) {
            target->setColor(endColor_);
        } else {
            target->setColor(
                startColor_.r + (endColor_.r - startColor_.r) * percent,
                startColor_.g + (endColor_.g - startColor_.g) * percent,
                startColor_.b + (endColor_.b - startColor_.b) * percent,
                startColor_.a + (endColor_.a - startColor_.a) * percent);
        }
    }

private:
    gdx::Color startColor_ = gdx::Color::WHITE;
    gdx::Color endColor_ = gdx::Color::WHITE;
};

/** LibGDX-equivalent Actions.forever(Actions.sequence(color(c1, d1), color(c2, d2))). */
class ForeverColorPulseAction final : public gdx::Action {
public:
    ForeverColorPulseAction(gdx::Color firstColor,
                            float firstDuration,
                            gdx::Color secondColor,
                            float secondDuration)
        : firstColor_(firstColor),
          firstDuration_(firstDuration),
          secondColor_(secondColor),
          secondDuration_(secondDuration) {}

    bool act(float delta) override {
        if (actor_ == nullptr) {
            return true;
        }
        if (!currentCycle_) {
            currentCycle_ = gdx::Actions::sequence({
                std::make_shared<ColorAction>(firstColor_, firstDuration_),
                std::make_shared<ColorAction>(secondColor_, secondDuration_)
            });
            currentCycle_->setActor(actor_);
        }
        if (currentCycle_->act(delta)) {
            currentCycle_.reset();
        }
        return false; // Repeat forever
    }

private:
    gdx::Color firstColor_;
    float firstDuration_ = 0.0f;
    gdx::Color secondColor_;
    float secondDuration_ = 0.0f;
    std::shared_ptr<gdx::Action> currentCycle_;
};

std::vector<std::shared_ptr<gdx::Actor>> getMapActorsForCombatant(
    WorldScreen& worldScreen,
    const BattleTableHelpers::RuntimeHooks& hooks,
    const view::CombatantView& combatant) {
    std::vector<std::shared_ptr<gdx::Actor>> actors;
    if (!hooks.getTileGroup) {
        return actors;
    }
    components::tilegroups::WorldTileGroup* tileGroup =
        hooks.getTileGroup(worldScreen, combatant.getTile());
    if (tileGroup == nullptr) {
        return actors;
    }
    if (combatant.isCity()) {
        if (tileGroup->layerImprovement) {
            if (auto icon = tileGroup->layerImprovement->getImprovementIcon()) {
                actors.push_back(std::move(icon));
            }
        }
    } else if (const auto* unitCombatant =
                   dynamic_cast<const view::MapUnitCombatantView*>(&combatant)) {
        if (!unitCombatant->getUnitView().isAirUnit() && tileGroup->layerUnitArt) {
            if (auto slot = tileGroup->layerUnitArt->getSpriteSlot(unitCombatant->getUnitView())) {
                if (slot->spriteGroup) {
                    for (const auto& child : slot->spriteGroup->getChildren()) {
                        if (child) {
                            actors.push_back(child);
                        }
                    }
                }
            }
        }
    }
    return actors;
}

} // namespace

// ============================================================================
// RuntimeHooks
// ============================================================================

void BattleTableHelpers::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(battleTableHelpersHooksMutex());
    battleTableHelpersHooksSlot() = std::move(hooks);
}

BattleTableHelpers::RuntimeHooks BattleTableHelpers::getRuntimeHooks() {
    return currentBattleTableHelpersHooks();
}

void BattleTableHelpers::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(battleTableHelpersHooksMutex());
    battleTableHelpersHooksSlot() = RuntimeHooks{};
}

// ============================================================================
// FlashRedAction
// ============================================================================

BattleTableHelpers::FlashRedAction::FlashRedAction(
    float start,
    float end,
    gdx::OrderedMap<std::shared_ptr<gdx::Actor>, gdx::Color> actorsToOriginalColors)
    : components::widgets::ZoomableScrollPane::FloatAction(
          start, end, flashRedDuration_, gdx::Interpolation::sine),
      actorsToOriginalColors_(std::move(actorsToOriginalColors)) {}

void BattleTableHelpers::FlashRedAction::updateRedPercent(float percent) {
    const float redAmount = getStart() + percent * (getEnd() - getStart());
    for (const auto& [actor, color] : actorsToOriginalColors_) {
        if (actor) {
            actor->setColor(color.cpy().lerp(gdx::Color::RED, redAmount));
        }
    }
}

void BattleTableHelpers::FlashRedAction::update(float percent) {
    updateRedPercent(percent);
}

// ============================================================================
// MoveActorsAction
// ============================================================================

BattleTableHelpers::MoveActorsAction::MoveActorsAction(
    std::vector<std::shared_ptr<gdx::Actor>> actorsToMove,
    gdx::Vector2 movementVector)
    : components::TemporalAction(moveActorsDuration_, gdx::Interpolation::sine),
      actorsToMove_(std::move(actorsToMove)),
      movementVector_(movementVector) {}

void BattleTableHelpers::MoveActorsAction::begin() {
    lastPercent_ = 0.0f;
}

void BattleTableHelpers::MoveActorsAction::update(float percent) {
    updateRelative(percent - lastPercent_);
    lastPercent_ = percent;
}

void BattleTableHelpers::MoveActorsAction::updateRelative(float percentDelta) {
    for (const auto& actor : actorsToMove_) {
        if (actor) {
            actor->moveBy(movementVector_.x * percentDelta, movementVector_.y * percentDelta);
        }
    }
}

// ============================================================================
// AttackAnimationAction
// ============================================================================

BattleTableHelpers::AttackAnimationAction::AttackAnimationAction(
    std::shared_ptr<const view::CombatantView> attacker,
    const std::vector<std::shared_ptr<gdx::Actor>>& defenderActors,
    components::tilegroups::TileSetStrings& currentTileSetStrings)
    : attacker_(std::move(attacker)),
      currentTileSetStrings_(currentTileSetStrings) {
    if (!defenderActors.empty() && attacker_) {
        const auto attackAnimationLocation = getAttackAnimationLocation();
        if (attackAnimationLocation.has_value()) {
            int i = 1;
            while (images::ImageGetter::imageExists(
                *attackAnimationLocation + std::to_string(i))) {
                auto image = images::ImageGetter::getImage(
                    *attackAnimationLocation + std::to_string(i));
                gdx::Group* defenderParentGroup =
                    defenderActors.front() ? defenderActors.front()->getParent() : nullptr;

                addAction(gdx::Actions::run([defenderParentGroup, image]() {
                    if (defenderParentGroup != nullptr && image != nullptr) {
                        defenderParentGroup->addActor(image);
                    }
                }));
                addAction(gdx::Actions::delay(attackAnimationFrameDuration_));
                addAction(gdx::Actions::run([image]() {
                    if (image != nullptr) {
                        image->remove();
                    }
                }));
                ++i;
            }
        }
    }
}

void BattleTableHelpers::AttackAnimationAction::addAction(std::shared_ptr<gdx::Action> action) {
    if (action) {
        actions_.push_back(std::move(action));
    }
}

bool BattleTableHelpers::AttackAnimationAction::act(float delta) {
    while (currentIndex_ < actions_.size()) {
        auto& action = actions_[currentIndex_];
        if (!action) {
            ++currentIndex_;
            continue;
        }
        action->setActor(actor_);
        if (!action->act(delta)) {
            return false;
        }
        ++currentIndex_;
    }
    return true;
}

std::optional<std::string> BattleTableHelpers::AttackAnimationAction::getAttackAnimationLocation() {
    auto getLocation = [this](const std::string& name) {
        return currentTileSetStrings_.getString(
            currentTileSetStrings_.unitsLocation, name, std::string("-attack-"));
    };

    if (dynamic_cast<const view::MapUnitCombatantView*>(attacker_.get()) != nullptr) {
        const std::string unitSpecificAttackAnimationLocation =
            getLocation(attacker_->getCombatantName());
        if (images::ImageGetter::imageExists(unitSpecificAttackAnimationLocation + "1")) {
            return unitSpecificAttackAnimationLocation;
        }
    }

    const std::string unitTypeAttackAnimationLocation =
        getLocation(attacker_->getUnitType().name);
    if (images::ImageGetter::imageExists(unitTypeAttackAnimationLocation + "1")) {
        return unitTypeAttackAnimationLocation;
    }
    return std::nullopt;
}

// ============================================================================
// DamageLabelAnimation
// ============================================================================

BattleTableHelpers::DamageLabelAnimation::DamageLabelAnimation(const gdx::WidgetGroup& actor)
    : components::TemporalAction(damageLabelDuration_),
      startX_(actor.getX()),
      startY_(actor.getY()) {}

void BattleTableHelpers::DamageLabelAnimation::update(float percent) {
    gdx::Actor* target = getActor();
    if (target == nullptr) {
        return;
    }
    target->getColor().a = gdx::Interpolation::fade.apply(1.0f - percent);
    target->setPosition(startX_, startY_ + percent * damageLabelDisplacement_);
}

void BattleTableHelpers::DamageLabelAnimation::end() {
    if (gdx::Actor* target = getActor()) {
        target->remove();
    }
}

// ============================================================================
// Battle animations & health bar
// ============================================================================

void BattleTableHelpers::battleAnimationDeferred(WorldScreen& worldScreen,
                                                 std::shared_ptr<view::CombatantView> attacker,
                                                 int damageToAttacker,
                                                 std::shared_ptr<view::CombatantView> defender,
                                                 int damageToDefender) {
    // This ensures that we schedule the animation to happen AFTER the worldscreen.update(),
    // where the spriteGroup of the attacker is created on the tile it moves to
    utils::Concurrency::runOnGLThread(
        [&worldScreen,
         attacker = std::move(attacker),
         damageToAttacker,
         defender = std::move(defender),
         damageToDefender]() {
            battleAnimation(worldScreen, attacker, damageToAttacker, defender, damageToDefender);
        });
}

void BattleTableHelpers::battleAnimation(WorldScreen& worldScreen,
                                         const std::shared_ptr<view::CombatantView>& attacker,
                                         int damageToAttacker,
                                         const std::shared_ptr<view::CombatantView>& defender,
                                         int damageToDefender) {
    if (!attacker || !defender) {
        return;
    }
    const RuntimeHooks hooks = currentBattleTableHelpersHooks();

    gdx::OrderedMap<std::shared_ptr<gdx::Actor>, gdx::Color> actorsToFlashRed;
    if (damageToDefender != 0) {
        for (const auto& actor : getMapActorsForCombatant(worldScreen, hooks, *defender)) {
            if (actor) {
                actorsToFlashRed.insertOrAssign(actor, actor->getColor().cpy());
            }
        }
    }
    if (damageToAttacker != 0) {
        for (const auto& actor : getMapActorsForCombatant(worldScreen, hooks, *attacker)) {
            if (actor) {
                actorsToFlashRed.insertOrAssign(actor, actor->getColor().cpy());
            }
        }
    }

    std::vector<std::shared_ptr<gdx::Actor>> actorsToMove =
        getMapActorsForCombatant(worldScreen, hooks, *attacker);

    const logic::map::HexCoord attackVectorHexCoords =
        defender->getTile().position().minus(attacker->getTile().position());
    const gdx::Vector2 attackVectorWorldCoords =
        logic::map::HexMath::hex2WorldCoords(attackVectorHexCoords)
            .nor() // normalize vector to length of "1"
            .scl(moveActorsDisplacement_);

    components::tilegroups::WorldTileGroup* attackerGroup =
        hooks.getTileGroup ? hooks.getTileGroup(worldScreen, attacker->getTile()) : nullptr;
    components::tilegroups::WorldTileGroup* defenderGroup =
        hooks.getTileGroup ? hooks.getTileGroup(worldScreen, defender->getTile()) : nullptr;
    const bool hideDefenderDamage =
        defender->isDefeated() &&
        attacker->getTile().position() == defender->getTile().position();

    gdx::Stage* stage = hooks.getWorldScreenStage ? hooks.getWorldScreenStage(worldScreen) : nullptr;
    if (stage == nullptr || !stage->getRoot()) {
        return;
    }

    std::vector<std::shared_ptr<gdx::Action>> parallelActions;
    parallelActions.push_back(std::make_shared<MoveActorsAction>(
        actorsToMove, attackVectorWorldCoords.cpy().scl(-1.0f)));

    if (hooks.getCurrentTileSetStrings) {
        if (auto* currentTileSetStrings = hooks.getCurrentTileSetStrings(worldScreen)) {
            parallelActions.push_back(std::make_shared<AttackAnimationAction>(
                attacker,
                damageToDefender != 0
                    ? getMapActorsForCombatant(worldScreen, hooks, *defender)
                    : std::vector<std::shared_ptr<gdx::Actor>>{},
                *currentTileSetStrings));
            parallelActions.push_back(std::make_shared<AttackAnimationAction>(
                defender,
                damageToAttacker != 0
                    ? getMapActorsForCombatant(worldScreen, hooks, *attacker)
                    : std::vector<std::shared_ptr<gdx::Actor>>{},
                *currentTileSetStrings));
        }
    }

    parallelActions.push_back(gdx::Actions::sequence({
        std::make_shared<FlashRedAction>(0.0f, 1.0f, actorsToFlashRed),
        std::make_shared<FlashRedAction>(1.0f, 0.0f, actorsToFlashRed)
    }));

    stage->getRoot()->addAction(gdx::Actions::sequence({
        std::make_shared<MoveActorsAction>(std::move(actorsToMove), attackVectorWorldCoords),
        gdx::Actions::run(
            [damageToAttacker, attackerGroup, hideDefenderDamage, damageToDefender, defenderGroup]() {
                if (attackerGroup != nullptr) {
                    createDamageLabel(damageToAttacker, *attackerGroup);
                }
                if (!hideDefenderDamage && defenderGroup != nullptr) {
                    createDamageLabel(damageToDefender, *defenderGroup);
                }
            }),
        // While the unit is moving back to its normal position, we flash the damages on both units
        gdx::Actions::parallel(std::move(parallelActions))
    }));
}

void BattleTableHelpers::createDamageLabel(int damage, gdx::Actor& target) {
    if (damage == 0) {
        return;
    }

    auto container = std::make_shared<components::widgets::ShadowedLabel>(
        models::translations::tr(-damage), damageLabelFontSize_, gdx::Color::RED);
    const gdx::Vector2 targetRight =
        target.localToStageCoordinates(gdx::Vector2(target.getWidth(), target.getHeight() * 0.5f));
    container->setPosition(targetRight.x, targetRight.y, gdx::Align::center);
    if (gdx::Stage* st = target.getStage()) {
        st->addActor(container);
    }

    container->addAction(std::make_shared<DamageLabelAnimation>(*container));
}

std::shared_ptr<gdx::Table> BattleTableHelpers::getHealthBar(int maxHealth,
                                                             int currentHealth,
                                                             int maxRemainingHealth,
                                                             int minRemainingHealth,
                                                             bool forDefender) {
    auto healthBar = std::make_shared<gdx::Table>();
    constexpr float totalWidth = 120.0f;

    auto addHealthToBar = [&](const std::shared_ptr<gdx::Image>& image, int amount) {
        const float width = maxHealth > 0
            ? (totalWidth * static_cast<float>(amount) / static_cast<float>(maxHealth))
            : 0.0f;
        healthBar->add(image).size(std::clamp(width, 0.0f, totalWidth), 4.0f);
    };

    auto animateHealth = [](const std::shared_ptr<gdx::Image>& health,
                            float healthDecreaseWidth,
                            float move) {
        if (!health) {
            return;
        }
        health->addAction(gdx::Actions::sequence({
            std::make_shared<SizeByAction>(healthDecreaseWidth, 0.0f),
            std::make_shared<SizeByAction>(-healthDecreaseWidth, 0.0f, 0.5f)
        }));
        health->addAction(gdx::Actions::sequence({
            std::make_shared<MoveByAction>(-move, 0.0f),
            std::make_shared<MoveByAction>(move, 0.0f, 0.5f)
        }));
    };

    auto damagedHealth = images::ImageGetter::getDot(gdx::Color::FIREBRICK);
    auto remainingHealthDot = images::ImageGetter::getDot(gdx::Color::GREEN);
    auto maybeDamagedHealth = images::ImageGetter::getDot(gdx::Color::ORANGE);
    auto missingHealth = images::ImageGetter::getDot(images::ImageGetter::charcoal());
    if (UncivGame::isCurrentInitialized() && UncivGame::current().settings.continuousRendering) {
        maybeDamagedHealth->addAction(std::make_shared<ForeverColorPulseAction>(
            gdx::Color::FIREBRICK, 0.7f, gdx::Color::ORANGE, 0.7f));
    }

    // Used for animation only
    const float healthDecreaseWidth =
        static_cast<float>(currentHealth - minRemainingHealth) * totalWidth / 100.0f;
    if (forDefender) {
        addHealthToBar(missingHealth, maxHealth - currentHealth);
        addHealthToBar(damagedHealth, currentHealth - maxRemainingHealth);
        addHealthToBar(maybeDamagedHealth, maxRemainingHealth - minRemainingHealth);
        addHealthToBar(remainingHealthDot, minRemainingHealth);

        remainingHealthDot->toFront();
        animateHealth(remainingHealthDot, healthDecreaseWidth, healthDecreaseWidth);
    } else {
        addHealthToBar(remainingHealthDot, minRemainingHealth);
        addHealthToBar(maybeDamagedHealth, maxRemainingHealth - minRemainingHealth);
        addHealthToBar(damagedHealth, currentHealth - maxRemainingHealth);
        addHealthToBar(missingHealth, maxHealth - currentHealth);

        remainingHealthDot->toFront();
        animateHealth(remainingHealthDot, healthDecreaseWidth, 0.0f);
    }
    healthBar->pack();
    return healthBar;
}

} // namespace unciv::ui::screens::worldscreen::bottombar
