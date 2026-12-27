#include "unciv/ui/components/widgets/UnitIconGroup.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/UnitAction.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/images/ImageGetter.hpp"

#include <mutex>
#include <utility>

namespace unciv::ui::components::widgets {

namespace {

std::mutex& unitIconHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

UnitIconGroup::RuntimeHooks& unitIconHooksSlot() {
    static UnitIconGroup::RuntimeHooks hooks;
    return hooks;
}

/**
 * Repeating action mirroring LibGDX Actions.repeat(RepeatAction.FOREVER, action).
 * Rebuilds the inner pulse cycle each iteration so selection glow pulses indefinitely.
 */
class ForeverPulseAlphaAction : public gdx::Action {
public:
    ForeverPulseAlphaAction(float lowAlpha, float highAlpha, float halfPeriodSeconds)
        : lowAlpha_(lowAlpha), highAlpha_(highAlpha), halfPeriod_(halfPeriodSeconds) {}

    bool act(float delta) override {
        if (!actor_) return true;
        if (!currentCycle_) {
            currentCycle_ = gdx::Actions::sequence({
                gdx::Actions::alpha(lowAlpha_, halfPeriod_),
                gdx::Actions::alpha(highAlpha_, halfPeriod_)
            });
            currentCycle_->setActor(actor_);
        }
        if (currentCycle_->act(delta)) {
            currentCycle_.reset();
        }
        return false; // Repeat forever.
    }

private:
    float lowAlpha_ = 0.0f;
    float highAlpha_ = 1.0f;
    float halfPeriod_ = 1.0f;
    std::shared_ptr<gdx::Action> currentCycle_;
};

UnitIconViewData resolveUnitViewData(const view::ForeignMapUnitView* unitView) {
    if (unitView == nullptr) {
        return UnitIconViewData{};
    }
    const auto hooks = UnitIconGroup::getRuntimeHooks();
    if (hooks.extractUnitViewData) {
        return hooks.extractUnitViewData(*unitView);
    }
    return UnitIconViewData{};
}

} // namespace

// ============================================================================
// UnitIconViewData::fromMapUnit
// ============================================================================

UnitIconViewData UnitIconViewData::fromMapUnit(const logic::map::mapunit::MapUnit& unit,
                                               bool includeOwnUnitActions) {
    UnitIconViewData data;
    data.name = unit.name;
    data.baseUnit = unit.hasBaseUnit() ? &unit.getBaseUnit() : nullptr;
    data.unitHealth = unit.health;
    data.isEmbarked = unit.isEmbarked();
    data.isFortified = unit.isFortified();
    data.isGuarding = unit.isGuarding();
    data.isCivilian = unit.hasBaseUnit() ? unit.isCivilian() : false;
    data.isIdle = unit.isIdle();
    data.hasMovement = unit.hasMovement();

    if (unit.hasCiv()) {
        const auto& civ = unit.getCiv();
        data.civID = civ.civID;
        if (civ.isNationInitialized()) {
            data.civInnerColor = civ.nation().getInnerColor().cpy();
            data.civOuterColor = civ.nation().getOuterColor().cpy();
        }
    }

    if (includeOwnUnitActions) {
        data.hasOwnUnitView = true;
        data.action = unit.action;
        data.isEscorting = unit.isEscorting();
        data.isMoving = unit.isMoving();
        data.isExploring = unit.isExploring();
        data.isAutomated = unit.isAutomated();

        if (unit.hasTile()) {
            const auto& tile = unit.getTile();
            data.improvementInProgress = tile.getImprovementInProgress();
            if (data.improvementInProgress.has_value()) {
                if (const auto* ruleset = unit.getRulesetOrNull()) {
                    // `tileImprovements` stores values (not pointers), so look the entry up and
                    // use it directly - there is no null state to test for.
                    const auto it = ruleset->tileImprovements.find(*data.improvementInProgress);
                    if (it != ruleset->tileImprovements.end()) {
                        data.canBuildCurrentImprovement = unit.canBuildImprovement(it->second);
                    }
                }
            }
        }
    }

    return data;
}

// ============================================================================
// UnitIconGroup::FlagBackground
// ============================================================================

UnitIconGroup::FlagBackground::FlagBackground(
    std::shared_ptr<gdx::TextureRegionDrawable> drawable,
    float sizeVal)
    : gdx::Image(std::move(drawable)) {
    // Initialize intrinsic size from drawable minWidth/minHeight if not yet set.
    float initW = getWidth();
    float initH = getHeight();
    if (initW <= 0.0f || initH <= 0.0f) {
        initW = getPrefWidth();
        initH = getPrefHeight();
    }
    const float ratio = (initW > 0.0f && initH > 0.0f) ? (initH / initW) : 1.0f;

    setWidth(sizeVal);
    setHeight(sizeVal * ratio);

    innerWidth_ = getWidth() * innerMultiplier_;
    innerHeight_ = getHeight() * innerMultiplier_;
    innerOffsetX_ = (getWidth() - innerWidth_) * 0.5f;
    innerOffsetY_ = (getHeight() - innerHeight_) * 0.5f;

    outlineWidth_ = getWidth() * outlineMultiplier_;
    outlineHeight_ = getHeight() * outlineMultiplier_;
    outlineOffsetX_ = (outlineWidth_ - getWidth()) * 0.5f;
    outlineOffsetY_ = (outlineHeight_ - getHeight()) * 0.5f;
}

std::shared_ptr<gdx::TextureRegionDrawable>
UnitIconGroup::FlagBackground::getTextureDrawable() const {
    return std::dynamic_pointer_cast<gdx::TextureRegionDrawable>(getDrawable());
}

void UnitIconGroup::FlagBackground::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    if (!isVisible()) return;
    const auto drawablePtr = getTextureDrawable();
    if (!drawablePtr) return;

    const float alpha = getColor().a * parentAlpha;

    if (drawOutline) {
        batch.setColor(outlineColor.r, outlineColor.g, outlineColor.b, outlineColor.a * alpha);
        drawablePtr->draw(batch,
                          getX() - outlineOffsetX_,
                          getY() - outlineOffsetY_,
                          outlineWidth_,
                          outlineHeight_);
    }

    batch.setColor(outerColor.r, outerColor.g, outerColor.b, outerColor.a * alpha);
    drawablePtr->draw(batch, getX(), getY(), getWidth(), getHeight());

    batch.setColor(innerColor.r, innerColor.g, innerColor.b, innerColor.a * alpha);
    if (!drawableInner) {
        drawablePtr->draw(batch,
                          getX() + innerOffsetX_,
                          getY() + innerOffsetY_,
                          innerWidth_,
                          innerHeight_);
    } else {
        drawableInner->draw(batch, getX(), getY(), getWidth(), getHeight());
    }
}

// ============================================================================
// UnitIconGroup
// ============================================================================

UnitIconGroup::UnitIconGroup(const view::ForeignMapUnitView* unitView, float sizeVal)
    : size(sizeVal),
      unitViewPtr_(unitView),
      viewData_(resolveUnitViewData(unitView)) {
    initializeWidget();
}

UnitIconGroup::UnitIconGroup(UnitIconViewData viewData, float sizeVal)
    : size(sizeVal),
      unitViewPtr_(nullptr),
      viewData_(std::move(viewData)) {
    initializeWidget();
}

UnitIconGroup::UnitIconGroup(const logic::map::mapunit::MapUnit& unit,
                             float sizeVal,
                             bool includeOwnUnitActions)
    : UnitIconGroup(UnitIconViewData::fromMapUnit(unit, includeOwnUnitActions), sizeVal) {}

void UnitIconGroup::initializeWidget() {
    if (viewData_.baseUnit != nullptr) {
        flagIcon_ = images::ImageGetter::getUnitIcon(*viewData_.baseUnit, viewData_.civInnerColor);
    } else {
        flagIcon_ = images::ImageGetter::getImage(
            "UnitIcons/" + viewData_.name, viewData_.civInnerColor);
    }

    flagBg_ = std::make_shared<FlagBackground>(getBackgroundDrawableForUnit(), size);
    flagSelection_ = getBackgroundSelectionForUnit();
    flagMask_ = getBackgroundMaskForUnit();

    setName(viewData_.name);
    if (UncivGame::isCurrentInitialized()) {
        getColor().a *= UncivGame::current().settings.unitIconOpacity;
    }

    const float selW = (flagSelection_->getWidth() > 0.0f)
                           ? flagSelection_->getWidth()
                           : (flagSelection_->getPrefWidth() > 0.0f ? flagSelection_->getPrefWidth() : 1.0f);
    const float selH = (flagSelection_->getHeight() > 0.0f)
                           ? flagSelection_->getHeight()
                           : (flagSelection_->getPrefHeight() > 0.0f ? flagSelection_->getPrefHeight() : 1.0f);

    const float sizeSelectionX = size * 1.6f;
    const float sizeSelectionY = sizeSelectionX * selH / selW;

    setSize(flagBg_->getWidth(), flagBg_->getHeight());

    flagSelection_->getColor().set(1.0f, 1.0f, 0.9f, 0.0f);
    flagSelection_->setSize(sizeSelectionX, sizeSelectionY);

    flagBg_->innerColor = viewData_.civOuterColor;
    flagBg_->outerColor = viewData_.civInnerColor;
    flagBg_->outlineColor = flagBg_->innerColor;
    flagBg_->drawableInner = getBackgroundInnerDrawableForUnit();

    if (flagMask_ != nullptr) {
        const float maskW = (flagMask_->getWidth() > 0.0f)
                                ? flagMask_->getWidth()
                                : (flagMask_->getPrefWidth() > 0.0f ? flagMask_->getPrefWidth() : 1.0f);
        const float maskH = (flagMask_->getHeight() > 0.0f)
                                ? flagMask_->getHeight()
                                : (flagMask_->getPrefHeight() > 0.0f ? flagMask_->getPrefHeight() : 1.0f);
        flagMask_->setSize(size * 0.88f, size * 0.88f * maskH / maskW);
    }

    const float flagIconSizeMultiplier = viewData_.isCivilian ? 0.5f : 0.65f;
    extensions::setSize(*flagIcon_, size * flagIconSizeMultiplier);

    extensions::addToCenter(*this, flagSelection_);
    extensions::addToCenter(*this, flagBg_);
    if (flagMask_ != nullptr) {
        extensions::addToCenter(*this, flagMask_);
    }
    extensions::addToCenter(*this, flagIcon_);

    if (auto actionImage = getActionImage()) {
        auto circled = extensions::surroundWithCircle(actionImage, size * 0.5f * 0.9f);
        actionGroup = extensions::surroundWithThinCircle(std::move(circled));
        actionGroup->setPosition(size * 0.5f, 0.0f);
        addActor(actionGroup);
    }

    if (viewData_.unitHealth < 100) {
        auto hp = images::ImageGetter::getHealthBar(
            static_cast<float>(viewData_.unitHealth), 100.0f, size * 0.78f);
        addActor(hp);
        extensions::centerX(*hp, *this);
    }
}

std::shared_ptr<gdx::TextureRegionDrawable>
UnitIconGroup::getBackgroundDrawableForUnit() const {
    if (viewData_.isEmbarked) {
        return images::ImageGetter::getDrawable("UnitFlagIcons/UnitFlagEmbark");
    }
    if (viewData_.isFortified || viewData_.isGuarding) {
        return images::ImageGetter::getDrawable("UnitFlagIcons/UnitFlagFortify");
    }
    if (viewData_.isCivilian) {
        return images::ImageGetter::getDrawable("UnitFlagIcons/UnitFlagCivilian");
    }
    return images::ImageGetter::getDrawable("UnitFlagIcons/UnitFlag");
}

std::shared_ptr<gdx::TextureRegionDrawable>
UnitIconGroup::getBackgroundInnerDrawableForUnit() const {
    if (viewData_.isEmbarked) {
        return images::ImageGetter::getDrawableOrNull("UnitFlagIcons/UnitFlagEmbarkInner");
    }
    if (viewData_.isFortified || viewData_.isGuarding) {
        return images::ImageGetter::getDrawableOrNull("UnitFlagIcons/UnitFlagFortifyInner");
    }
    if (viewData_.isCivilian) {
        return images::ImageGetter::getDrawableOrNull("UnitFlagIcons/UnitFlagCivilianInner");
    }
    return images::ImageGetter::getDrawableOrNull("UnitFlagIcons/UnitFlagInner");
}

std::shared_ptr<gdx::Image> UnitIconGroup::getBackgroundMaskForUnit() const {
    std::string filename;
    if (viewData_.isEmbarked) {
        filename = "UnitFlagIcons/UnitFlagMaskEmbark";
    } else if (viewData_.isFortified || viewData_.isGuarding) {
        filename = "UnitFlagIcons/UnitFlagMaskFortify";
    } else if (viewData_.isCivilian) {
        filename = "UnitFlagIcons/UnitFlagMaskCivilian";
    } else {
        filename = "UnitFlagIcons/UnitFlagMask";
    }

    if (images::ImageGetter::imageExists(filename)) {
        return images::ImageGetter::getImage(filename);
    }
    return nullptr;
}

std::shared_ptr<gdx::Image> UnitIconGroup::getBackgroundSelectionForUnit() const {
    if (viewData_.isEmbarked) {
        return images::ImageGetter::getImage("UnitFlagIcons/UnitFlagSelectionEmbark");
    }
    if (viewData_.isFortified || viewData_.isGuarding) {
        return images::ImageGetter::getImage("UnitFlagIcons/UnitFlagSelectionFortify");
    }
    if (viewData_.isCivilian) {
        return images::ImageGetter::getImage("UnitFlagIcons/UnitFlagSelectionCivilian");
    }
    return images::ImageGetter::getImage("UnitFlagIcons/UnitFlagSelection");
}

std::shared_ptr<gdx::Image> UnitIconGroup::getActionImage() const {
    if (!viewData_.hasOwnUnitView) {
        return nullptr;
    }

    const std::string& sleepPrefix = models::unitActionTypeValue(models::UnitActionType::Sleep);
    const std::string& setUpValue = models::unitActionTypeValue(models::UnitActionType::SetUp);

    if (viewData_.action.has_value() && gdx::str::startsWith(*viewData_.action, sleepPrefix)) {
        return images::ImageGetter::getImage("UnitActionIcons/Sleep");
    }
    if (viewData_.canBuildCurrentImprovement && viewData_.improvementInProgress.has_value()) {
        return images::ImageGetter::getImage("ImprovementIcons/" + *viewData_.improvementInProgress);
    }
    if (viewData_.isEscorting) {
        return images::ImageGetter::getImage("UnitActionIcons/Escort");
    }
    if (viewData_.isMoving) {
        return images::ImageGetter::getImage("UnitActionIcons/MoveTo");
    }
    if (viewData_.isExploring) {
        return images::ImageGetter::getImage("UnitActionIcons/Explore");
    }
    if (viewData_.isAutomated) {
        return images::ImageGetter::getImage("UnitActionIcons/Automate");
    }
    if (viewData_.action.has_value() && *viewData_.action == setUpValue) {
        return images::ImageGetter::getImage("UnitActionIcons/SetUp");
    }
    return nullptr;
}

void UnitIconGroup::highlightRed() {
    flagSelection_->setColor(extensions::colorFromRGB(230, 0, 0));
    flagBg_->drawOutline = true;
}

void UnitIconGroup::selectUnit() {
    if (unitViewPtr_ != nullptr) {
        const auto hooks = getRuntimeHooks();
        if (hooks.refreshDynamicUnitState) {
            hooks.refreshDynamicUnitState(*unitViewPtr_, viewData_);
        }
    }

    constexpr float opacity = 1.0f;
    getColor().a = opacity;

    // If unit is idle, leave actionGroup at 50% opacity when selected; otherwise 100%.
    if (actionGroup != nullptr) {
        actionGroup->getColor().a = viewData_.isIdle ? (opacity * 0.5f) : opacity;
    }

    // Unit base icon is faded out only if owned by selected player, out of moves, and opacity == 1.
    // Foreign unit icons are never faded.
    bool shouldBeFaded = false;
    bool continuousRendering = false;
    if (UncivGame::isCurrentInitialized()) {
        const auto& settings = GUI::getSettings();
        continuousRendering = settings.continuousRendering;
        if (GUI::isWorldLoaded()) {
            try {
                const auto& selectedPlayer = GUI::getSelectedPlayer();
                shouldBeFaded = (viewData_.civID == selectedPlayer.civID &&
                                 !viewData_.hasMovement &&
                                 settings.unitIconOpacity == 1.0f);
            } catch (const std::exception&) {
                shouldBeFaded = false;
            }
        }
    }

    const float alpha = shouldBeFaded ? (opacity * 0.5f) : opacity;
    flagIcon_->getColor().a = alpha;
    flagBg_->getColor().a = alpha;
    flagSelection_->getColor().a = opacity;

    if (continuousRendering) {
        flagSelection_->getColor().a = opacity;
        flagSelection_->addAction(std::make_shared<ForeverPulseAlphaAction>(0.0f, opacity, 1.0f));
    } else {
        flagSelection_->getColor().a = opacity * 0.8f;
    }
}

void UnitIconGroup::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(unitIconHooksMutex());
    unitIconHooksSlot() = std::move(hooks);
}

UnitIconGroup::RuntimeHooks UnitIconGroup::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(unitIconHooksMutex());
    return unitIconHooksSlot();
}

void UnitIconGroup::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(unitIconHooksMutex());
    unitIconHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::components::widgets
