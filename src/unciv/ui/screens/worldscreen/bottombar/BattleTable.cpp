#include "unciv/ui/screens/worldscreen/bottombar/BattleTable.hpp"

#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"
#include "gdx/Math.hpp"
#include "unciv/Constants.hpp"
#include "unciv/GUI.hpp"
#include "unciv/logic/battle/Battle.hpp"
#include "unciv/models/UncivSound.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/audio/SoundPlayer.hpp"
#include "unciv/ui/components/UncivTooltip.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/fonts/Fonts.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/widgets/UnitIconGroup.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/images/Portrait.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/worldscreen/bottombar/BattleTableHelpers.hpp"

#include <algorithm>
#include <cmath>
#include <mutex>
#include <utility>

namespace unciv::ui::screens::worldscreen::bottombar {

namespace {

std::mutex& battleTableHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

BattleTable::RuntimeHooks& battleTableHooksSlot() {
    static BattleTable::RuntimeHooks hooks;
    return hooks;
}

BattleTable::RuntimeHooks currentBattleTableHooks() {
    std::lock_guard<std::mutex> lock(battleTableHooksMutex());
    return battleTableHooksSlot();
}

/** LibGDX-equivalent AlphaAction with explicit Interpolation support. */
class InterpolatedAlphaAction final : public components::TemporalAction {
public:
    InterpolatedAlphaAction(float targetAlpha, float duration, gdx::Interpolation interp)
        : components::TemporalAction(duration, std::move(interp)),
          targetAlpha_(targetAlpha) {}

protected:
    void begin() override {
        if (const gdx::Actor* target = getActor()) {
            startAlpha_ = target->getColor().a;
        }
    }

    void update(float percent) override {
        if (gdx::Actor* target = getActor()) {
            target->getColor().a = startAlpha_ + (targetAlpha_ - startAlpha_) * percent;
        }
    }

private:
    float startAlpha_ = 1.0f;
    float targetAlpha_ = 1.0f;
};

/** LibGDX-equivalent ScaleToAction with explicit Interpolation support. */
class InterpolatedScaleToAction final : public components::TemporalAction {
public:
    InterpolatedScaleToAction(float targetScaleX,
                              float targetScaleY,
                              float duration,
                              gdx::Interpolation interp)
        : components::TemporalAction(duration, std::move(interp)),
          targetScaleX_(targetScaleX),
          targetScaleY_(targetScaleY) {}

protected:
    void begin() override {
        if (const gdx::Actor* target = getActor()) {
            startScaleX_ = target->getScaleX();
            startScaleY_ = target->getScaleY();
        }
    }

    void update(float percent) override {
        if (gdx::Actor* target = getActor()) {
            target->setScale(
                startScaleX_ + (targetScaleX_ - startScaleX_) * percent,
                startScaleY_ + (targetScaleY_ - startScaleY_) * percent);
        }
    }

private:
    float startScaleX_ = 1.0f;
    float startScaleY_ = 1.0f;
    float targetScaleX_ = 1.0f;
    float targetScaleY_ = 1.0f;
};

int avgInt(int a, int b) {
    return static_cast<int>(std::lround((static_cast<double>(a) + static_cast<double>(b)) / 2.0));
}

} // namespace

// ============================================================================
// RuntimeHooks
// ============================================================================

void BattleTable::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(battleTableHooksMutex());
    battleTableHooksSlot() = std::move(hooks);
}

BattleTable::RuntimeHooks BattleTable::getRuntimeHooks() {
    return currentBattleTableHooks();
}

void BattleTable::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(battleTableHooksMutex());
    battleTableHooksSlot() = RuntimeHooks{};
}

// ============================================================================
// BattleTable
// ============================================================================

BattleTable::BattleTable(WorldScreen& worldScreenRef)
    : worldScreen(worldScreenRef) {
    setVisible(false);
    gdx::Color tintColor = basescreen::BaseScreen::skinStrings.skinConfig.baseColor.cpy();
    tintColor.a = 0.8f;
    setBackground(basescreen::BaseScreen::skinStrings.getUiBackground(
        "WorldScreen/BattleTable", std::nullopt, tintColor));

    defaults().pad(5.0f);
    pad(5.0f);
    setTouchable(gdx::Touchable::enabled);

    if (gdx::Stage* worldStage = getWorldScreenStage()) {
        quarterScreen_ = worldStage->getWidth() / 4.0f;
    }
}

gdx::Stage* BattleTable::getWorldScreenStage() const {
    const RuntimeHooks hooks = currentBattleTableHooks();
    if (hooks.getWorldScreenStage) {
        return hooks.getWorldScreenStage(worldScreen);
    }
    const auto helperHooks = BattleTableHelpers::getRuntimeHooks();
    if (helperHooks.getWorldScreenStage) {
        return helperHooks.getWorldScreenStage(worldScreen);
    }
    return getStage();
}

std::optional<view::MapUnitView> BattleTable::getSelectedUnit() const {
    const RuntimeHooks hooks = currentBattleTableHooks();
    if (hooks.getSelectedUnit) {
        return hooks.getSelectedUnit(worldScreen);
    }
    return std::nullopt;
}

std::optional<view::CityView> BattleTable::getSelectedCity() const {
    const RuntimeHooks hooks = currentBattleTableHooks();
    if (hooks.getSelectedCity) {
        return hooks.getSelectedCity(worldScreen);
    }
    return std::nullopt;
}

view::TileView* BattleTable::getSelectedTile() const {
    const RuntimeHooks hooks = currentBattleTableHooks();
    if (hooks.getSelectedTile) {
        return hooks.getSelectedTile(worldScreen);
    }
    return nullptr;
}

view::CivView* BattleTable::getSelectedCivView() const {
    const RuntimeHooks hooks = currentBattleTableHooks();
    if (hooks.getSelectedCivView) {
        return hooks.getSelectedCivView(worldScreen);
    }
    return nullptr;
}

bool BattleTable::canChangeState() const {
    const RuntimeHooks hooks = currentBattleTableHooks();
    if (hooks.canChangeState) {
        return hooks.canChangeState(worldScreen);
    }
    const auto guiHooks = GUI::getRuntimeHooks();
    if (guiHooks.canWorldScreenChangeState) {
        return guiHooks.canWorldScreenChangeState(worldScreen);
    }
    return false;
}

bool BattleTable::isPlayersTurn() const {
    const RuntimeHooks hooks = currentBattleTableHooks();
    if (hooks.isPlayersTurn) {
        return hooks.isPlayersTurn(worldScreen);
    }
    const auto guiHooks = GUI::getRuntimeHooks();
    if (guiHooks.isWorldScreenPlayersTurn) {
        return guiHooks.isWorldScreenPlayersTurn(worldScreen);
    }
    return false;
}

void BattleTable::removeUnitActionOverlay() {
    const RuntimeHooks hooks = currentBattleTableHooks();
    if (hooks.removeUnitActionOverlay) {
        hooks.removeUnitActionOverlay(worldScreen);
    }
}

void BattleTable::setWorldScreenShouldUpdate(bool shouldUpdate) {
    const RuntimeHooks hooks = currentBattleTableHooks();
    if (hooks.setShouldUpdate) {
        hooks.setShouldUpdate(worldScreen, shouldUpdate);
        return;
    }
    const auto guiHooks = GUI::getRuntimeHooks();
    if (guiHooks.setWorldScreenShouldUpdate) {
        guiHooks.setWorldScreenShouldUpdate(worldScreen, shouldUpdate);
    }
}

void BattleTable::clearWorldScreenUndoCheckpoints() {
    const RuntimeHooks hooks = currentBattleTableHooks();
    if (hooks.clearUndoCheckpoints) {
        hooks.clearUndoCheckpoints(worldScreen);
        return;
    }
    const auto guiHooks = GUI::getRuntimeHooks();
    if (guiHooks.clearWorldScreenUndoCheckpoints) {
        guiHooks.clearWorldScreenUndoCheckpoints(worldScreen);
    }
}

components::tilegroups::WorldTileGroup* BattleTable::getTileGroup(
    const view::TileView& tileView) const {
    const RuntimeHooks hooks = currentBattleTableHooks();
    if (hooks.getTileGroup) {
        return hooks.getTileGroup(worldScreen, tileView);
    }
    const auto helperHooks = BattleTableHelpers::getRuntimeHooks();
    if (helperHooks.getTileGroup) {
        return helperHooks.getTileGroup(worldScreen, tileView);
    }
    return nullptr;
}

void BattleTable::addActorToTileGroupMap(std::shared_ptr<gdx::Actor> actor) {
    const RuntimeHooks hooks = currentBattleTableHooks();
    if (hooks.addActorToTileGroupMap) {
        hooks.addActorToTileGroupMap(worldScreen, std::move(actor));
    }
}

void BattleTable::hide() {
    setVisible(false);
    clearChildren();
    clearActions();
    clearListeners();
    pack();
}

void BattleTable::update() {
    if (quarterScreen_ <= 0.0f) {
        if (gdx::Stage* worldStage = getWorldScreenStage()) {
            quarterScreen_ = worldStage->getWidth() / 4.0f;
        }
    }

    const std::optional<view::MapUnitView> attackerUnitView = tryGetAttackerUnit();
    const std::optional<view::CityView> attackerCityView =
        !attackerUnitView.has_value() ? getSelectedCity() : std::nullopt;
    if (!attackerUnitView.has_value() && !attackerCityView.has_value()) {
        hide();
        return;
    }

    if (attackerUnitView.has_value()) {
        std::shared_ptr<view::MapUnitCombatantView> attacker = attackerUnitView->asCombatant();
        if (!attacker) {
            hide();
            return;
        }
        if (attackerUnitView->isNuclearWeapon()) {
            view::TileView* selectedTileView = getSelectedTile();
            if (selectedTileView == nullptr) {
                hide(); // no selected tile
                return;
            }
            const std::shared_ptr<view::TileView> unitTile = attackerUnitView->getTile();
            if (unitTile && *selectedTileView == *unitTile) {
                // mayUseNuke would test this again, but not actually seeing the nuke-yourself
                // table just by selecting the nuke is nicer
                hide();
                return;
            }
            simulateNuke(std::move(attacker), *selectedTileView);
        } else if (attackerUnitView->isPreparingAirSweep()) {
            view::TileView* selectedTileView = getSelectedTile();
            if (selectedTileView == nullptr) {
                hide(); // no selected tile
                return;
            }
            simulateAirsweep(std::move(attacker), *selectedTileView);
        } else {
            std::shared_ptr<view::CombatantView> defender = tryGetDefender();
            if (!defender) {
                hide();
                return;
            }
            // This seems inefficient as the tileToAttack is already known - but the method also
            // calculates tileToAttackFrom
            const view::TileView* tileToAttackFromPtr = nullptr;
            const auto attackableEnemies = attackerUnitView->getAttackableEnemies();
            for (const auto& enemy : attackableEnemies) {
                if (enemy && enemy->getTileToAttack() == defender->getTile()) {
                    tileToAttackFromPtr = &enemy->getTileToAttackFrom();
                    break;
                }
            }
            const std::shared_ptr<view::TileView> fallbackTile = attackerUnitView->getTile();
            if (tileToAttackFromPtr == nullptr) {
                if (!fallbackTile) {
                    hide();
                    return;
                }
                tileToAttackFromPtr = fallbackTile.get();
            }
            simulateBattle(std::move(attacker), std::move(defender), *tileToAttackFromPtr);
        }
    } else {
        std::shared_ptr<view::CityCombatantView> attacker = attackerCityView->asCombatant();
        std::shared_ptr<view::CombatantView> defender = tryGetDefender();
        if (!attacker || !defender || defender->isCity()) {
            hide();
            return;
        }
        const view::TileView& attackerTile = attacker->getTile();
        simulateBattle(std::move(attacker), std::move(defender), attackerTile);
    }

    setVisible(true);
    pack();

    gdx::Stage* st = getStage();
    if (st == nullptr) {
        st = getWorldScreenStage();
    }

    // Limit height - will force the reduction down to the modifier ScrollPanes
    // Calculating a cell maxHeight for the ScrollPanes before the pack might be faster,
    // but this is simpler.
    // Use a larger padding on top (10f) to make sure the addRoundCloseButton isn't clipped.
    if (st != nullptr && getHeight() > st->getHeight() - 15.0f) {
        setHeight(st->getHeight() - 15.0f);
        validate();
    }

    components::extensions::addBorderAllowOpacity(*this, 2.0f, gdx::Color::WHITE);
    components::extensions::addRoundCloseButton(*this, [this]() { setVisible(false); });

    if (st != nullptr) {
        setPosition(st->getWidth() / 2.0f - getWidth() / 2.0f, 5.0f);
    }
}

std::optional<view::MapUnitView> BattleTable::tryGetAttackerUnit() const {
    auto unit = getSelectedUnit();
    if (!unit.has_value()) {
        return std::nullopt;
    }
    // A selected unit may have just changed owner (gifted, captured) - it is then no longer
    // ours to attack with
    if (!unit->tryGetMapUnitView().has_value()) {
        return std::nullopt;
    }
    if (unit->isCivilian() || unit->hasUnique(models::ruleset::unique::UniqueType::CannotAttack)) {
        return std::nullopt;
    }
    return unit;
}

std::shared_ptr<view::CombatantView> BattleTable::tryGetDefender() const {
    view::TileView* selectedTileView = getSelectedTile();
    if (selectedTileView == nullptr) {
        return nullptr; // no selected tile
    }
    return tryGetDefenderAtTile(*selectedTileView, false);
}

std::shared_ptr<view::CombatantView> BattleTable::tryGetDefenderAtTile(
    const view::TileView& selectedTileView, bool includeFriendly) const {
    auto defenderView = selectedTileView.getCombatant();
    if (!defenderView) {
        return nullptr; // no visible combatant in tile
    }
    const view::CivView* attackerCivView = getSelectedCivView();
    if (!includeFriendly && attackerCivView != nullptr &&
        defenderView->getCivInfo() == *attackerCivView) {
        return nullptr; // no enemy combatant in tile
    }
    return defenderView;
}

std::shared_ptr<gdx::Actor> BattleTable::getIcon(const view::CombatantView& combatantView) const {
    if (const auto* unitCombatant =
            dynamic_cast<const view::MapUnitCombatantView*>(&combatantView)) {
        const auto& unitView = unitCombatant->getUnitView();
        const auto iconHooks = components::widgets::UnitIconGroup::getRuntimeHooks();
        if (iconHooks.extractUnitViewData) {
            return std::make_shared<components::widgets::UnitIconGroup>(&unitView, 25.0f);
        }
        return std::make_shared<components::widgets::UnitIconGroup>(
            unitView.unwrap(), 25.0f, unitView.tryGetMapUnitView().has_value());
    }
    return images::ImageGetter::getNationPortrait(combatantView.getCivInfo().getNation(), 25.0f);
}

std::shared_ptr<gdx::Table> BattleTable::createCombatantHeader(
    const view::CombatantView& combatantView) const {
    const std::string& civName = combatantView.getCivInfo().civName();
    const std::string combatantName = combatantView.getCombatantName();

    auto names = std::make_shared<gdx::Table>();
    if (civName != combatantName) {
        auto civLabel = components::extensions::toLabel(
            civName, gdx::Color::LIGHT_GRAY, 14, gdx::Align::left, true);
        civLabel->setWrap(true);
        names->add(civLabel).left().growX().row();
    }
    auto combatantLabel = components::extensions::toLabel(
        combatantName, gdx::Color::WHITE, Constants::defaultFontSize, gdx::Align::left, true);
    combatantLabel->setWrap(true);
    names->add(combatantLabel).left().growX();

    auto header = std::make_shared<gdx::Table>();
    header->add(getIcon(combatantView)).padRight(5.0f);
    header->add(names).left().growX().width(quarterScreen_);
    return header;
}

std::shared_ptr<gdx::Table> BattleTable::getModifierTable(const std::string& key, int value) const {
    auto table = std::make_shared<gdx::Table>();
    const std::string description = gdx::str::startsWith(key, "vs ")
        ? models::translations::tr(std::string("vs [") + key.substr(3) + "]")
        : models::translations::tr(key);
    const std::string percentage =
        std::string(value > 0 ? "+" : "") + std::to_string(value) + "%";
    // U+2B06 UPWARDS BLACK ARROW (\xE2\xAC\x86) / U+2B07 DOWNWARDS BLACK ARROW (\xE2\xAC\x87)
    auto upOrDownLabel = value > 0
        ? components::extensions::toLabel("\xE2\xAC\x86", gdx::Color::GREEN)
        : components::extensions::toLabel("\xE2\xAC\x87", gdx::Color::RED);

    table->add(upOrDownLabel);
    auto modifierLabel = components::extensions::toLabel(
        percentage + " " + description, gdx::Color::WHITE, 14);
    modifierLabel->setWrap(true);
    table->add(modifierLabel).width(quarterScreen_ - upOrDownLabel->getMinWidth());
    return table;
}

std::shared_ptr<components::widgets::AutoScrollPane> BattleTable::createModifiersScroll(
    const std::vector<std::shared_ptr<gdx::Table>>& modifiers,
    bool leftAligned) const {
    auto wrapper = std::make_shared<gdx::Table>();
    wrapper->defaults().pad(2.5f);
    wrapper->top();
    for (const auto& modifier : modifiers) {
        auto& cell = wrapper->add(modifier);
        if (leftAligned) {
            cell.left();
        }
        cell.row();
    }
    auto scroll = std::make_shared<components::widgets::AutoScrollPane>(
        wrapper, basescreen::BaseScreen::getSkin());
    scroll->setFadeScrollBars(false);
    scroll->setOverscroll(false, false);
    scroll->setScrollingDisabled(true, false);
    return scroll;
}

void BattleTable::simulateBattle(std::shared_ptr<view::CombatantView> attacker,
                                 std::shared_ptr<view::CombatantView> defender,
                                 const view::TileView& tileToAttackFromView) {
    clearChildren();
    clearActions();
    clearListeners();

    add(createCombatantHeader(*attacker));
    add(createCombatantHeader(*defender)).row();

    components::extensions::addSeparator(*this).pad(0.0f);

    const auto* attackerUnitCombatant =
        dynamic_cast<const view::MapUnitCombatantView*>(attacker.get());
    const auto* defenderUnitCombatant =
        dynamic_cast<const view::MapUnitCombatantView*>(defender.get());

    const std::string attackIcon = attacker->isRanged()
        ? components::fonts::Fonts::rangedStrengthStr
        : components::fonts::Fonts::strengthStr;
    // Use strength icon if attacker is melee, defender is melee, defender is a city,
    // or defender is embarked
    const std::string defenceIcon =
        (attacker->isRanged() && defender->isRanged() && !defender->isCity() &&
         !(defenderUnitCombatant != nullptr && defenderUnitCombatant->getUnitView().isEmbarked()))
        ? components::fonts::Fonts::rangedStrengthStr
        : components::fonts::Fonts::strengthStr;

    add(models::translations::tr(attacker->getAttackingStrength(*defender)) + attackIcon);
    add(models::translations::tr(defender->getDefendingStrength(*attacker)) + defenceIcon).row();

    std::vector<std::shared_ptr<gdx::Table>> attackerModifiers;
    for (const auto& entry : attacker->getAttackModifiers(*defender, tileToAttackFromView)) {
        attackerModifiers.push_back(getModifierTable(entry.first, entry.second));
    }
    std::vector<std::shared_ptr<gdx::Table>> defenderModifiers;
    if (!defender->isCity()) {
        for (const auto& entry : defender->getDefenceModifiers(*attacker, tileToAttackFromView)) {
            defenderModifiers.push_back(getModifierTable(entry.first, entry.second));
        }
    }

    add(createModifiersScroll(attackerModifiers)).pad(0.0f).fillY();
    add(createModifiersScroll(defenderModifiers)).pad(0.0f).fillY().row();

    if (!attackerModifiers.empty() || !defenderModifiers.empty()) {
        components::extensions::addSeparator(*this);
        const int attackerStrength = static_cast<int>(
            std::lround(attacker->getFinalAttackingStrength(*defender, tileToAttackFromView)));
        const int defenderStrength = static_cast<int>(
            std::lround(defender->getFinalDefendingStrength(*attacker, tileToAttackFromView)));
        add(models::translations::tr(attackerStrength) + attackIcon);
        add(models::translations::tr(defenderStrength) + defenceIcon).row();
    }

    // From Battle.addXp(), check for can't gain more XP from Barbarians
    if (attackerUnitCombatant != nullptr &&
        attackerUnitCombatant->getUnitView().hasReachedMaxXPFromBarbarians() &&
        defender->getCivInfo().isBarbarian()) {
        auto xpLabel = components::extensions::toLabel(
            "Cannot gain more XP from Barbarians", gdx::Color::WHITE, 16);
        xpLabel->setWrap(true);
        add(xpLabel).width(quarterScreen_);
        row();
    }

    const bool defenderIsCivilian =
        defenderUnitCombatant != nullptr && defenderUnitCombatant->getUnitView().isCivilian();
    if (!attacker->isRanged() &&
        (defenderIsCivilian || (defender->isCity() && defender->isDefeated()))) {
        add();
        const char* defeatedText = "Captured!";
        if (!defenderIsCivilian) {
            defeatedText = "Occupied!";
        } else if (defenderUnitCombatant != nullptr &&
                   defenderUnitCombatant->hasUnique(
                       models::ruleset::unique::UniqueType::Uncapturable)) {
            defeatedText = "";
        }
        add(components::extensions::toLabel(defeatedText));
    } else {
        int maxDamageToDefender =
            attacker->calculateDamageToDefender(*defender, tileToAttackFromView, 1.0f);
        int minDamageToDefender =
            attacker->calculateDamageToDefender(*defender, tileToAttackFromView, 0.0f);

        const int maxDamageToAttacker =
            attacker->calculateDamageToAttacker(*defender, tileToAttackFromView, 1.0f);
        const int minDamageToAttacker =
            attacker->calculateDamageToAttacker(*defender, tileToAttackFromView, 0.0f);

        if (!defender->isCity() && attackerUnitCombatant != nullptr &&
            attackerUnitCombatant->hasUnique(
                models::ruleset::unique::UniqueType::ExtraRangedAttack)) {
            auto extraLabel = components::extensions::toLabel(
                "Will perform an extra ranged attack", gdx::Color::WHITE, 16);
            extraLabel->setWrap(true);
            add(extraLabel).width(quarterScreen_);
            row();

            const auto [maxExtraDamageToDefender, minExtraDamageToDefender] =
                attackerUnitCombatant->getExtraRangedAttackBonusDamage(
                    *defender, tileToAttackFromView);
            maxDamageToDefender += maxExtraDamageToDefender;
            minDamageToDefender += minExtraDamageToDefender;
        }

        const int attackerHealth = attacker->getHealth();
        const int minRemainingLifeAttacker = std::max(attackerHealth - maxDamageToAttacker, 0);
        const int maxRemainingLifeAttacker = std::max(attackerHealth - minDamageToAttacker, 0);

        const int defenderHealth = defender->getHealth();
        const int minRemainingLifeDefender = std::max(defenderHealth - maxDamageToDefender, 0);
        const int maxRemainingLifeDefender = std::max(defenderHealth - minDamageToDefender, 0);

        add(BattleTableHelpers::getHealthBar(
            attacker->getMaxHealth(),
            attacker->getHealth(),
            maxRemainingLifeAttacker,
            minRemainingLifeAttacker));
        add(BattleTableHelpers::getHealthBar(
                defender->getMaxHealth(),
                defender->getHealth(),
                maxRemainingLifeDefender,
                minRemainingLifeDefender,
                true))
            .row();

        // Don't use original damage estimates - they're raw, before clamping to 0..max
        const int avgDamageToDefender = avgInt(
            defenderHealth - minRemainingLifeDefender,
            defenderHealth - maxRemainingLifeDefender);
        const int avgDamageToAttacker = avgInt(
            attackerHealth - minRemainingLifeAttacker,
            attackerHealth - maxRemainingLifeAttacker);

        // U+2192 RIGHTWARDS ARROW (\xE2\x86\x92)
        const std::string arrow = components::fonts::Fonts::rightArrowStr;

        if (minRemainingLifeAttacker == attackerHealth) {
            add(components::extensions::toLabel(attackerHealth));
        } else if (maxRemainingLifeAttacker == minRemainingLifeAttacker) {
            add(components::extensions::toLabel(
                std::to_string(attackerHealth) + " " + arrow + " " +
                std::to_string(maxRemainingLifeAttacker) + " (" +
                std::to_string(avgDamageToAttacker) + ")"));
        } else {
            add(components::extensions::toLabel(
                std::to_string(attackerHealth) + " " + arrow + " " +
                std::to_string(minRemainingLifeAttacker) + "-" +
                std::to_string(maxRemainingLifeAttacker) + " (~" +
                std::to_string(avgDamageToAttacker) + ")"));
        }

        if (minRemainingLifeDefender == maxRemainingLifeDefender) {
            add(components::extensions::toLabel(
                std::to_string(defenderHealth) + " " + arrow + " " +
                std::to_string(maxRemainingLifeDefender) + " (" +
                std::to_string(avgDamageToDefender) + ")"));
        } else {
            add(components::extensions::toLabel(
                std::to_string(defenderHealth) + " " + arrow + " " +
                std::to_string(minRemainingLifeDefender) + "-" +
                std::to_string(maxRemainingLifeDefender) + " (~" +
                std::to_string(avgDamageToDefender) + ")"));
        }
    }

    row().pad(5.0f);

    if (canChangeState()) {
        const std::string attackText = attacker->isCity() ? "Bombard" : "Attack";
        auto attackButton = components::extensions::toTextButton(attackText);
        attackButton->setColor(gdx::Color::RED);

        std::shared_ptr<view::AttackableTileView> attackableTileView;

        if (attacker->canAttack()) {
            if (attackerUnitCombatant != nullptr) {
                if (auto unitView = attackerUnitCombatant->getUnitView().tryGetMapUnitView()) {
                    const auto enemies = unitView->getAttackableEnemies();
                    for (const auto& enemy : enemies) {
                        if (enemy && enemy->getTileToAttack() == defender->getTile()) {
                            attackableTileView = enemy;
                            break;
                        }
                    }
                }
            } else if (const auto* attackerCityCombatant =
                           dynamic_cast<const view::CityCombatantView*>(attacker.get())) {
                const auto& cityView = attackerCityCombatant->getCityView();
                const auto bombardableTiles = cityView.getBombardableTiles();
                const bool canBombard = std::any_of(
                    bombardableTiles.begin(),
                    bombardableTiles.end(),
                    [&](const view::TileView& tile) { return tile == defender->getTile(); });
                if (canBombard) {
                    attackableTileView = std::make_shared<view::AttackableTileView>(
                        attackerCityCombatant->buildBombardAttackableTile(
                            defender->getTile(), *defender));
                }
            }
        }

        if (!isPlayersTurn() || !attackableTileView) {
            components::extensions::disable(*attackButton);
            if (auto lbl = attackButton->getLabel()) {
                lbl->setColor(gdx::Color::GRAY);
            }
        } else {
            // onAttackButtonClicked will play the sound
            components::input::onClick(
                *attackButton,
                models::UncivSound::Silent,
                [this, attacker, defender, attackableTileView]() {
                    onAttackButtonClicked(attacker, defender, *attackableTileView);
                });
        }

        add(attackButton).colspan(2);
    }
}

void BattleTable::onAttackButtonClicked(std::shared_ptr<view::CombatantView> attacker,
                                        std::shared_ptr<view::CombatantView> defender,
                                        const view::AttackableTileView& attackableTileView) {
    if (!attacker || !defender) {
        return;
    }

    bool canStillAttack = true;
    if (const auto* unitCombatant =
            dynamic_cast<const view::MapUnitCombatantView*>(attacker.get())) {
        auto unitView = unitCombatant->getUnitView().tryGetMapUnitView();
        canStillAttack = unitView.has_value() && unitView->tryMovePreparingAttack(attackableTileView);
    }

    removeUnitActionOverlay(); // the overlay was one of attacking
    // There was a direct worldScreen.update() call here; red-flash animations work without it.
    setWorldScreenShouldUpdate(true);
    clearWorldScreenUndoCheckpoints();

    if (!canStillAttack) {
        return;
    }

    if (!audio::SoundPlayer::play(models::UncivSound(attacker->getCombatantName()))) {
        audio::SoundPlayer::play(attacker->getAttackSound());
    }

    logic::battle::Battle::DamageDealt dealt;
    if (const auto* unitCombatant =
            dynamic_cast<const view::MapUnitCombatantView*>(attacker.get())) {
        if (auto unitView = unitCombatant->getUnitView().tryGetMapUnitView()) {
            dealt = unitView->attackOrNuke(attackableTileView);
        }
    } else if (const auto* cityCombatant =
                   dynamic_cast<const view::CityCombatantView*>(attacker.get())) {
        if (auto cityView = cityCombatant->getCityView().tryGetCityView()) {
            dealt = cityView->tryBombard(attackableTileView);
        }
    }

    const int damageToDefender = dealt.attackerDealt;
    const int damageToAttacker = dealt.defenderDealt;

    BattleTableHelpers::battleAnimationDeferred(
        worldScreen, attacker, damageToAttacker, defender, damageToDefender);
    if (!attacker->canAttack()) {
        hide();
    }
}

void BattleTable::simulateNuke(std::shared_ptr<view::MapUnitCombatantView> attacker,
                               const view::TileView& targetTileView) {
    auto attackerViewOpt = attacker->getUnitView().tryGetMapUnitView();
    if (!attackerViewOpt.has_value()) {
        hide();
        return;
    }
    const view::MapUnitView attackerView = *attackerViewOpt;

    clearChildren();
    clearActions();
    clearListeners();

    add(createCombatantHeader(*attacker));

    const bool canNuke = attackerView.mayUseNuke(targetTileView);
    const int blastRadius = attackerView.getNukeBlastRadius();

    // Scrollable, so a huge blast radius can't push the NUKE button off-screen
    std::vector<std::shared_ptr<gdx::Table>> defenderRows;
    for (const view::TileView& tile : targetTileView.getExploredTilesInDistance(blastRadius)) {
        if (auto defender = tryGetDefenderAtTile(tile, true)) {
            defenderRows.push_back(createCombatantHeader(*defender));
        }
    }

    auto defendersScroll = createModifiersScroll(defenderRows, true);
    // ScrollPane only counts its scrollbar in the preferred width once the bar is showing,
    // which is decided after the height clamp in update() - too late, the bar then eats into
    // the rows. So reserve its width up front.
    const auto& scrollStyle = defendersScroll->getStyle();
    const float vScrollW = scrollStyle.vScroll ? scrollStyle.vScroll->getMinWidth() : 0.0f;
    const float vScrollKnobW =
        scrollStyle.vScrollKnob ? scrollStyle.vScrollKnob->getMinWidth() : 0.0f;
    const float scrollbarWidth = std::max(vScrollW, vScrollKnobW);

    float maxRowPrefWidth = 0.0f;
    for (const auto& rowTable : defenderRows) {
        if (rowTable) {
            maxRowPrefWidth = std::max(maxRowPrefWidth, rowTable->getPrefWidth());
        }
    }
    // +5f accounts for the 2.5f padding on either side from createModifiersScroll
    const float rowsWidth = maxRowPrefWidth + 5.0f;
    add(defendersScroll).pad(0.0f).fillY().minWidth(rowsWidth + scrollbarWidth).row();

    components::extensions::addSeparator(*this).pad(0.0f);
    row().pad(5.0f);

    auto attackButton = components::extensions::toTextButton("NUKE");
    attackButton->setColor(gdx::Color::RED);

    if (!isPlayersTurn() || !attackerView.canAttack() || !canNuke) {
        components::extensions::disable(*attackButton);
        if (auto lbl = attackButton->getLabel()) {
            lbl->setColor(gdx::Color::GRAY);
        }
    } else {
        const view::TileView targetTileCopy = targetTileView;
        components::input::onClick(
            *attackButton,
            attacker->getAttackSound(),
            [this, attackerView, targetTileCopy]() mutable {
                attackerView.tryNuke(targetTileCopy);

                auto nukeCircle = images::ImageGetter::getCircle();
                components::extensions::setSize(*nukeCircle, 10.0f);
                nukeCircle->setOrigin(gdx::Align::center);
                nukeCircle->addAction(gdx::Actions::sequence({
                    gdx::Actions::fadeOut(0.0f),
                    gdx::Actions::parallel({
                        std::make_shared<InterpolatedAlphaAction>(
                            1.0f, 1.0f, gdx::Interpolation::pow2In),
                        std::make_shared<InterpolatedScaleToAction>(
                            200.0f, 200.0f, 1.0f, gdx::Interpolation::linear)
                    }),
                    gdx::Actions::delay(1.0f),
                    std::make_shared<InterpolatedAlphaAction>(
                        0.0f, 1.0f, gdx::Interpolation::pow2Out),
                    gdx::Actions::removeActor()
                }));

                if (auto* targetTileGroup = getTileGroup(targetTileCopy)) {
                    nukeCircle->setX(targetTileGroup->getX());
                    nukeCircle->setY(targetTileGroup->getY());
                }
                addActorToTileGroupMap(std::move(nukeCircle));

                removeUnitActionOverlay(); // the overlay was one of attacking
                setWorldScreenShouldUpdate(true);
            });
    }

    add(attackButton).colspan(2);
}

void BattleTable::simulateAirsweep(std::shared_ptr<view::MapUnitCombatantView> attacker,
                                   const view::TileView& targetTileView) {
    auto attackerViewOpt = attacker->getUnitView().tryGetMapUnitView();
    if (!attackerViewOpt.has_value()) {
        hide();
        return;
    }
    const view::MapUnitView attackerView = *attackerViewOpt;

    clearChildren();
    clearActions();
    clearListeners();

    add(createCombatantHeader(*attacker));

    const bool canAttack = attackerView.canAttack();

    auto defenderLabel =
        std::make_shared<gdx::Label>("???", basescreen::BaseScreen::defaultLabelStyle);
    add(defenderLabel).row();

    components::extensions::addSeparator(*this).pad(0.0f);

    const std::string attackIcon = components::fonts::Fonts::rangedStrengthStr;
    add(models::translations::tr(attacker->getAttackingStrength()) + attackIcon);
    add(std::string("???") + attackIcon).row();

    std::vector<std::shared_ptr<gdx::Table>> attackerModifiers;
    for (const auto& entry : attackerView.getAirSweepAttackModifiers()) {
        attackerModifiers.push_back(getModifierTable(entry.first, entry.second));
    }

    add(createModifiersScroll(attackerModifiers)).pad(0.0f).fillY();
    add().row();

    add(BattleTableHelpers::getHealthBar(
        attacker->getMaxHealth(),
        attacker->getHealth(),
        attacker->getHealth(),
        attacker->getHealth()));
    add(BattleTableHelpers::getHealthBar(
        attacker->getMaxHealth(),
        attacker->getMaxHealth(),
        attacker->getMaxHealth(),
        attacker->getMaxHealth()));
    row().pad(5.0f);

    auto attackButton = components::extensions::toTextButton("Air Sweep");
    attackButton->setColor(gdx::Color::RED);

    const auto tilesInRange = attackerView.getTilesInAttackRange();
    const bool canReach = std::any_of(
        tilesInRange.begin(),
        tilesInRange.end(),
        [&](const std::shared_ptr<view::TileView>& tile) {
            return tile && *tile == targetTileView;
        });

    if (!isPlayersTurn() || !attackerView.canAttack() || !canReach || !canAttack) {
        components::extensions::disable(*attackButton);
        if (auto lbl = attackButton->getLabel()) {
            lbl->setColor(gdx::Color::GRAY);
        }
    } else {
        const view::TileView targetTileCopy = targetTileView;
        components::input::onClick(
            *attackButton,
            attacker->getAttackSound(),
            [this, attackerView, targetTileCopy]() mutable {
                attackerView.tryAirSweep(targetTileCopy);
                removeUnitActionOverlay(); // the overlay was one of attacking
                setWorldScreenShouldUpdate(true);
            });
    }

    add(attackButton).colspan(2);
}

} // namespace unciv::ui::screens::worldscreen::bottombar
