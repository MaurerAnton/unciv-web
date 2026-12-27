#pragma once

#include "gdx/Graphics.hpp"
#include "unciv/ui/components/fonts/MipmappedFontTexture.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace unciv::ui::screens::basescreen {

/**
 * Lightweight GLSL shader program abstraction mirroring
 * `com.badlogic.gdx.graphics.glutils.ShaderProgram` for `TextureArraySpriteBatch`
 * and `FontLodBiasBatch`.
 */
class ShaderProgram {
public:
    static constexpr const char* POSITION_ATTRIBUTE = "a_position";
    static constexpr const char* COLOR_ATTRIBUTE = "a_color";
    static constexpr const char* TEXCOORD_ATTRIBUTE = "a_texCoord";

    /** Optional backend callbacks for real OpenGL/WebGL shader compilation and uniform uploads. */
    struct RuntimeHooks {
        std::function<bool(const std::string& vertexSource,
                           const std::string& fragmentSource,
                           std::string& outLog,
                           void*& outNativeHandle)>
            compileProgram;
        std::function<void(const ShaderProgram& program)> bindProgram;
        std::function<void(const ShaderProgram& program,
                           const std::string& name,
                           const float* values,
                           int offset,
                           int length)>
            setUniform1fv;
        std::function<void(const ShaderProgram& program,
                           const std::string& name,
                           const int* values,
                           int count)>
            setUniform1iv;
        std::function<void(ShaderProgram& program)> disposeProgram;
    };

    ShaderProgram(std::string vertexShader, std::string fragmentShader);
    ~ShaderProgram();

    bool isCompiled() const noexcept { return compiled_; }
    const std::string& getLog() const noexcept { return log_; }
    const std::string& getVertexShaderSource() const noexcept { return vertexShader_; }
    const std::string& getFragmentShaderSource() const noexcept { return fragmentShader_; }
    void* nativeHandle() const noexcept { return nativeHandle_; }
    void setNativeHandle(void* handle) noexcept { nativeHandle_ = handle; }

    void bind() const;
    void dispose();

    void setUniform1fv(const std::string& name, const float* values, int offset, int length);
    void setUniform1fv(const std::string& name, const std::vector<float>& values, int offset, int length);
    void setUniform1iv(const std::string& name, const int* values, int count);
    void setUniform1iv(const std::string& name, const std::vector<int>& values);

    const std::vector<float>* getUniform1fv(const std::string& name) const;
    const std::vector<int>* getUniform1iv(const std::string& name) const;

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    std::string vertexShader_;
    std::string fragmentShader_;
    std::string log_;
    bool compiled_ = true;
    bool disposed_ = false;
    void* nativeHandle_ = nullptr;
    std::unordered_map<std::string, std::vector<float>> uniformFloatArrays_;
    std::unordered_map<std::string, std::vector<int>> uniformIntArrays_;
};

/**
 * Optimized SpriteBatch maintaining an LFU texture-unit cache to combine draw calls
 * across multiple textures, with binding-cache invalidation and pre-flush hooks.
 *
 * Mirrors `com.unciv.ui.screens.basescreen.TextureArraySpriteBatch` 1:1.
 */
class TextureArraySpriteBatch : public gdx::SpriteBatch {
public:
    static constexpr int MAX_BATCH_SPRITES = 8191;
    static constexpr int DEFAULT_BATCH_SIZE = 3000;
    static constexpr int SPRITE_VERTEX_SIZE = 5;
    static constexpr int SPRITE_FLOAT_SIZE = SPRITE_VERTEX_SIZE * 4;
    static constexpr int VERTEX_FLOATS_WITH_TEXTURE_INDEX = 6;
    static constexpr int SPRITE_ATTRIBUTE_LENGTH = 4 * VERTEX_FLOATS_WITH_TEXTURE_INDEX;

    static constexpr int GL_SRC_ALPHA_CONST = 0x0302;
    static constexpr int GL_ONE_MINUS_SRC_ALPHA_CONST = 0x0303;

    /**
     * Optional runtime hooks decoupling `TextureArraySpriteBatch` from the platform GL driver.
     * Sensible headless/software defaults are used when hooks are unset.
     */
    struct RuntimeHooks {
        /** Queries GL_MAX_TEXTURE_IMAGE_UNITS from the driver (defaults to 16 when unset). */
        std::function<int()> queryMaxTextureImageUnits;

        /** Optional custom shader factory (defaults to constructing `ShaderProgram`). */
        std::function<std::shared_ptr<ShaderProgram>(
            const std::string& vertexSource, const std::string& fragmentSource)>
            createShader;

        /** Mirrors `texture.bind(slot)` on the GL backend. */
        std::function<void(gdx::Texture& texture, int slot)> bindTextureSlot;

        /** Mirrors `Gdx.gl.glActiveTexture(GL_TEXTURE0 + slot)`. */
        std::function<void(int slot)> setActiveTexture;

        /** Mirrors `Gdx.gl.glDepthMask(enabled)`. */
        std::function<void(bool enabled)> setDepthMask;

        /** Mirrors `glEnable/glDisable(GL_BLEND)` + `glBlendFuncSeparate`. */
        std::function<void(bool blendingEnabled,
                           int srcColor,
                           int dstColor,
                           int srcAlpha,
                           int dstAlpha)>
            applyBlendState;

        /** Mirrors `mesh.setVertices(...)` + `mesh.render(shader, GL_TRIANGLES, 0, indexCount)`. */
        std::function<void(ShaderProgram& shader,
                           const std::vector<float>& vertices,
                           int floatCount,
                           int indexCount)>
            renderMesh;
    };

    /** Number of render calls since the last `begin()`. */
    int renderCalls = 0;

    /** Number of rendering calls, ever. Will not be reset unless set manually. */
    int totalRenderCalls = 0;

    /** The maximum number of sprites rendered in one batch so far. */
    int maxSpritesInBatch = 0;

    /** Constructs a new `TextureArraySpriteBatch` with default size (3000) and default shader. */
    TextureArraySpriteBatch();

    /** Constructs a `TextureArraySpriteBatch` with `size` sprites and default shader. */
    explicit TextureArraySpriteBatch(int size);

    /** Constructs a `TextureArraySpriteBatch` with `size` sprites and optional `defaultShader`. */
    TextureArraySpriteBatch(int size, std::shared_ptr<ShaderProgram> defaultShader);

    virtual ~TextureArraySpriteBatch();

    TextureArraySpriteBatch(const TextureArraySpriteBatch&) = delete;
    TextureArraySpriteBatch& operator=(const TextureArraySpriteBatch&) = delete;

    /** Invalidates cached GL texture bindings across all `TextureArraySpriteBatch` instances. */
    static void invalidateTextureBindings() noexcept;
    static std::int64_t getTextureBindingVersion() noexcept;

    /**
     * Looks up a live `TextureArraySpriteBatch` from a base `gdx::SpriteBatch*` without requiring
     * polymorphic `gdx::SpriteBatch`.
     */
    static TextureArraySpriteBatch* findByBatch(gdx::SpriteBatch* batch) noexcept;
    static const TextureArraySpriteBatch* findByBatch(const gdx::SpriteBatch* batch) noexcept;

    virtual void begin();
    virtual void end();
    virtual void flush();
    virtual void dispose();

    void setColor(const gdx::Color& tint);
    void setColor(float r, float g, float b, float a);
    const gdx::Color& getColor() const noexcept { return color_; }
    void setPackedColor(float packedColor);
    float getPackedColor() const noexcept { return colorPacked_; }

    void draw(gdx::Texture* texture, float x, float y);
    void draw(gdx::Texture* texture, float x, float y, float width, float height);
    void draw(gdx::Texture* texture, float x, float y, float width, float height,
              float u, float v, float u2, float v2);
    void draw(gdx::Texture* texture, const float* spriteVertices, int offset, int count);
    void draw(const gdx::TextureRegion& region, float x, float y);
    void draw(const gdx::TextureRegion& region, float x, float y, float width, float height,
              float originX = 0.0f, float originY = 0.0f,
              float scaleX = 1.0f, float scaleY = 1.0f, float rotation = 0.0f);
    void draw(const gdx::NinePatch& patch, float x, float y, float width, float height);

    /** Returns a new instance of the default shader for `maximumTextureUnits`. */
    std::shared_ptr<ShaderProgram> createDefaultShader(int maximumTextureUnits) const;

    /** Queries and caches the maximum number of supported texture units. */
    int getMaxTextureUnits() const;

    /** Clears the cached `maxTextureUnits` probe (useful for tests or GL context recreation). */
    static void resetMaxTextureUnitsCache() noexcept;

    int getTextureLFUSwaps() const noexcept { return currentTextureLFUSwaps_; }
    int getTextureLFUSize() const noexcept { return currentTextureLFUSize_; }
    int getTextureLFUCapacity() const { return getMaxTextureUnits(); }

    void disableBlending();
    void enableBlending();
    bool isBlendingEnabled() const noexcept { return !blendingDisabled_; }
    bool isDrawing() const noexcept { return drawing_; }

    void setBlendFunction(int srcFunc, int dstFunc);
    void setBlendFunctionSeparate(int srcFuncColor, int dstFuncColor,
                                  int srcFuncAlpha, int dstFuncAlpha);
    int getBlendSrcFunc() const noexcept { return blendSrcFunc_; }
    int getBlendDstFunc() const noexcept { return blendDstFunc_; }
    int getBlendSrcFuncAlpha() const noexcept { return blendSrcFuncAlpha_; }
    int getBlendDstFuncAlpha() const noexcept { return blendDstFuncAlpha_; }

    void setShader(std::shared_ptr<ShaderProgram> customShader);
    std::shared_ptr<ShaderProgram> getShader() const noexcept;

    void setupMatrices();

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

    /** Wires `invalidateTextureBindings` into `MipmappedFontTexture::RuntimeHooks` if unset. */
    static void registerMipmappedFontTextureHook();

protected:
    /** Tag enabling subclasses to run `initializeBatch()` after virtual dispatch is ready. */
    struct DeferInitTag {};
    explicit TextureArraySpriteBatch(DeferInitTag);

    /** Initializes shader, LFU caches, vertex buffer, and index buffer. */
    void initializeBatch(int size, std::shared_ptr<ShaderProgram> defaultShader);

    /** Texture currently assigned to a slot; valid up to `getTextureLFUSize()`. */
    gdx::Texture* getTextureAtSlot(int slot) const noexcept;

    /** Called only for nonempty flushes, after cached bindings have been restored. */
    virtual void prepareFlush();

    /** Vertex shader override point. */
    virtual std::string getVertexShader() const;

    /** Fragment shader override point. */
    virtual std::string getFragmentShader(int maximumTextureUnits) const;

    int cachedMaxTextureUnits() const noexcept { return maxTextureUnitsLocal_; }

private:
    void registerInstance();
    void unregisterInstance();

    void bindTexture(gdx::Texture* texture, int slot);
    void restoreTextureBindings();
    void applyBlendState();
    void flushIfFull();
    int activateTextureCached(gdx::Texture* texture);
    int activateTexture(gdx::Texture* texture);
    static std::uintptr_t textureIdentifier(const gdx::Texture* texture) noexcept;
    static float packColor(const gdx::Color& c) noexcept;
    static gdx::Color unpackColor(float packed) noexcept;

    std::int64_t bindingVersion_ = 0;
    int idx_ = 0;
    int maxTextureUnitsLocal_ = 0;

    std::vector<float> vertices_;
    std::vector<std::uint16_t> indices_;
    std::vector<gdx::Texture*> usedTextures_;
    std::vector<int> usedTexturesLFU_;
    std::vector<int> textureUnitIndices_;

    float invTexWidth_ = 0.0f;
    float invTexHeight_ = 0.0f;
    bool drawing_ = false;
    bool blendingDisabled_ = false;
    bool ownsShader_ = false;

    int blendSrcFunc_ = GL_SRC_ALPHA_CONST;
    int blendDstFunc_ = GL_ONE_MINUS_SRC_ALPHA_CONST;
    int blendSrcFuncAlpha_ = GL_SRC_ALPHA_CONST;
    int blendDstFuncAlpha_ = GL_ONE_MINUS_SRC_ALPHA_CONST;

    std::shared_ptr<ShaderProgram> shader_;
    std::shared_ptr<ShaderProgram> customShader_;

    gdx::Color color_ = gdx::Color::WHITE;
    float colorPacked_ = 0.0f;

    int currentTextureLFUSize_ = 0;
    int currentTextureLFUSwaps_ = 0;
    gdx::Texture* lastTexture_ = nullptr;
    int lastTextureLFUIndex_ = -1;
};

/**
 * Keeps font sharpening per texture slot so images and text can share a draw call.
 *
 * Mirrors `com.unciv.ui.screens.basescreen.FontLodBiasBatch` 1:1.
 */
class FontLodBiasBatch : public TextureArraySpriteBatch {
public:
    static constexpr float kFontLodBias = -0.5f;

    explicit FontLodBiasBatch(int size);
    ~FontLodBiasBatch() override = default;

    const std::vector<float>& getBiases() const noexcept { return biases_; }
    const std::shared_ptr<ShaderProgram>& getFontShader() const noexcept { return fontShader_; }

protected:
    std::string getFragmentShader(int maximumTextureUnits) const override;
    void prepareFlush() override;

private:
    std::shared_ptr<ShaderProgram> fontShader_;
    std::vector<float> biases_;
};

} // namespace unciv::ui::screens::basescreen
