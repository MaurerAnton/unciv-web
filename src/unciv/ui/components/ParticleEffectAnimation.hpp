#pragma once

#include "gdx/FilesAndNet.hpp"
#include "gdx/Graphics.hpp"
#include "gdx/Math.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"

#include <cstddef>
#include <functional>
#include <iosfwd>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace unciv::ui::components {

/**
 * Disposable resource interface mirroring `com.badlogic.gdx.utils.Disposable`.
 */
class Disposable {
public:
    virtual ~Disposable() = default;
    virtual void dispose() = 0;
};

/**
 * Portable C++20 implementation of LibGDX `ParticleEmitter`, supporting `.p` definition loading,
 * atlas sprite binding, per-emitter timing/delay/duration, scaling, simulation, and rendering.
 */
class ParticleEmitter {
public:
    struct RangedNumericValue {
        bool isActive = false;
        float lowMin = 0.0f;
        float lowMax = 0.0f;

        float newLowValue() const;
        void add(float delta);
        void scale(float scaleFactor);
    };

    struct ScaledNumericValue : public RangedNumericValue {
        float highMin = 0.0f;
        float highMax = 0.0f;
        std::vector<float> scaling{1.0f};
        std::vector<float> timeline{0.0f};
        bool relative = false;

        float newHighValue() const;
        float getScale(float percent) const;
        void scale(float scaleFactor);
    };

    struct GradientColorValue {
        bool isActive = false;
        std::vector<float> colors{1.0f, 1.0f, 1.0f};
        std::vector<float> timeline{0.0f};

        void getColor(float percent, float outRgb[3]) const;
    };

    enum class SpawnShape {
        point,
        line,
        square,
        ellipse
    };

    struct Particle {
        float x = 0.0f;
        float y = 0.0f;
        float life = 0.0f;
        float currentLife = 0.0f;
        float scaleX = 1.0f;
        float scaleXDiff = 0.0f;
        float scaleY = 1.0f;
        float scaleYDiff = 0.0f;
        float rotation = 0.0f;
        float rotationDiff = 0.0f;
        float velocity = 0.0f;
        float velocityDiff = 0.0f;
        float angle = 0.0f;
        float angleCos = 1.0f;
        float angleSin = 0.0f;
        float angleDiff = 0.0f;
        float transparency = 1.0f;
        float transparencyDiff = 0.0f;
        float wind = 0.0f;
        float windDiff = 0.0f;
        float gravity = 0.0f;
        float gravityDiff = 0.0f;
        std::size_t spriteIndex = 0;
        bool active = false;
    };

    std::string name;
    RangedNumericValue delay;
    RangedNumericValue duration;
    RangedNumericValue xOffsetValue;
    RangedNumericValue yOffsetValue;
    ScaledNumericValue emission;
    ScaledNumericValue life;
    ScaledNumericValue lifeOffset;
    ScaledNumericValue spawnWidth;
    ScaledNumericValue spawnHeight;
    ScaledNumericValue xScale;
    ScaledNumericValue yScale;
    ScaledNumericValue velocity;
    ScaledNumericValue angle;
    ScaledNumericValue rotation;
    ScaledNumericValue wind;
    ScaledNumericValue gravity;
    ScaledNumericValue transparency;
    GradientColorValue tint;

    SpawnShape spawnShape = SpawnShape::point;
    bool spawnEllipseEdges = false;
    int minParticleCount = 0;
    int maxParticleCount = 4;
    bool attached = false;
    bool continuous = false;
    bool aligned = false;
    bool additive = true;
    bool behind = false;
    bool premultipliedAlpha = false;
    bool cleansUpBlendFunction = true;
    std::vector<std::string> imagePaths;
    std::vector<gdx::TextureRegion> sprites;

    ParticleEmitter() = default;
    ParticleEmitter(const ParticleEmitter& other);
    ParticleEmitter& operator=(const ParticleEmitter& other);
    ParticleEmitter(ParticleEmitter&&) noexcept = default;
    ParticleEmitter& operator=(ParticleEmitter&&) noexcept = default;

    RangedNumericValue& getDuration() noexcept { return duration; }
    const RangedNumericValue& getDuration() const noexcept { return duration; }

    void setCleansUpBlendFunction(bool cleanUp) noexcept { cleansUpBlendFunction = cleanUp; }
    bool getCleansUpBlendFunction() const noexcept { return cleansUpBlendFunction; }

    /** Parses one emitter block from a LibGDX `.p` stream. Returns true if an emitter was read. */
    bool load(std::istream& input);

    /** Binds sprite texture regions for `imagePaths` from [atlas]. */
    void loadSprites(const gdx::TextureAtlas& atlas);

    void start();
    void reset();
    void allowCompletion();
    void setPosition(float x, float y);
    void scaleSize(float scaleFactor);
    void scaleMotion(float scaleFactor);
    void update(float delta);
    void draw(gdx::SpriteBatch& batch, float delta);
    bool isComplete() const noexcept;
    void dispose();

private:
    void restart();
    void activateParticle(std::size_t index);
    bool updateParticle(Particle& particle, float delta, float deltaMillis);
    void addParticle();

    float x_ = 0.0f;
    float y_ = 0.0f;
    float delayValue_ = 0.0f;
    float delayTimer_ = 0.0f;
    float durationValue_ = 1.0f;
    float durationTimer_ = 0.0f;
    float emissionValue_ = 0.0f;
    float emissionDiff_ = 0.0f;
    float emissionDelta_ = 0.0f;
    float lifeOffsetValue_ = 0.0f;
    float lifeOffsetDiff_ = 0.0f;
    float lifeValue_ = 0.0f;
    float lifeDiff_ = 0.0f;
    float spawnWidthValue_ = 0.0f;
    float spawnWidthDiff_ = 0.0f;
    float spawnHeightValue_ = 0.0f;
    float spawnHeightDiff_ = 0.0f;
    float accumulator_ = 0.0f;
    bool firstUpdate_ = true;
    bool allowCompletion_ = false;
    std::vector<Particle> particles_;
    int activeCount_ = 0;
};

/**
 * Portable C++20 implementation of LibGDX `ParticleEffect`.
 */
class ParticleEffect : public Disposable {
public:
    std::vector<ParticleEmitter> emitters;

    ParticleEffect() = default;
    ParticleEffect(const ParticleEffect& other);
    ParticleEffect& operator=(const ParticleEffect& other);
    ParticleEffect(ParticleEffect&&) noexcept = default;
    ParticleEffect& operator=(ParticleEffect&&) noexcept = default;
    ~ParticleEffect() override = default;

    void load(const gdx::FileHandle& effectFile, const gdx::TextureAtlas& atlas);
    void loadEmitters(const gdx::FileHandle& effectFile);
    void loadEmitterImages(const gdx::TextureAtlas& atlas);

    void setEmittersCleanUpBlendFunction(bool cleanUpBlendFunction);
    void scaleEffect(float scaleFactor);
    void start();
    void reset();
    void setPosition(float x, float y);
    void update(float delta);
    void draw(gdx::SpriteBatch& batch, float delta);
    bool isComplete() const noexcept;
    void dispose() override;
};

/**
 * Hosts one template `ParticleEffect` and any number of clones, each of which can travel
 * linearly (with interpolation) over part of its lifetime.
 *
 * Mirrors `com.unciv.ui.components.ParticleEffectAnimation` 1:1.
 */
class ParticleEffectAnimation : public Disposable {
public:
    struct RuntimeHooks {
        /** Optional override mirroring `ImageGetter.getSpecificAtlas(atlasName)`. */
        std::function<std::shared_ptr<gdx::TextureAtlas>(const std::string& atlasName)>
            getSpecificAtlas;

        /** Optional override returning the `SpriteBatch` owned by a `gdx::Stage`. */
        std::function<gdx::SpriteBatch*(gdx::Stage& stage)> getStageBatch;
    };

    static constexpr const char* defaultAtlasName = "ConstructionIcons";

    /** Returns true when continuous rendering is enabled and the target texture atlas exists. */
    static bool isEnabled(const UncivGame& game,
                          const std::string& atlasName = defaultAtlasName);

    ~ParticleEffectAnimation() override = default;

    /**
     * Fetch where to draw in stage coordinates by setting the fields of [bounds].
     * For stationary effects, width=0 and height=0 are acceptable.
     */
    virtual void getTargetBounds(gdx::Rectangle& bounds) = 0;

    void dispose() override;

    /** Updates and renders all active particle effects onto [stage]. */
    void render(gdx::Stage* stage, float delta);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

protected:
    static const gdx::Vector2 halfPoint;

    /**
     * Represents one currently running particle effect clone.
     * Points are relative to `getTargetBounds`; time units are seconds.
     */
    struct ParticleEffectData {
        int index = 0;
        ParticleEffect effect;
        gdx::Vector2 startPoint = halfPoint;
        gdx::Vector2 endPoint = halfPoint;
        float delay = 0.0f;
        float travelTime = 0.0f;
        gdx::Interpolation interpolation = gdx::Interpolation::linear;

        ParticleEffectData(int effectIndex,
                           ParticleEffect clonedEffect,
                           float travelDuration,
                           gdx::Vector2 start = halfPoint,
                           gdx::Vector2 end = halfPoint,
                           float initialDelay = 0.0f,
                           gdx::Interpolation interp = gdx::Interpolation::linear)
            : index(effectIndex),
              effect(std::move(clonedEffect)),
              startPoint(start),
              endPoint(end),
              delay(initialDelay),
              travelTime(travelDuration),
              interpolation(std::move(interp)) {}

        void update(float delta);
        float currentX() const noexcept {
            return startPoint.x + percent_ * (endPoint.x - startPoint.x);
        }
        float currentY() const noexcept {
            return startPoint.y + percent_ * (endPoint.y - startPoint.y);
        }

    private:
        float accumulatedTime_ = 0.0f;
        float percent_ = 0.0f;
    };

    /** Returns how the effects should be scaled relative to their definition. */
    virtual float getScale() { return 1.0f; }

    /** Allows subclasses to customize an effect clone just before it starts. */
    virtual void configure(ParticleEffectData& data) { (void)data; }

    /**
     * Called whenever an effect completes.
     * @return how many new cloned effects should restart.
     */
    virtual int onComplete(const ParticleEffectData& effectData) {
        (void)effectData;
        return 0;
    }

    /** @return number of currently running effect clones. */
    int activeCount() const noexcept { return static_cast<int>(activeEffectData_.size()); }

    /** Loads the template effect definition and starts [count] configured instances. */
    void load(const std::string& effectsFile, const std::string& atlasName, int count);

    /** Removes every emitter whose name satisfies [predicate]. */
    static void removeEmitters(ParticleEffect& effect,
                               const std::function<bool(const std::string&)>& predicate);

private:
    static std::shared_ptr<gdx::TextureAtlas> resolveAtlas(const std::string& atlasName);
    void newEffect(int dummy);

    ParticleEffect templateEffect_;
    /** Unit: ms */
    float maxDuration_ = 0.0f;
    int nextIndex_ = 0;
    std::vector<ParticleEffectData> activeEffectData_;
    gdx::SpriteBatch effectsBatch_;
    gdx::Rectangle targetBounds_;
    float lastScale_ = 1.0f;
};

} // namespace unciv::ui::components
