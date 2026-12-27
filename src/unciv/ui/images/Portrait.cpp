#include "unciv/ui/images/Portrait.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/ruleset/tech/Era.hpp"
#include "unciv/models/ruleset/tech/Technology.hpp"
#include "unciv/models/ruleset/tile/ResourceType.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unit/Promotion.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/images/ImageGetter.hpp"

#include <array>
#include <mutex>
#include <utility>

namespace unciv::ui::images {

namespace {

constexpr float kOriginalFontSize = 100.0f;

std::mutex& portraitHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

Portrait::RuntimeHooks& portraitHooksSlot() {
    static Portrait::RuntimeHooks hooks;
    return hooks;
}

Portrait::RuntimeHooks currentPortraitHooks() {
    std::lock_guard<std::mutex> lock(portraitHooksMutex());
    return portraitHooksSlot();
}

void centerActorX(gdx::Actor& actor, const gdx::Actor& parent) {
    actor.setX(parent.getWidth() / 2.0f - actor.getWidth() / 2.0f);
}

void centerActorY(gdx::Actor& actor, const gdx::Actor& parent) {
    actor.setY(parent.getHeight() / 2.0f - actor.getHeight() / 2.0f);
}

void centerActor(gdx::Actor& actor, const gdx::Actor& parent) {
    centerActorX(actor, parent);
    centerActorY(actor, parent);
}

gdx::Color darkenColor(const gdx::Color& baseColor, float t) {
    gdx::Color copy = baseColor.cpy();
    copy.lerp(gdx::Color::BLACK, t);
    return copy;
}

std::shared_ptr<gdx::Group> imageToGroup(std::shared_ptr<gdx::Image> img, float groupSize) {
    auto group = std::make_shared<gdx::Group>();
    group->setSize(groupSize, groupSize);
    img->setSize(groupSize, groupSize);
    centerActor(*img, *group);
    img->setOrigin(gdx::Align::center);
    group->addActor(std::move(img));
    return group;
}

std::shared_ptr<gdx::Group> surroundActorWithCircle(
    std::shared_ptr<gdx::Actor> actor,
    float circleSize,
    bool resizeActor,
    const gdx::Color& color) {
    auto group = std::make_shared<gdx::Group>();
    group->setTransform(false);
    group->setSize(circleSize, circleSize);

    auto circle = ImageGetter::getImage(std::string(ImageGetter::circleLocation));
    circle->setSize(circleSize, circleSize);
    circle->setColor(color);
    group->addActor(circle);

    if (resizeActor) {
        actor->setSize(circleSize * 0.75f, circleSize * 0.75f);
    }
    centerActor(*actor, *group);
    actor->setOrigin(gdx::Align::center);
    group->addActor(std::move(actor));
    return group;
}

std::shared_ptr<gdx::Label> createPortraitLabel(const std::string& text,
                                                int fontSize,
                                                const gdx::Color& fontColor,
                                                int alignment) {
    const Portrait::RuntimeHooks hooks = currentPortraitHooks();
    if (hooks.createLabel) {
        auto custom = hooks.createLabel(text, fontColor, fontSize, alignment);
        if (custom != nullptr) {
            return custom;
        }
    }
    gdx::Label::LabelStyle style;
    style.font = std::make_shared<gdx::BitmapFont>(kOriginalFontSize);
    style.fontColor = fontColor;
    auto lbl = std::make_shared<gdx::Label>(models::translations::tr(text), std::move(style));
    lbl->setFontScale(static_cast<float>(fontSize) / kOriginalFontSize);
    lbl->setAlignment(alignment);
    return lbl;
}

// Mirrors the anonymous `object : Group() { init { isTransform = false } }` inside getMainBackground().
class PortraitBackgroundGroup : public gdx::Group {
public:
    PortraitBackgroundGroup() { setTransform(false); }
    ~PortraitBackgroundGroup() override = default;

    void draw(gdx::SpriteBatch& batch, float parentAlpha) override {
        gdx::Group::draw(batch, parentAlpha);
    }
};

} // namespace

// ============================================================================
// Portrait
// ============================================================================

const std::string& Portrait::typeDirectory(Type portraitType) {
    static const std::array<std::string, 10> kDirectories = {
        "Unit",
        "Building",
        "Tech",
        "Resource",
        "Improvement",
        "UnitPromotion",
        "Unique",
        "Nation",
        "Religion",
        "UnitAction"
    };
    const std::size_t idx = static_cast<std::size_t>(portraitType);
    if (idx < kDirectories.size()) {
        return kDirectories[idx];
    }
    return kDirectories[0];
}

Portrait::Portrait(DeferredInitTag,
                   Type portraitType,
                   std::string portraitImageName,
                   float portraitSize,
                   float portraitBorderSize)
    : type(portraitType),
      imageName(std::move(portraitImageName)),
      size(portraitSize),
      borderSize(portraitBorderSize),
      ruleset(ImageGetter::ruleset()),
      pathPortrait(typeDirectory(portraitType) + "Portraits/" + imageName),
      pathIcon(typeDirectory(portraitType) + "Icons/" + imageName) {}

Portrait::Portrait(Type portraitType,
                   std::string portraitImageName,
                   float portraitSize,
                   float portraitBorderSize)
    : Portrait(DeferredInitTag{},
               portraitType,
               std::move(portraitImageName),
               portraitSize,
               portraitBorderSize) {
    initializePortrait();
}

void Portrait::initializePortrait() {
    // NOT NonTransformGroup, since FontRulesetIcons turns it upside down when generating font chars.
    setTransform(false);

    image = getMainImage();
    background = getMainBackground();

    setSize(size + borderSize, size + borderSize);

    if (background != nullptr) {
        centerActor(*background, *this);
    }
    if (image != nullptr) {
        centerActor(*image, *this);
    }

    if (background != nullptr) {
        addActor(background);
    }
    if (image != nullptr) {
        addActor(image);
    }
}

const std::string& Portrait::pathPortraitFallback() const {
    if (!pathPortraitFallbackCache_.has_value()) {
        pathPortraitFallbackCache_ = typeDirectory(type) + "Portraits/Fallback";
    }
    return *pathPortraitFallbackCache_;
}

const std::string& Portrait::pathIconFallback() const {
    if (!pathIconFallbackCache_.has_value()) {
        pathIconFallbackCache_ = typeDirectory(type) + "Icons/Fallback";
    }
    return *pathIconFallbackCache_;
}

gdx::Color Portrait::getDefaultInnerBackgroundTint() const {
    return gdx::Color::WHITE.cpy();
}

gdx::Color Portrait::getDefaultOuterBackgroundTint() const {
    return gdx::Color::BLACK.cpy();
}

gdx::Color Portrait::getDefaultImageTint() const {
    return gdx::Color::WHITE.cpy();
}

std::shared_ptr<gdx::Image> Portrait::getDefaultImage() {
    if (ImageGetter::imageExists(pathIcon)) {
        return ImageGetter::getImage(pathIcon);
    }
    if (ImageGetter::imageExists(pathIconFallback())) {
        return ImageGetter::getImage(pathIconFallback());
    }
    return ImageGetter::getCircle();
}

std::shared_ptr<gdx::Image> Portrait::getMainImage() {
    if (ImageGetter::imageExists(pathPortrait)) {
        isPortrait = true;
        return ImageGetter::getImage(pathPortrait);
    }
    if (ImageGetter::imageExists(pathPortraitFallback())) {
        isPortrait = true;
        return ImageGetter::getImage(pathPortraitFallback());
    }
    auto img = getDefaultImage();
    if (img != nullptr) {
        img->setColor(getDefaultImageTint());
    }
    return img;
}

std::shared_ptr<gdx::Image> Portrait::getCircleImage() {
    return ImageGetter::getCircle();
}

std::shared_ptr<gdx::Group> Portrait::getMainBackground() {
    const std::string bgPath = typeDirectory(type) + "Portraits/Background";
    if (isPortrait && ImageGetter::imageExists(bgPath)) {
        auto backgroundImage = ImageGetter::getImage(bgPath);
        const float bgWidth = backgroundImage->getWidth() > 0.0f
                                  ? backgroundImage->getWidth()
                                  : backgroundImage->getPrefWidth();
        const float bgHeight = backgroundImage->getHeight() > 0.0f
                                   ? backgroundImage->getHeight()
                                   : backgroundImage->getPrefHeight();
        const float imgWidth = image != nullptr
                                   ? (image->getWidth() > 0.0f ? image->getWidth()
                                                               : image->getPrefWidth())
                                   : 0.0f;
        const float imgHeight = image != nullptr
                                    ? (image->getHeight() > 0.0f ? image->getHeight()
                                                                 : image->getPrefHeight())
                                    : 0.0f;
        const float ratioW = bgWidth > 0.0f ? (imgWidth / bgWidth) : 1.0f;
        const float ratioH = bgHeight > 0.0f ? (imgHeight / bgHeight) : 1.0f;
        if (image != nullptr) {
            image->setSize((size + borderSize) * ratioW, (size + borderSize) * ratioH);
        }
        return imageToGroup(std::move(backgroundImage), size + borderSize);
    }

    if (image != nullptr) {
        image->setSize(size * 0.75f, size * 0.75f);
    }

    auto bg = std::make_shared<PortraitBackgroundGroup>();

    auto circleInner = getCircleImage();
    auto circleOuter = getCircleImage();

    circleInner->setSize(size, size);
    circleOuter->setSize(size + borderSize, size + borderSize);
    bg->setSize(size + borderSize, size + borderSize);

    circleInner->setColor(getDefaultInnerBackgroundTint());
    circleOuter->setColor(getDefaultOuterBackgroundTint());

    centerActor(*circleOuter, *bg);
    centerActor(*circleInner, *bg);

    circleOuter->setOrigin(gdx::Align::center);
    circleInner->setOrigin(gdx::Align::center);

    bg->addActor(std::move(circleOuter));
    bg->addActor(std::move(circleInner));

    return bg;
}

void Portrait::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(portraitHooksMutex());
    portraitHooksSlot() = std::move(hooks);
}

Portrait::RuntimeHooks Portrait::getRuntimeHooks() {
    return currentPortraitHooks();
}

void Portrait::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(portraitHooksMutex());
    portraitHooksSlot() = RuntimeHooks{};
}

// ============================================================================
// PortraitResource
// ============================================================================

PortraitResource::PortraitResource(const std::string& name, float portraitSize, int amount)
    : Portrait(DeferredInitTag{}, Type::Resource, name, portraitSize) {
    initializePortrait();
    if (amount > 0) {
        auto amountLabel = createPortraitLabel(models::translations::tr(amount), 8,
                                               gdx::Color::WHITE, gdx::Align::center);
        auto amountGroup =
            surroundActorWithCircle(amountLabel, size / 2.0f, true, ImageGetter::charcoal());

        amountLabel->setY(amountLabel->getY() - 0.5f);
        amountGroup->setX(getWidth() - amountGroup->getWidth() * 3.0f / 4.0f);
        amountGroup->setY(-amountGroup->getHeight() / 4.0f);

        addActor(std::move(amountGroup));
    }
}

std::shared_ptr<gdx::Image> PortraitResource::getCircleImage() {
    return ImageGetter::getImage(std::string("ResourceIcons/Circle"));
}

gdx::Color PortraitResource::getDefaultInnerBackgroundTint() const {
    if (const models::ruleset::tile::TileResource* resource =
            ruleset.tileResources.getPtr(imageName);
        resource != nullptr) {
        return models::ruleset::tile::ResourceTypeUtil::getColor(resource->resourceType);
    }
    return gdx::Color::WHITE;
}

void PortraitResource::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    Portrait::draw(batch, parentAlpha);
}

// ============================================================================
// PortraitTech
// ============================================================================

PortraitTech::PortraitTech(const std::string& name, float portraitSize)
    : Portrait(DeferredInitTag{}, Type::Tech, name, portraitSize) {
    initializePortrait();
}

gdx::Color PortraitTech::getDefaultOuterBackgroundTint() const {
    return getDefaultImageTint();
}

gdx::Color PortraitTech::getDefaultImageTint() const {
    const auto* techPtr = ruleset.technologies.getPtr(imageName);
    if (techPtr != nullptr && *techPtr != nullptr && (*techPtr)->column != nullptr) {
        const std::string eraName = (*techPtr)->era();
        if (const models::ruleset::tech::Era* era = ruleset.eras.getPtr(eraName); era != nullptr) {
            return darkenColor(era->getColor(), 0.6f);
        }
    }
    return ImageGetter::charcoal();
}

std::shared_ptr<gdx::Image> PortraitTech::getCircleImage() {
    return ImageGetter::getImage(std::string("TechIcons/Circle"));
}

void PortraitTech::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    Portrait::draw(batch, parentAlpha);
}

// ============================================================================
// PortraitUnit
// ============================================================================

PortraitUnit::PortraitUnit(const std::string& name, float portraitSize)
    : Portrait(DeferredInitTag{}, Type::Unit, name, portraitSize) {
    initializePortrait();
}

gdx::Color PortraitUnit::getDefaultImageTint() const {
    return gdx::Color::BLACK;
}

std::shared_ptr<gdx::Image> PortraitUnit::getCircleImage() {
    return ImageGetter::getImage(std::string("OtherIcons/ConstructionCircle"));
}

void PortraitUnit::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    Portrait::draw(batch, parentAlpha);
}

// ============================================================================
// PortraitBuilding
// ============================================================================

PortraitBuilding::PortraitBuilding(const std::string& name, float portraitSize)
    : Portrait(DeferredInitTag{}, Type::Building, name, portraitSize) {
    initializePortrait();
}

gdx::Color PortraitBuilding::getDefaultImageTint() const {
    return gdx::Color::BLACK;
}

std::shared_ptr<gdx::Image> PortraitBuilding::getCircleImage() {
    return ImageGetter::getImage(std::string("OtherIcons/ConstructionCircle"));
}

void PortraitBuilding::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    Portrait::draw(batch, parentAlpha);
}

// ============================================================================
// PortraitUnavailableWonderForTechTree
// ============================================================================

PortraitUnavailableWonderForTechTree::PortraitUnavailableWonderForTechTree(
    const std::string& name, float portraitSize)
    : Portrait(DeferredInitTag{}, Type::Building, name, portraitSize) {
    initializePortrait();
}

gdx::Color PortraitUnavailableWonderForTechTree::getDefaultOuterBackgroundTint() const {
    return gdx::Color::RED;
}

// ============================================================================
// PortraitUnique
// ============================================================================

PortraitUnique::PortraitUnique(const std::string& name, float portraitSize)
    : Portrait(DeferredInitTag{}, Type::Unique, name, portraitSize) {
    initializePortrait();
}

gdx::Color PortraitUnique::getDefaultImageTint() const {
    return ImageGetter::charcoal();
}

// ============================================================================
// PortraitReligion
// ============================================================================

PortraitReligion::PortraitReligion(const std::string& name, float portraitSize)
    : Portrait(DeferredInitTag{}, Type::Religion, name, portraitSize) {
    initializePortrait();
}

gdx::Color PortraitReligion::getDefaultImageTint() const {
    return ImageGetter::charcoal();
}

// ============================================================================
// PortraitUnitAction
// ============================================================================

PortraitUnitAction::PortraitUnitAction(const std::string& name, float portraitSize)
    : Portrait(DeferredInitTag{}, Type::UnitAction, name, portraitSize) {
    initializePortrait();
}

gdx::Color PortraitUnitAction::getDefaultImageTint() const {
    return ImageGetter::charcoal();
}

// ============================================================================
// PortraitImprovement
// ============================================================================

PortraitImprovement::PortraitImprovement(const std::string& name,
                                         float portraitSize,
                                         bool dim,
                                         bool isPillaged)
    : Portrait(DeferredInitTag{}, Type::Improvement, name, portraitSize) {
    initializePortrait();
    if (dim) {
        if (image != nullptr) {
            image->getColor().a = 0.7f;
        }
        if (background != nullptr) {
            background->getColor().a = 0.7f;
        }
    }
    if (isPillaged) {
        auto pillagedIcon = ImageGetter::getImage(std::string("ImprovementIcons/Pillaged"));
        pillagedIcon->setSize(getWidth() / 2.0f, getHeight() / 2.0f);
        pillagedIcon->setPosition(getWidth(), 0.0f, gdx::Align::bottomRight);
        addActor(std::move(pillagedIcon));
    }
}

std::shared_ptr<gdx::Image> PortraitImprovement::getCircleImage() {
    return ImageGetter::getImage(std::string("ImprovementIcons/Circle"));
}

gdx::Color PortraitImprovement::getColorFromStats(const models::stats::Stats& stats) {
    const auto entries = stats.asSequence();
    bool hasPositive = false;
    models::stats::Stat bestStat = models::stats::Stat::Production;
    float bestValue = 0.0f;
    for (const auto& entry : entries) {
        if (entry.value > 0.0f) {
            if (!hasPositive || entry.value > bestValue) {
                hasPositive = true;
                bestStat = entry.key;
                bestValue = entry.value;
            }
        }
    }
    if (!hasPositive) {
        return gdx::Color::WHITE;
    }
    return models::stats::StatUtil::color(bestStat);
}

gdx::Color PortraitImprovement::getDefaultInnerBackgroundTint() const {
    if (const models::ruleset::tile::TileImprovement* improvement =
            ImageGetter::ruleset().tileImprovements.getPtr(imageName);
        improvement != nullptr) {
        return getColorFromStats(*improvement);
    }
    return gdx::Color::WHITE;
}

void PortraitImprovement::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    Portrait::draw(batch, parentAlpha);
}

// ============================================================================
// PortraitNation
// ============================================================================

PortraitNation::PortraitNation(const std::string& name, float portraitSize)
    : Portrait(DeferredInitTag{}, Type::Nation, name, portraitSize, portraitSize * 0.1f) {
    initializePortrait();
}

std::shared_ptr<gdx::Image> PortraitNation::getDefaultImage() {
    const models::ruleset::nation::Nation* nation = ruleset.nations.getPtr(imageName);
    const bool isCityState = nation != nullptr && nation->isCityState();
    const std::string pathCityState = "NationIcons/CityState";

    if (ImageGetter::imageExists(pathIcon)) {
        return ImageGetter::getImage(pathIcon);
    }
    if (isCityState && ImageGetter::imageExists(pathCityState)) {
        return ImageGetter::getImage(pathCityState);
    }
    if (ImageGetter::imageExists(pathIconFallback())) {
        return ImageGetter::getImage(pathIconFallback());
    }
    return ImageGetter::getCircle();
}

gdx::Color PortraitNation::getDefaultInnerBackgroundTint() const {
    if (const models::ruleset::nation::Nation* nation = ruleset.nations.getPtr(imageName);
        nation != nullptr) {
        return nation->getOuterColor().toColor();
    }
    return ImageGetter::charcoal();
}

gdx::Color PortraitNation::getDefaultOuterBackgroundTint() const {
    return getDefaultImageTint();
}

gdx::Color PortraitNation::getDefaultImageTint() const {
    if (const models::ruleset::nation::Nation* nation = ruleset.nations.getPtr(imageName);
        nation != nullptr) {
        return nation->getInnerColor().toColor();
    }
    return gdx::Color::WHITE;
}

// ============================================================================
// PortraitPromotion
// ============================================================================

const gdx::Color PortraitPromotion::defaultInnerColor = gdx::Color::fromRGB(255, 226, 0);
const gdx::Color PortraitPromotion::defaultOuterColor = gdx::Color::fromRGB(0, 12, 49);

const gdx::Color& PortraitPromotion::getDefaultInnerColor() {
    static const gdx::Color kInner = gdx::Color::fromRGB(255, 226, 0);
    return kInner;
}

const gdx::Color& PortraitPromotion::getDefaultOuterColor() {
    static const gdx::Color kOuter = gdx::Color::fromRGB(0, 12, 49);
    return kOuter;
}

PortraitPromotion::PortraitPromotion(const std::string& name, float portraitSize)
    : Portrait(DeferredInitTag{}, Type::Promotion, name, portraitSize) {
    initializePortrait();
    if (level > 0) {
        const float padding = (level == 3) ? 0.5f : 2.0f;
        auto starTable = std::make_shared<gdx::Table>();
        starTable->defaults().pad(padding);
        for (int i = 0; i < level; ++i) {
            starTable->add(ImageGetter::getImage(std::string("OtherIcons/Star")))
                .size(size / 4.0f);
        }
        starTable->pack();
        centerActorX(*starTable, *this);
        starTable->setY(size / 6.0f);
        addActor(std::move(starTable));
    }
}

std::shared_ptr<gdx::Image> PortraitPromotion::getDefaultImage() {
    const auto [nameWithoutBrackets, parsedLevel, basePromotionName] =
        models::ruleset::unit::Promotion::getBaseNameAndLevel(imageName);

    level = parsedLevel;
    const std::string pathWithoutBrackets = "UnitPromotionIcons/" + nameWithoutBrackets;
    const std::string pathBase = "UnitPromotionIcons/" + basePromotionName;
    const std::string pathUnit =
        "UnitIcons/" + gdx::str::removeSuffix(basePromotionName, " ability");

    if (ImageGetter::imageExists(pathWithoutBrackets)) {
        level = 0;
        return ImageGetter::getImage(pathWithoutBrackets);
    }
    if (ImageGetter::imageExists(pathBase)) {
        return ImageGetter::getImage(pathBase);
    }
    if (ImageGetter::imageExists(pathUnit)) {
        return ImageGetter::getImage(pathUnit);
    }
    return ImageGetter::getImage(pathIconFallback());
}

gdx::Color PortraitPromotion::getDefaultImageTint() const {
    if (const models::ruleset::unit::Promotion* promo = ruleset.unitPromotions.getPtr(imageName);
        promo != nullptr) {
        if (const auto& colorOpt = promo->innerColorObject(); colorOpt.has_value()) {
            return *colorOpt;
        }
    }
    return getDefaultInnerColor();
}

gdx::Color PortraitPromotion::getDefaultOuterBackgroundTint() const {
    return getDefaultImageTint();
}

gdx::Color PortraitPromotion::getDefaultInnerBackgroundTint() const {
    if (const models::ruleset::unit::Promotion* promo = ruleset.unitPromotions.getPtr(imageName);
        promo != nullptr) {
        if (const auto& colorOpt = promo->outerColorObject(); colorOpt.has_value()) {
            return *colorOpt;
        }
    }
    return getDefaultOuterColor();
}

} // namespace unciv::ui::images
