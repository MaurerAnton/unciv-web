#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/stats/Stats.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace unciv::ui::images {

/**
 * Manages "portraits" for a subset of RulesetObjects:
 * - A Portrait will be a classic circular Icon in vanilla.
 * - Mods can supply portraits in separate texture paths that can fill a square.
 * - Instantiate through `ImageGetter::get<type>Portrait()` methods or `Portrait::create<Type>()`
 *   factories (or directly via the subclass constructors, which finalize portrait initialization).
 *
 * Caveat:
 * - This is a `gdx::Group` and does not support `Layout`.
 * - It sets its own `size + borderSize` dimensions.
 * - Typically, if you want one in a `Table` cell, add extra `borderSize` padding.
 *
 * Mirrors `com.unciv.ui.images.Portrait` 1:1.
 */
class Portrait : public gdx::Group {
public:
    enum class Type {
        Unit,
        Building,
        Tech,
        Resource,
        Improvement,
        Promotion,
        Unique,
        Nation,
        Religion,
        UnitAction
    };

    /** Returns the texture directory prefix for [portraitType] (e.g. `"UnitPromotion"`). */
    static const std::string& typeDirectory(Type portraitType);

    /**
     * Optional runtime callbacks for `Portrait` (such as custom label creation used by
     * `PortraitResource`).
     */
    struct RuntimeHooks {
        std::function<std::shared_ptr<gdx::Label>(const std::string& text,
                                                  const gdx::Color& fontColor,
                                                  int fontSize,
                                                  int alignment)>
            createLabel;
    };

    const Type type;
    const std::string imageName;
    const float size;
    const float borderSize;

    std::shared_ptr<gdx::Image> image;
    std::shared_ptr<gdx::Group> background;
    models::ruleset::Ruleset ruleset;

    bool isPortrait = false;

    const std::string pathPortrait;
    const std::string pathIcon;

    Portrait(Type portraitType,
             std::string portraitImageName,
             float portraitSize,
             float portraitBorderSize = 2.0f);

    ~Portrait() override = default;

    /** Lazily computed `"${type.directory}Portraits/Fallback"`. */
    const std::string& pathPortraitFallback() const;

    /** Lazily computed `"${type.directory}Icons/Fallback"`. */
    const std::string& pathIconFallback() const;

    virtual gdx::Color getDefaultInnerBackgroundTint() const;
    virtual gdx::Color getDefaultOuterBackgroundTint() const;
    virtual gdx::Color getDefaultImageTint() const;
    virtual std::shared_ptr<gdx::Image> getDefaultImage();

    /** Inner image resolution (portrait -> portrait fallback -> default icon with tint). */
    std::shared_ptr<gdx::Image> getMainImage();

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

protected:
    /** Tag type allowing derived constructors to defer `initializePortrait()` until vtable setup. */
    struct DeferredInitTag {};

    Portrait(DeferredInitTag,
             Type portraitType,
             std::string portraitImageName,
             float portraitSize,
             float portraitBorderSize = 2.0f);

    /**
     * Executes the Kotlin `Portrait.init` body after the derived class vtable and members are
     * constructed, so virtual overrides (`getDefaultImage`, `getDefaultImageTint`,
     * `getCircleImage`, `getDefaultInnerBackgroundTint`, `getDefaultOuterBackgroundTint`)
     * dispatch identically to Kotlin/JVM initialization.
     */
    void initializePortrait();

    /** Overridable so portraits can use circle images from their texture to minimize texture swapping. */
    virtual std::shared_ptr<gdx::Image> getCircleImage();

private:
    std::shared_ptr<gdx::Group> getMainBackground();

    mutable std::optional<std::string> pathPortraitFallbackCache_;
    mutable std::optional<std::string> pathIconFallbackCache_;
};

/** Mirrors `com.unciv.ui.images.PortraitResource`. */
class PortraitResource : public Portrait {
public:
    PortraitResource(const std::string& name, float portraitSize, int amount = 0);
    ~PortraitResource() override = default;

    gdx::Color getDefaultInnerBackgroundTint() const override;
    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;

protected:
    std::shared_ptr<gdx::Image> getCircleImage() override;
};

/** Mirrors `com.unciv.ui.images.PortraitTech`. */
class PortraitTech : public Portrait {
public:
    PortraitTech(const std::string& name, float portraitSize);
    ~PortraitTech() override = default;

    gdx::Color getDefaultOuterBackgroundTint() const override;
    gdx::Color getDefaultImageTint() const override;
    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;

protected:
    std::shared_ptr<gdx::Image> getCircleImage() override;
};

/** Mirrors `com.unciv.ui.images.PortraitUnit`. */
class PortraitUnit : public Portrait {
public:
    PortraitUnit(const std::string& name, float portraitSize);
    ~PortraitUnit() override = default;

    gdx::Color getDefaultImageTint() const override;
    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;

protected:
    std::shared_ptr<gdx::Image> getCircleImage() override;
};

/** Mirrors `com.unciv.ui.images.PortraitBuilding`. */
class PortraitBuilding : public Portrait {
public:
    PortraitBuilding(const std::string& name, float portraitSize);
    ~PortraitBuilding() override = default;

    gdx::Color getDefaultImageTint() const override;
    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;

protected:
    std::shared_ptr<gdx::Image> getCircleImage() override;
};

/** Mirrors `com.unciv.ui.images.PortraitUnavailableWonderForTechTree`. */
class PortraitUnavailableWonderForTechTree : public Portrait {
public:
    PortraitUnavailableWonderForTechTree(const std::string& name, float portraitSize);
    ~PortraitUnavailableWonderForTechTree() override = default;

    gdx::Color getDefaultOuterBackgroundTint() const override;
};

/** Mirrors `com.unciv.ui.images.PortraitUnique`. */
class PortraitUnique : public Portrait {
public:
    PortraitUnique(const std::string& name, float portraitSize);
    ~PortraitUnique() override = default;

    gdx::Color getDefaultImageTint() const override;
};

/** Mirrors `com.unciv.ui.images.PortraitReligion`. */
class PortraitReligion : public Portrait {
public:
    PortraitReligion(const std::string& name, float portraitSize);
    ~PortraitReligion() override = default;

    gdx::Color getDefaultImageTint() const override;
};

/** Mirrors `com.unciv.ui.images.PortraitUnitAction`. */
class PortraitUnitAction : public Portrait {
public:
    PortraitUnitAction(const std::string& name, float portraitSize);
    ~PortraitUnitAction() override = default;

    gdx::Color getDefaultImageTint() const override;
};

/** Mirrors `com.unciv.ui.images.PortraitImprovement`. */
class PortraitImprovement : public Portrait {
public:
    PortraitImprovement(const std::string& name,
                        float portraitSize,
                        bool dim = false,
                        bool isPillaged = false);
    ~PortraitImprovement() override = default;

    gdx::Color getDefaultInnerBackgroundTint() const override;
    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;

protected:
    std::shared_ptr<gdx::Image> getCircleImage() override;

private:
    static gdx::Color getColorFromStats(const models::stats::Stats& stats);
};

/** Mirrors `com.unciv.ui.images.PortraitNation`. */
class PortraitNation : public Portrait {
public:
    PortraitNation(const std::string& name, float portraitSize);
    ~PortraitNation() override = default;

    std::shared_ptr<gdx::Image> getDefaultImage() override;
    gdx::Color getDefaultInnerBackgroundTint() const override;
    gdx::Color getDefaultOuterBackgroundTint() const override;
    gdx::Color getDefaultImageTint() const override;
};

/** Mirrors `com.unciv.ui.images.PortraitPromotion`. */
class PortraitPromotion : public Portrait {
public:
    int level = 0;

    static const gdx::Color defaultInnerColor;
    static const gdx::Color defaultOuterColor;

    static const gdx::Color& getDefaultInnerColor();
    static const gdx::Color& getDefaultOuterColor();

    PortraitPromotion(const std::string& name, float portraitSize);
    ~PortraitPromotion() override = default;

    std::shared_ptr<gdx::Image> getDefaultImage() override;
    gdx::Color getDefaultImageTint() const override;
    gdx::Color getDefaultOuterBackgroundTint() const override;
    gdx::Color getDefaultInnerBackgroundTint() const override;
};

} // namespace unciv::ui::images
