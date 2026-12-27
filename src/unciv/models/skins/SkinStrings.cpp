#include "unciv/models/skins/SkinStrings.hpp"

#include <utility>

namespace unciv::models::skins {

namespace {

struct SkinStringsProviders {
    SkinStrings::DefaultSkinProvider defaultSkinProvider;
    SkinStrings::NinePatchExistsFn ninePatchExistsFn;
    SkinStrings::GetNinePatchFn getNinePatchFn;
};

SkinStringsProviders& providers() {
    static SkinStringsProviders instance;
    return instance;
}

std::optional<gdx::Color> applyVariantAlpha(const std::optional<gdx::Color>& baseColor,
                                            const SkinElement* variant) {
    if (!baseColor.has_value()) {
        return std::nullopt;
    }
    if (!variant || !variant->alpha.has_value()) {
        return *baseColor;
    }
    gdx::Color tinted = baseColor->cpy();
    tinted.a = *variant->alpha;
    return tinted;
}

} // namespace

SkinStrings::SkinStrings() : SkinStrings(resolveDefaultSkinName(), SkinCache::instance()) {}

SkinStrings::SkinStrings(const std::string& skin) : SkinStrings(skin, SkinCache::instance()) {}

SkinStrings::SkinStrings(const std::string& skin, const SkinCache& cache)
    : skinConfig(cache.get(skin) ? *cache.get(skin) : SkinConfig()),
      skinLocation_("Skins/" + skin + "/") {
    if (skinConfig.fallbackSkin.has_value()) {
        fallbackSkinLocation_ = "Skins/" + *skinConfig.fallbackSkin + "/";
        if (const SkinConfig* fb = cache.get(*skinConfig.fallbackSkin)) {
            fallbackSkinConfig_ = *fb;
        }
    }
}

void SkinStrings::setDefaultSkinProvider(DefaultSkinProvider provider) {
    providers().defaultSkinProvider = std::move(provider);
}

void SkinStrings::setImageProviders(NinePatchExistsFn existsFn, GetNinePatchFn getFn) {
    providers().ninePatchExistsFn = std::move(existsFn);
    providers().getNinePatchFn = std::move(getFn);
}

std::string SkinStrings::resolveDefaultSkinName() {
    if (providers().defaultSkinProvider) {
        return providers().defaultSkinProvider();
    }
    return SkinConfig::DEFAULT_FALLBACK_SKIN;
}

bool SkinStrings::ninePatchImageExists(const std::string& location) {
    if (providers().ninePatchExistsFn) {
        return providers().ninePatchExistsFn(location);
    }
    return false;
}

std::shared_ptr<gdx::NinePatchDrawable> SkinStrings::fetchNinePatch(
    const std::optional<std::string>& location,
    const std::optional<gdx::Color>& tint) {
    if (providers().getNinePatchFn) {
        return providers().getNinePatchFn(location, tint);
    }

    // Standalone fallback mirroring ImageGetter.getNinePatch when no atlas drawable exists:
    // create a 1x1 white-dot NinePatchDrawable with zero minimum dimensions and optional tint.
    auto whiteDotTexture = std::make_shared<gdx::Texture>(1, 1, "OtherIcons/whiteDot");
    gdx::TextureRegion whiteDotRegion(std::move(whiteDotTexture), 0, 0, 1, 1);
    auto drawable = std::make_shared<gdx::NinePatchDrawable>(
        gdx::NinePatch(std::move(whiteDotRegion), 0, 0, 0, 0));
    drawable->setMinWidth(0.0f);
    drawable->setMinHeight(0.0f);
    if (tint.has_value()) {
        return drawable->tint(*tint);
    }
    return drawable;
}

std::shared_ptr<gdx::NinePatchDrawable> SkinStrings::getUiBackground(
    const std::string& path,
    const std::optional<std::string>& defaultShape,
    const std::optional<gdx::Color>& tintColor) const {
    const std::optional<std::string> locationForDefault =
        defaultShape.has_value() ? std::make_optional(skinLocation_ + *defaultShape)
                                 : std::nullopt;
    const std::string locationByName = skinLocation_ + path;
    const SkinElement* skinVariant = skinConfig.skinVariants.getPtr(path);
    const std::optional<std::string> locationByConfigVariant =
        (skinVariant && skinVariant->image.has_value())
            ? std::make_optional(skinLocation_ + *skinVariant->image)
            : std::nullopt;

    std::optional<gdx::Color> resolvedTint;
    if (skinVariant && skinVariant->tint.has_value()) {
        resolvedTint = skinVariant->tint;
    } else if (skinConfig.defaultVariantTint.has_value()) {
        resolvedTint = skinConfig.defaultVariantTint;
    } else {
        resolvedTint = tintColor;
    }
    const std::optional<gdx::Color> tint = applyVariantAlpha(resolvedTint, skinVariant);

    std::optional<std::string> location;
    if (locationByConfigVariant.has_value() && ninePatchImageExists(*locationByConfigVariant)) {
        location = locationByConfigVariant;
    } else if (ninePatchImageExists(locationByName)) {
        location = locationByName;
    } else if (locationForDefault.has_value() && ninePatchImageExists(*locationForDefault)) {
        location = locationForDefault;
    }

    if (location.has_value()) {
        return fetchNinePatch(location, tint);
    }

    const SkinElement* fallbackSkinVariant =
        fallbackSkinConfig_.has_value() ? fallbackSkinConfig_->skinVariants.getPtr(path) : nullptr;

    std::optional<gdx::Color> resolvedFallbackTint;
    if (fallbackSkinVariant && fallbackSkinVariant->tint.has_value()) {
        resolvedFallbackTint = fallbackSkinVariant->tint;
    } else {
        resolvedFallbackTint = tintColor;
    }
    const std::optional<gdx::Color> fallbackTint =
        applyVariantAlpha(resolvedFallbackTint, fallbackSkinVariant);

    std::optional<std::string> fallbackLocation;
    if (fallbackSkinLocation_.has_value()) {
        const std::optional<std::string> fallbackLocationForDefault =
            defaultShape.has_value() ? std::make_optional(*fallbackSkinLocation_ + *defaultShape)
                                     : std::nullopt;
        const std::string fallbackLocationByName = *fallbackSkinLocation_ + path;
        const std::optional<std::string> fallbackLocationByConfigVariant =
            (fallbackSkinVariant && fallbackSkinVariant->image.has_value())
                ? std::make_optional(*fallbackSkinLocation_ + *fallbackSkinVariant->image)
                : std::nullopt;

        if (fallbackLocationByConfigVariant.has_value() &&
            ninePatchImageExists(*fallbackLocationByConfigVariant)) {
            fallbackLocation = fallbackLocationByConfigVariant;
        } else if (ninePatchImageExists(fallbackLocationByName)) {
            fallbackLocation = fallbackLocationByName;
        } else if (fallbackLocationForDefault.has_value() &&
                   ninePatchImageExists(*fallbackLocationForDefault)) {
            fallbackLocation = fallbackLocationForDefault;
        }
    }

    return fetchNinePatch(fallbackLocation, fallbackTint);
}

gdx::Color SkinStrings::getUIColor(const std::string& path,
                                   const std::optional<gdx::Color>& defaultColor) const {
    if (const SkinElement* variant = skinConfig.skinVariants.getPtr(path)) {
        if (variant->tint.has_value()) {
            return *variant->tint;
        }
    }
    if (defaultColor.has_value()) {
        return *defaultColor;
    }
    return skinConfig.clearColor;
}

std::optional<gdx::Color> SkinStrings::getUIFontColor(const std::string& path) const {
    if (const SkinElement* variant = skinConfig.skinVariants.getPtr(path)) {
        return variant->foregroundColor;
    }
    return std::nullopt;
}

std::optional<gdx::Color> SkinStrings::getUIIconColor(const std::string& path) const {
    if (const SkinElement* variant = skinConfig.skinVariants.getPtr(path)) {
        if (variant->iconColor.has_value()) {
            return variant->iconColor;
        }
        return variant->foregroundColor;
    }
    return std::nullopt;
}

} // namespace unciv::models::skins
