#include "unciv/ui/screens/basescreen/FontLodBiasBatch.hpp"

#include "gdx/KotlinCompat.hpp"
#include "gdx/Math.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <exception>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace unciv::ui::screens::basescreen {

namespace {

constexpr int kDefaultMaxTextureUnits = 16;

std::mutex& shaderHooksMutex() {
    static auto* mtx = new std::mutex();
    return *mtx;
}

ShaderProgram::RuntimeHooks& shaderHooksSlot() {
    static auto* hooks = new ShaderProgram::RuntimeHooks();
    return *hooks;
}

ShaderProgram::RuntimeHooks currentShaderHooks() {
    std::lock_guard<std::mutex> lock(shaderHooksMutex());
    return shaderHooksSlot();
}

std::mutex& batchHooksMutex() {
    static auto* mtx = new std::mutex();
    return *mtx;
}

TextureArraySpriteBatch::RuntimeHooks& batchHooksSlot() {
    static auto* hooks = new TextureArraySpriteBatch::RuntimeHooks();
    return *hooks;
}

TextureArraySpriteBatch::RuntimeHooks currentBatchHooks() {
    std::lock_guard<std::mutex> lock(batchHooksMutex());
    return batchHooksSlot();
}

std::atomic<std::int64_t>& globalTextureBindingVersion() {
    static std::atomic<std::int64_t> version{0};
    return version;
}

std::mutex& maxTextureUnitsMutex() {
    static auto* mtx = new std::mutex();
    return *mtx;
}

int& cachedGlobalMaxTextureUnits() {
    static int units = -1;
    return units;
}

std::string& lastShaderErrorLog() {
    static auto* log = new std::string();
    return *log;
}

std::mutex& batchRegistryMutex() {
    static auto* mtx = new std::mutex();
    return *mtx;
}

std::unordered_map<const gdx::SpriteBatch*, TextureArraySpriteBatch*>& batchRegistry() {
    static auto* registry =
        new std::unordered_map<const gdx::SpriteBatch*, TextureArraySpriteBatch*>();
    return *registry;
}

} // namespace

// ============================================================================
// ShaderProgram
// ============================================================================

ShaderProgram::ShaderProgram(std::string vertexShader, std::string fragmentShader)
    : vertexShader_(std::move(vertexShader)), fragmentShader_(std::move(fragmentShader)) {
    const RuntimeHooks hooks = currentShaderHooks();
    if (hooks.compileProgram) {
        compiled_ = hooks.compileProgram(vertexShader_, fragmentShader_, log_, nativeHandle_);
    } else {
        compiled_ = !vertexShader_.empty() && !fragmentShader_.empty();
        if (!compiled_) {
            log_ = "Empty shader source";
        }
    }
}

ShaderProgram::~ShaderProgram() {
    dispose();
}

void ShaderProgram::bind() const {
    const RuntimeHooks hooks = currentShaderHooks();
    if (hooks.bindProgram) {
        hooks.bindProgram(*this);
    }
}

void ShaderProgram::dispose() {
    if (disposed_) {
        return;
    }
    disposed_ = true;
    const RuntimeHooks hooks = currentShaderHooks();
    if (hooks.disposeProgram) {
        hooks.disposeProgram(*this);
    }
    nativeHandle_ = nullptr;
}

void ShaderProgram::setUniform1fv(
    const std::string& name, const float* values, int offset, int length) {
    if (values == nullptr || offset < 0 || length < 0) {
        return;
    }
    std::vector<float>& dst = uniformFloatArrays_[name];
    dst.assign(values + offset, values + offset + length);

    const RuntimeHooks hooks = currentShaderHooks();
    if (hooks.setUniform1fv) {
        hooks.setUniform1fv(*this, name, values, offset, length);
    }
}

void ShaderProgram::setUniform1fv(
    const std::string& name, const std::vector<float>& values, int offset, int length) {
    if (offset < 0 || length < 0 ||
        static_cast<std::size_t>(offset + length) > values.size()) {
        return;
    }
    setUniform1fv(name, values.data(), offset, length);
}

void ShaderProgram::setUniform1iv(const std::string& name, const int* values, int count) {
    if (values == nullptr || count < 0) {
        return;
    }
    std::vector<int>& dst = uniformIntArrays_[name];
    dst.assign(values, values + count);

    const RuntimeHooks hooks = currentShaderHooks();
    if (hooks.setUniform1iv) {
        hooks.setUniform1iv(*this, name, values, count);
    }
}

void ShaderProgram::setUniform1iv(const std::string& name, const std::vector<int>& values) {
    setUniform1iv(name, values.data(), static_cast<int>(values.size()));
}

const std::vector<float>* ShaderProgram::getUniform1fv(const std::string& name) const {
    const auto it = uniformFloatArrays_.find(name);
    return (it != uniformFloatArrays_.end()) ? &it->second : nullptr;
}

const std::vector<int>* ShaderProgram::getUniform1iv(const std::string& name) const {
    const auto it = uniformIntArrays_.find(name);
    return (it != uniformIntArrays_.end()) ? &it->second : nullptr;
}

void ShaderProgram::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(shaderHooksMutex());
    shaderHooksSlot() = std::move(hooks);
}

ShaderProgram::RuntimeHooks ShaderProgram::getRuntimeHooks() {
    return currentShaderHooks();
}

void ShaderProgram::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(shaderHooksMutex());
    shaderHooksSlot() = RuntimeHooks{};
}

// ============================================================================
// TextureArraySpriteBatch
// ============================================================================

TextureArraySpriteBatch::TextureArraySpriteBatch()
    : TextureArraySpriteBatch(DEFAULT_BATCH_SIZE, nullptr) {}

TextureArraySpriteBatch::TextureArraySpriteBatch(int size)
    : TextureArraySpriteBatch(size, nullptr) {}

TextureArraySpriteBatch::TextureArraySpriteBatch(
    int size, std::shared_ptr<ShaderProgram> defaultShader) {
    registerInstance();
    colorPacked_ = packColor(color_);
    initializeBatch(size, std::move(defaultShader));
}

TextureArraySpriteBatch::TextureArraySpriteBatch(DeferInitTag) {
    registerInstance();
    colorPacked_ = packColor(color_);
}

TextureArraySpriteBatch::~TextureArraySpriteBatch() {
    dispose();
    unregisterInstance();
}

void TextureArraySpriteBatch::registerInstance() {
    std::lock_guard<std::mutex> lock(batchRegistryMutex());
    batchRegistry()[static_cast<const gdx::SpriteBatch*>(this)] = this;
}

void TextureArraySpriteBatch::unregisterInstance() {
    std::lock_guard<std::mutex> lock(batchRegistryMutex());
    batchRegistry().erase(static_cast<const gdx::SpriteBatch*>(this));
}

TextureArraySpriteBatch* TextureArraySpriteBatch::findByBatch(gdx::SpriteBatch* batch) noexcept {
    if (batch == nullptr) {
        return nullptr;
    }
    std::lock_guard<std::mutex> lock(batchRegistryMutex());
    const auto it = batchRegistry().find(batch);
    return (it != batchRegistry().end()) ? it->second : nullptr;
}

const TextureArraySpriteBatch* TextureArraySpriteBatch::findByBatch(
    const gdx::SpriteBatch* batch) noexcept {
    if (batch == nullptr) {
        return nullptr;
    }
    std::lock_guard<std::mutex> lock(batchRegistryMutex());
    const auto it = batchRegistry().find(batch);
    return (it != batchRegistry().end()) ? it->second : nullptr;
}

void TextureArraySpriteBatch::invalidateTextureBindings() noexcept {
    globalTextureBindingVersion().fetch_add(1, std::memory_order_acq_rel);
}

std::int64_t TextureArraySpriteBatch::getTextureBindingVersion() noexcept {
    return globalTextureBindingVersion().load(std::memory_order_acquire);
}

void TextureArraySpriteBatch::initializeBatch(
    int size, std::shared_ptr<ShaderProgram> defaultShader) {
    // 32767 is max signed 16-bit vertex index, so 32767 / 4 vertices per sprite = 8191 sprites max.
    if (size < 0 || size > MAX_BATCH_SPRITES) {
        throw std::invalid_argument(
            "Can't have more than 8191 sprites per batch: " + std::to_string(size));
    }

    maxTextureUnitsLocal_ = getMaxTextureUnits();
    if (maxTextureUnitsLocal_ == 0) {
        std::string errLog;
        {
            std::lock_guard<std::mutex> lock(maxTextureUnitsMutex());
            errLog = lastShaderErrorLog();
        }
        throw std::runtime_error(
            "Texture Arrays are not supported on this device:\n" + errLog);
    }

    if (!defaultShader) {
        shader_ = createDefaultShader(maxTextureUnitsLocal_);
        ownsShader_ = true;
    } else {
        shader_ = std::move(defaultShader);
        ownsShader_ = false;
    }

    usedTextures_.assign(static_cast<std::size_t>(maxTextureUnitsLocal_), nullptr);
    usedTexturesLFU_.assign(static_cast<std::size_t>(maxTextureUnitsLocal_), 0);
    textureUnitIndices_.resize(static_cast<std::size_t>(maxTextureUnitsLocal_));
    for (int i = 0; i < maxTextureUnitsLocal_; ++i) {
        textureUnitIndices_[static_cast<std::size_t>(i)] = i;
    }

    vertices_.assign(static_cast<std::size_t>(size) * static_cast<std::size_t>(SPRITE_ATTRIBUTE_LENGTH), 0.0f);

    const std::size_t indexLen = static_cast<std::size_t>(size) * 6U;
    indices_.resize(indexLen);
    std::uint16_t j = 0;
    for (std::size_t i = 0; i < indexLen; i += 6U, j = static_cast<std::uint16_t>(j + 4U)) {
        indices_[i + 0U] = j;
        indices_[i + 1U] = static_cast<std::uint16_t>(j + 1U);
        indices_[i + 2U] = static_cast<std::uint16_t>(j + 2U);
        indices_[i + 3U] = static_cast<std::uint16_t>(j + 2U);
        indices_[i + 4U] = static_cast<std::uint16_t>(j + 3U);
        indices_[i + 5U] = j;
    }

    registerMipmappedFontTextureHook();
}

std::shared_ptr<ShaderProgram> TextureArraySpriteBatch::createDefaultShader(
    int maximumTextureUnits) const {
    const std::string vertexShader = getVertexShader();
    const std::string fragmentShader = getFragmentShader(maximumTextureUnits);

    const RuntimeHooks hooks = currentBatchHooks();
    std::shared_ptr<ShaderProgram> program = hooks.createShader
        ? hooks.createShader(vertexShader, fragmentShader)
        : std::make_shared<ShaderProgram>(vertexShader, fragmentShader);

    if (!program || !program->isCompiled()) {
        const std::string log = program ? program->getLog() : "Failed to create ShaderProgram";
        throw std::invalid_argument("Error compiling shader: " + log);
    }

    return program;
}

std::string TextureArraySpriteBatch::getVertexShader() const {
    return std::string("attribute vec4 ") + ShaderProgram::POSITION_ATTRIBUTE + ";\n"
         + "attribute vec4 " + ShaderProgram::COLOR_ATTRIBUTE + ";\n"
         + "attribute vec2 " + ShaderProgram::TEXCOORD_ATTRIBUTE + "0;\n"
         + "attribute float texture_index;\n"
         + "uniform mat4 u_projTrans;\n"
         + "varying vec4 v_color;\n"
         + "varying vec2 v_texCoords;\n"
         + "varying float v_texture_index;\n"
         + "\n"
         + "void main()\n"
         + "{\n"
         + "   v_color = " + ShaderProgram::COLOR_ATTRIBUTE + ";\n"
         + "   v_color.a = v_color.a * (255.0/254.0);\n"
         + "   v_texCoords = " + ShaderProgram::TEXCOORD_ATTRIBUTE + "0;\n"
         + "   v_texture_index = texture_index;\n"
         + "   gl_Position =  u_projTrans * " + ShaderProgram::POSITION_ATTRIBUTE + ";\n"
         + "}\n";
}

std::string TextureArraySpriteBatch::getFragmentShader(int maximumTextureUnits) const {
    // Build an if/else ladder so sampler array indexing uses constant indices for GLES 2.0 compatibility.
    std::ostringstream getTextureFunction;
    getTextureFunction << "vec4 getTextureFromArray(vec2 uv) {\n";
    for (int i = 0; i < maximumTextureUnits; ++i) {
        if (i != 0) {
            getTextureFunction << " else ";
        }
        getTextureFunction << "if (v_texture_index < " << i
                           << ".5) return texture2D(u_textures[" << i << "], uv);\n";
    }
    getTextureFunction << "}\n";

    std::ostringstream out;
    out << "#ifdef GL_ES\n"
        << "#define LOWP lowp\n"
        << "precision mediump float;\n"
        << "#else\n"
        << "#define LOWP\n"
        << "#endif\n"
        << "varying LOWP vec4 v_color;\n"
        << "varying vec2 v_texCoords;\n"
        << "varying float v_texture_index;\n"
        << "uniform sampler2D u_textures[" << maximumTextureUnits << "];\n"
        << "\n"
        << getTextureFunction.str()
        << "\n"
        << "void main()\n"
        << "{\n"
        << "    gl_FragColor = v_color * getTextureFromArray(v_texCoords);\n"
        << "}";
    return out.str();
}

gdx::Texture* TextureArraySpriteBatch::getTextureAtSlot(int slot) const noexcept {
    if (slot < 0 || static_cast<std::size_t>(slot) >= usedTextures_.size()) {
        return nullptr;
    }
    return usedTextures_[static_cast<std::size_t>(slot)];
}

void TextureArraySpriteBatch::prepareFlush() {}

void TextureArraySpriteBatch::bindTexture(gdx::Texture* texture, int slot) {
    const bool current = (bindingVersion_ == getTextureBindingVersion());
    if (texture != nullptr) {
        const RuntimeHooks hooks = currentBatchHooks();
        if (hooks.bindTextureSlot) {
            hooks.bindTextureSlot(*texture, slot);
        }
        if (auto* fontTex = components::fonts::MipmappedFontTexture::findByTexture(texture)) {
            fontTex->bind(slot);
        }
    }
    invalidateTextureBindings();
    if (current) {
        bindingVersion_ = getTextureBindingVersion();
    }
}

void TextureArraySpriteBatch::restoreTextureBindings() {
    if (bindingVersion_ == getTextureBindingVersion()) {
        return;
    }
    const RuntimeHooks hooks = currentBatchHooks();
    for (int slot = 0; slot < currentTextureLFUSize_; ++slot) {
        gdx::Texture* tex = usedTextures_[static_cast<std::size_t>(slot)];
        if (tex != nullptr) {
            if (hooks.bindTextureSlot) {
                hooks.bindTextureSlot(*tex, slot);
            }
            if (auto* fontTex = components::fonts::MipmappedFontTexture::findByTexture(tex)) {
                fontTex->bind(slot);
            }
        }
    }
    invalidateTextureBindings();
    bindingVersion_ = getTextureBindingVersion();
    // Offscreen icon rendering may also have changed the shader and blend state.
    if (auto activeShader = getShader()) {
        activeShader->bind();
    }
    applyBlendState();
    if (hooks.setDepthMask) {
        hooks.setDepthMask(false);
    }
}

void TextureArraySpriteBatch::applyBlendState() {
    const RuntimeHooks hooks = currentBatchHooks();
    if (hooks.applyBlendState) {
        hooks.applyBlendState(!blendingDisabled_,
                              blendSrcFunc_,
                              blendDstFunc_,
                              blendSrcFuncAlpha_,
                              blendDstFuncAlpha_);
    }
}

void TextureArraySpriteBatch::begin() {
    if (drawing_) {
        throw std::logic_error("TextureArraySpriteBatch.end must be called before begin.");
    }

    lastTexture_ = nullptr;
    lastTextureLFUIndex_ = -1;
    renderCalls = 0;

    currentTextureLFUSize_ = 0;
    // Even an empty nested batch changes shader and blend state.
    invalidateTextureBindings();
    bindingVersion_ = getTextureBindingVersion();
    currentTextureLFUSwaps_ = 0;

    std::fill(usedTextures_.begin(), usedTextures_.end(), nullptr);
    std::fill(usedTexturesLFU_.begin(), usedTexturesLFU_.end(), 0);

    const RuntimeHooks hooks = currentBatchHooks();
    if (hooks.setDepthMask) {
        hooks.setDepthMask(false);
    }

    if (auto activeShader = getShader()) {
        activeShader->bind();
    }

    setupMatrices();
    applyBlendState();

    drawing_ = true;
    gdx::SpriteBatch::begin();
}

void TextureArraySpriteBatch::end() {
    if (!drawing_) {
        throw std::logic_error("TextureArraySpriteBatch.begin must be called before end.");
    }

    if (idx_ > 0) {
        flush();
    }

    drawing_ = false;
    gdx::SpriteBatch::end();

    const RuntimeHooks hooks = currentBatchHooks();
    if (hooks.setDepthMask) {
        hooks.setDepthMask(true);
    }
    if (isBlendingEnabled() && hooks.applyBlendState) {
        hooks.applyBlendState(false,
                              blendSrcFunc_,
                              blendDstFunc_,
                              blendSrcFuncAlpha_,
                              blendDstFuncAlpha_);
    }
}

void TextureArraySpriteBatch::dispose() {
    if (ownsShader_ && shader_) {
        shader_->dispose();
        shader_.reset();
    }
    gdx::SpriteBatch::dispose();
}

void TextureArraySpriteBatch::setColor(const gdx::Color& tint) {
    color_.set(tint);
    colorPacked_ = packColor(color_);
    gdx::SpriteBatch::setColor(tint);
}

void TextureArraySpriteBatch::setColor(float r, float g, float b, float a) {
    color_.set(r, g, b, a);
    colorPacked_ = packColor(color_);
    gdx::SpriteBatch::setColor(r, g, b, a);
}

void TextureArraySpriteBatch::setPackedColor(float packedColor) {
    color_ = unpackColor(packedColor);
    colorPacked_ = packedColor;
    gdx::SpriteBatch::setColor(color_);
}

void TextureArraySpriteBatch::flushIfFull() {
    if (static_cast<int>(vertices_.size()) - idx_ < SPRITE_ATTRIBUTE_LENGTH) {
        flush();
    }
}

void TextureArraySpriteBatch::flush() {
    if (idx_ == 0) {
        return;
    }

    restoreTextureBindings();
    prepareFlush();
    // The hook may refresh a texture in its existing slot.
    bindingVersion_ = getTextureBindingVersion();

    ++renderCalls;
    ++totalRenderCalls;

    const int spritesInBatch = idx_ / SPRITE_ATTRIBUTE_LENGTH;
    if (spritesInBatch > maxSpritesInBatch) {
        maxSpritesInBatch = spritesInBatch;
    }
    const int count = spritesInBatch * 6;

    const RuntimeHooks hooks = currentBatchHooks();
    if (hooks.setActiveTexture) {
        hooks.setActiveTexture(0);
    }

    if (hooks.renderMesh) {
        if (auto activeShader = getShader()) {
            hooks.renderMesh(*activeShader, vertices_, idx_, count);
        }
    }

    idx_ = 0;
    lastTexture_ = nullptr;
    lastTextureLFUIndex_ = -1;
}

int TextureArraySpriteBatch::activateTextureCached(gdx::Texture* texture) {
    if (texture == lastTexture_ && lastTextureLFUIndex_ >= 0) {
        return lastTextureLFUIndex_;
    }
    lastTextureLFUIndex_ = activateTexture(texture);
    lastTexture_ = texture;

    if (lastTextureLFUIndex_ >= 0 &&
        static_cast<std::size_t>(lastTextureLFUIndex_) < usedTexturesLFU_.size()) {
        ++usedTexturesLFU_[static_cast<std::size_t>(lastTextureLFUIndex_)];
    }

    return lastTextureLFUIndex_;
}

int TextureArraySpriteBatch::activateTexture(gdx::Texture* texture) {
    if (texture != nullptr) {
        invTexWidth_ = 1.0f / static_cast<float>(std::max(1, texture->getWidth()));
        invTexHeight_ = 1.0f / static_cast<float>(std::max(1, texture->getHeight()));
    } else {
        invTexWidth_ = 1.0f;
        invTexHeight_ = 1.0f;
    }

    const std::uintptr_t textureHandle = textureIdentifier(texture);

    for (int i = 0; i < currentTextureLFUSize_; ++i) {
        if (textureHandle == textureIdentifier(usedTextures_[static_cast<std::size_t>(i)])) {
            return i;
        }
    }

    if (currentTextureLFUSize_ < maxTextureUnitsLocal_) {
        usedTextures_[static_cast<std::size_t>(currentTextureLFUSize_)] = texture;
        bindTexture(texture, currentTextureLFUSize_);
        return currentTextureLFUSize_++;
    }

    if (idx_ > 0) {
        flush();
    }

    int slot = 0;
    int slotVal = usedTexturesLFU_[0];
    int maxFreq = 0;
    int average = 0;

    for (int i = 0; i < maxTextureUnitsLocal_; ++i) {
        const int val = usedTexturesLFU_[static_cast<std::size_t>(i)];
        maxFreq = std::max(val, maxFreq);
        average += val;
        if (val <= slotVal) {
            slot = i;
            slotVal = val;
        }
    }

    constexpr int kNormalizeRange = 100;
    if (maxFreq > 0) {
        for (int i = 0; i < maxTextureUnitsLocal_; ++i) {
            usedTexturesLFU_[static_cast<std::size_t>(i)] =
                usedTexturesLFU_[static_cast<std::size_t>(i)] * kNormalizeRange / maxFreq;
        }
        average = (average * kNormalizeRange) / (maxFreq * maxTextureUnitsLocal_);
    } else {
        average = 0;
    }

    usedTexturesLFU_[static_cast<std::size_t>(slot)] = average;
    usedTextures_[static_cast<std::size_t>(slot)] = texture;
    bindTexture(texture, slot);

    ++currentTextureLFUSwaps_;
    return slot;
}

void TextureArraySpriteBatch::draw(gdx::Texture* texture, float x, float y) {
    const float w = texture ? static_cast<float>(texture->getWidth()) : 1.0f;
    const float h = texture ? static_cast<float>(texture->getHeight()) : 1.0f;
    draw(texture, x, y, w, h);
}

void TextureArraySpriteBatch::draw(
    gdx::Texture* texture, float x, float y, float width, float height) {
    draw(texture, x, y, width, height, 0.0f, 1.0f, 1.0f, 0.0f);
}

void TextureArraySpriteBatch::draw(
    gdx::Texture* texture, float x, float y, float width, float height,
    float u, float v, float u2, float v2) {
    if (!drawing_) {
        throw std::logic_error("TextureArraySpriteBatch.begin must be called before draw.");
    }

    flushIfFull();
    const float ti = static_cast<float>(activateTextureCached(texture));
    const float fx2 = x + width;
    const float fy2 = y + height;
    const float col = colorPacked_;

    vertices_[static_cast<std::size_t>(idx_++)] = x;
    vertices_[static_cast<std::size_t>(idx_++)] = y;
    vertices_[static_cast<std::size_t>(idx_++)] = col;
    vertices_[static_cast<std::size_t>(idx_++)] = u;
    vertices_[static_cast<std::size_t>(idx_++)] = v;
    vertices_[static_cast<std::size_t>(idx_++)] = ti;

    vertices_[static_cast<std::size_t>(idx_++)] = x;
    vertices_[static_cast<std::size_t>(idx_++)] = fy2;
    vertices_[static_cast<std::size_t>(idx_++)] = col;
    vertices_[static_cast<std::size_t>(idx_++)] = u;
    vertices_[static_cast<std::size_t>(idx_++)] = v2;
    vertices_[static_cast<std::size_t>(idx_++)] = ti;

    vertices_[static_cast<std::size_t>(idx_++)] = fx2;
    vertices_[static_cast<std::size_t>(idx_++)] = fy2;
    vertices_[static_cast<std::size_t>(idx_++)] = col;
    vertices_[static_cast<std::size_t>(idx_++)] = u2;
    vertices_[static_cast<std::size_t>(idx_++)] = v2;
    vertices_[static_cast<std::size_t>(idx_++)] = ti;

    vertices_[static_cast<std::size_t>(idx_++)] = fx2;
    vertices_[static_cast<std::size_t>(idx_++)] = y;
    vertices_[static_cast<std::size_t>(idx_++)] = col;
    vertices_[static_cast<std::size_t>(idx_++)] = u2;
    vertices_[static_cast<std::size_t>(idx_++)] = v;
    vertices_[static_cast<std::size_t>(idx_++)] = ti;
}

void TextureArraySpriteBatch::draw(
    gdx::Texture* texture, const float* spriteVertices, int offset, int count) {
    if (!drawing_) {
        throw std::logic_error("TextureArraySpriteBatch.begin must be called before draw.");
    }
    if (count % SPRITE_FLOAT_SIZE != 0) {
        throw std::invalid_argument(
            "count must be a multiple of " + std::to_string(SPRITE_FLOAT_SIZE));
    }
    if (spriteVertices == nullptr || count <= 0) {
        return;
    }

    const float ti = static_cast<float>(activateTextureCached(texture));
    const int end = offset + count;

    for (int srcPos = offset; srcPos < end;) {
        flushIfFull();
        for (int vertex = 0; vertex < 4; ++vertex) {
            vertices_[static_cast<std::size_t>(idx_++)] = spriteVertices[srcPos++];
            vertices_[static_cast<std::size_t>(idx_++)] = spriteVertices[srcPos++];
            vertices_[static_cast<std::size_t>(idx_++)] = spriteVertices[srcPos++];
            vertices_[static_cast<std::size_t>(idx_++)] = spriteVertices[srcPos++];
            vertices_[static_cast<std::size_t>(idx_++)] = spriteVertices[srcPos++];
            vertices_[static_cast<std::size_t>(idx_++)] = ti;
        }
    }
}

void TextureArraySpriteBatch::draw(const gdx::TextureRegion& region, float x, float y) {
    draw(region,
         x,
         y,
         static_cast<float>(region.getRegionWidth()),
         static_cast<float>(region.getRegionHeight()));
}

void TextureArraySpriteBatch::draw(
    const gdx::TextureRegion& region, float x, float y, float width, float height,
    float originX, float originY, float scaleX, float scaleY, float rotation) {
    if (!drawing_) {
        throw std::logic_error("TextureArraySpriteBatch.begin must be called before draw.");
    }

    flushIfFull();
    auto texPtr = region.getTexture();
    const float ti = static_cast<float>(activateTextureCached(texPtr.get()));

    const float worldOriginX = x + originX;
    const float worldOriginY = y + originY;
    float fx = -originX;
    float fy = -originY;
    float fx2 = width - originX;
    float fy2 = height - originY;

    if (scaleX != 1.0f || scaleY != 1.0f) {
        fx *= scaleX;
        fy *= scaleY;
        fx2 *= scaleX;
        fy2 *= scaleY;
    }

    float x1 = fx;
    float y1 = fy;
    float x2 = fx;
    float y2 = fy2;
    float x3 = fx2;
    float y3 = fy2;
    float x4 = fx2;
    float y4 = fy;

    if (rotation != 0.0f) {
        const float rad = rotation * gdx::MathUtils::degreesToRadians;
        const float cosVal = std::cos(rad);
        const float sinVal = std::sin(rad);

        x1 = cosVal * fx - sinVal * fy;
        y1 = sinVal * fx + cosVal * fy;

        x2 = cosVal * fx - sinVal * fy2;
        y2 = sinVal * fx + cosVal * fy2;

        x3 = cosVal * fx2 - sinVal * fy2;
        y3 = sinVal * fx2 + cosVal * fy2;

        x4 = x1 + (x3 - x2);
        y4 = y3 - (y2 - y1);
    }

    x1 += worldOriginX;
    y1 += worldOriginY;
    x2 += worldOriginX;
    y2 += worldOriginY;
    x3 += worldOriginX;
    y3 += worldOriginY;
    x4 += worldOriginX;
    y4 += worldOriginY;

    const float texW = texPtr ? static_cast<float>(std::max(1, texPtr->getWidth())) : 1.0f;
    const float texH = texPtr ? static_cast<float>(std::max(1, texPtr->getHeight())) : 1.0f;
    float u = static_cast<float>(region.getRegionX()) / texW;
    float v2 = static_cast<float>(region.getRegionY()) / texH;
    float u2 = static_cast<float>(region.getRegionX() + region.getRegionWidth()) / texW;
    float v = static_cast<float>(region.getRegionY() + region.getRegionHeight()) / texH;
    if (region.isFlipX()) {
        std::swap(u, u2);
    }
    if (region.isFlipY()) {
        std::swap(v, v2);
    }

    const float col = colorPacked_;

    vertices_[static_cast<std::size_t>(idx_++)] = x1;
    vertices_[static_cast<std::size_t>(idx_++)] = y1;
    vertices_[static_cast<std::size_t>(idx_++)] = col;
    vertices_[static_cast<std::size_t>(idx_++)] = u;
    vertices_[static_cast<std::size_t>(idx_++)] = v;
    vertices_[static_cast<std::size_t>(idx_++)] = ti;

    vertices_[static_cast<std::size_t>(idx_++)] = x2;
    vertices_[static_cast<std::size_t>(idx_++)] = y2;
    vertices_[static_cast<std::size_t>(idx_++)] = col;
    vertices_[static_cast<std::size_t>(idx_++)] = u;
    vertices_[static_cast<std::size_t>(idx_++)] = v2;
    vertices_[static_cast<std::size_t>(idx_++)] = ti;

    vertices_[static_cast<std::size_t>(idx_++)] = x3;
    vertices_[static_cast<std::size_t>(idx_++)] = y3;
    vertices_[static_cast<std::size_t>(idx_++)] = col;
    vertices_[static_cast<std::size_t>(idx_++)] = u2;
    vertices_[static_cast<std::size_t>(idx_++)] = v2;
    vertices_[static_cast<std::size_t>(idx_++)] = ti;

    vertices_[static_cast<std::size_t>(idx_++)] = x4;
    vertices_[static_cast<std::size_t>(idx_++)] = y4;
    vertices_[static_cast<std::size_t>(idx_++)] = col;
    vertices_[static_cast<std::size_t>(idx_++)] = u2;
    vertices_[static_cast<std::size_t>(idx_++)] = v;
    vertices_[static_cast<std::size_t>(idx_++)] = ti;
}

void TextureArraySpriteBatch::draw(
    const gdx::NinePatch& patch, float x, float y, float width, float height) {
    draw(patch.getRegion(), x, y, width, height);
}

int TextureArraySpriteBatch::getMaxTextureUnits() const {
    std::lock_guard<std::mutex> lock(maxTextureUnitsMutex());
    int& maxUnits = cachedGlobalMaxTextureUnits();
    if (maxUnits == -1) {
        const RuntimeHooks hooks = currentBatchHooks();
        int candidate = hooks.queryMaxTextureImageUnits
            ? hooks.queryMaxTextureImageUnits()
            : kDefaultMaxTextureUnits;

        while (candidate > 0) {
            try {
                auto tempProg = createDefaultShader(candidate);
                tempProg->dispose();
                break;
            } catch (const std::exception& ex) {
                candidate /= 2;
                lastShaderErrorLog() = ex.what() ? ex.what() : "";
            }
        }
        maxUnits = candidate;
    }
    return maxUnits;
}

void TextureArraySpriteBatch::resetMaxTextureUnitsCache() noexcept {
    std::lock_guard<std::mutex> lock(maxTextureUnitsMutex());
    cachedGlobalMaxTextureUnits() = -1;
    lastShaderErrorLog().clear();
}

void TextureArraySpriteBatch::disableBlending() {
    if (blendingDisabled_) {
        return;
    }
    flush();
    blendingDisabled_ = true;
    if (drawing_) {
        applyBlendState();
    }
}

void TextureArraySpriteBatch::enableBlending() {
    if (!blendingDisabled_) {
        return;
    }
    flush();
    blendingDisabled_ = false;
    if (drawing_) {
        applyBlendState();
    }
}

void TextureArraySpriteBatch::setBlendFunction(int srcFunc, int dstFunc) {
    setBlendFunctionSeparate(srcFunc, dstFunc, srcFunc, dstFunc);
}

void TextureArraySpriteBatch::setBlendFunctionSeparate(
    int srcFuncColor, int dstFuncColor, int srcFuncAlpha, int dstFuncAlpha) {
    if (blendSrcFunc_ == srcFuncColor && blendDstFunc_ == dstFuncColor &&
        blendSrcFuncAlpha_ == srcFuncAlpha && blendDstFuncAlpha_ == dstFuncAlpha) {
        return;
    }
    flush();
    blendSrcFunc_ = srcFuncColor;
    blendDstFunc_ = dstFuncColor;
    blendSrcFuncAlpha_ = srcFuncAlpha;
    blendDstFuncAlpha_ = dstFuncAlpha;
    if (drawing_) {
        applyBlendState();
    }
}

void TextureArraySpriteBatch::setShader(std::shared_ptr<ShaderProgram> customShader) {
    if (drawing_) {
        flush();
    }
    customShader_ = std::move(customShader);
    if (drawing_) {
        if (auto activeShader = getShader()) {
            activeShader->bind();
        }
        setupMatrices();
    }
}

std::shared_ptr<ShaderProgram> TextureArraySpriteBatch::getShader() const noexcept {
    if (customShader_) {
        return customShader_;
    }
    return shader_;
}

void TextureArraySpriteBatch::setupMatrices() {
    if (auto activeShader = getShader()) {
        activeShader->setUniform1iv("u_textures", textureUnitIndices_);
    }
}

void TextureArraySpriteBatch::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(batchHooksMutex());
    batchHooksSlot() = std::move(hooks);
}

TextureArraySpriteBatch::RuntimeHooks TextureArraySpriteBatch::getRuntimeHooks() {
    return currentBatchHooks();
}

void TextureArraySpriteBatch::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(batchHooksMutex());
    batchHooksSlot() = RuntimeHooks{};
}

void TextureArraySpriteBatch::registerMipmappedFontTextureHook() {
    auto hooks = components::fonts::MipmappedFontTexture::getRuntimeHooks();
    if (!hooks.invalidateTextureBindings) {
        hooks.invalidateTextureBindings = []() {
            TextureArraySpriteBatch::invalidateTextureBindings();
        };
        components::fonts::MipmappedFontTexture::setRuntimeHooks(std::move(hooks));
    }
}

std::uintptr_t TextureArraySpriteBatch::textureIdentifier(const gdx::Texture* texture) noexcept {
    if (texture == nullptr) {
        return 0;
    }
    if (const auto* fontTex = components::fonts::MipmappedFontTexture::findByTexture(texture)) {
        if (fontTex->getTextureObjectHandle() != 0) {
            return static_cast<std::uintptr_t>(fontTex->getTextureObjectHandle());
        }
    }
    if (texture->nativeHandle() != nullptr) {
        return reinterpret_cast<std::uintptr_t>(texture->nativeHandle());
    }
    return reinterpret_cast<std::uintptr_t>(texture);
}

float TextureArraySpriteBatch::packColor(const gdx::Color& c) noexcept {
    const std::uint32_t r = static_cast<std::uint32_t>(
        gdx::MathUtils::clamp(static_cast<int>(c.r * 255.0f), 0, 255));
    const std::uint32_t g = static_cast<std::uint32_t>(
        gdx::MathUtils::clamp(static_cast<int>(c.g * 255.0f), 0, 255));
    const std::uint32_t b = static_cast<std::uint32_t>(
        gdx::MathUtils::clamp(static_cast<int>(c.b * 255.0f), 0, 255));
    const std::uint32_t a = static_cast<std::uint32_t>(
        gdx::MathUtils::clamp(static_cast<int>(c.a * 255.0f), 0, 255));
    // Matches LibGDX Color.toFloatBits() (ABGR with bit 24 masked to avoid NaN).
    const std::uint32_t abgr = ((a & 0xFEU) << 24U) | (b << 16U) | (g << 8U) | r;
    float bits = 0.0f;
    std::memcpy(&bits, &abgr, sizeof(float));
    return bits;
}

gdx::Color TextureArraySpriteBatch::unpackColor(float packed) noexcept {
    std::uint32_t abgr = 0;
    std::memcpy(&abgr, &packed, sizeof(std::uint32_t));
    const float r = static_cast<float>(abgr & 0xFFU) / 255.0f;
    const float g = static_cast<float>((abgr >> 8U) & 0xFFU) / 255.0f;
    const float b = static_cast<float>((abgr >> 16U) & 0xFFU) / 255.0f;
    const float a = static_cast<float>((abgr >> 24U) & 0xFFU) / 255.0f;
    return gdx::Color(r, g, b, a);
}

// ============================================================================
// FontLodBiasBatch
// ============================================================================

FontLodBiasBatch::FontLodBiasBatch(int size)
    : TextureArraySpriteBatch(DeferInitTag{}) {
    // Initialize batch after FontLodBiasBatch vtable is active so getFragmentShader() dispatches here.
    initializeBatch(size, nullptr);
    fontShader_ = getShader();
    biases_.assign(static_cast<std::size_t>(getMaxTextureUnits()), 0.0f);
}

std::string FontLodBiasBatch::getFragmentShader(int maximumTextureUnits) const {
    // Preserve the library's constant sampler indices for GLES 2 driver compatibility.
    std::string source = TextureArraySpriteBatch::getFragmentShader(maximumTextureUnits);
    source = gdx::str::replaceAll(
        source,
        "uniform sampler2D u_textures[",
        "uniform float u_lodBias[" + std::to_string(maximumTextureUnits) +
            "];\nuniform sampler2D u_textures[");
    for (int slot = 0; slot < maximumTextureUnits; ++slot) {
        const std::string slotStr = std::to_string(slot);
        source = gdx::str::replaceAll(
            source,
            "texture2D(u_textures[" + slotStr + "], uv)",
            "texture2D(u_textures[" + slotStr + "], uv, u_lodBias[" + slotStr + "])");
    }
    return source;
}

void FontLodBiasBatch::prepareFlush() {
    const int lfuSize = getTextureLFUSize();
    for (int slot = 0; slot < lfuSize; ++slot) {
        gdx::Texture* texture = getTextureAtSlot(slot);
        auto* fontTexture = components::fonts::MipmappedFontTexture::findByTexture(texture);
        if (static_cast<std::size_t>(slot) < biases_.size()) {
            biases_[static_cast<std::size_t>(slot)] = (fontTexture != nullptr) ? kFontLodBias : 0.0f;
        }
        // Cached pages can acquire more glyphs without being bound again.
        if (fontTexture != nullptr) {
            fontTexture->prepareForDraw(slot);
        }
    }
    // Custom shaders are responsible for their own sampling policy.
    if (getShader().get() == fontShader_.get() && fontShader_) {
        fontShader_->setUniform1fv("u_lodBias", biases_, 0, static_cast<int>(biases_.size()));
    }
}

} // namespace unciv::ui::screens::basescreen
