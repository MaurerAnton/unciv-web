#include "unciv/ui/components/fonts/MipmappedFontTexture.hpp"

#include <algorithm>
#include <atomic>
#include <mutex>
#include <unordered_map>
#include <utility>

namespace unciv::ui::components::fonts {

namespace {

std::mutex& mipmapHooksMutex() {
    static auto* mtx = new std::mutex();
    return *mtx;
}

MipmappedFontTexture::RuntimeHooks& mipmapHooksSlot() {
    static auto* hooks = new MipmappedFontTexture::RuntimeHooks();
    return *hooks;
}

std::atomic<int>& nextTextureHandleCounter() {
    static std::atomic<int> counter{1};
    return counter;
}

std::mutex& liveMipmapRegistryMutex() {
    static auto* mtx = new std::mutex();
    return *mtx;
}

std::unordered_map<const gdx::Texture*, MipmappedFontTexture*>& liveMipmapRegistry() {
    static auto* registry = new std::unordered_map<const gdx::Texture*, MipmappedFontTexture*>();
    return *registry;
}

} // namespace

MipmappedFontTexture::MipmappedFontTexture(std::shared_ptr<gdx::Pixmap> pagePixmap)
    : gdx::Texture(pagePixmap ? pagePixmap->getWidth() : 1,
                   pagePixmap ? pagePixmap->getHeight() : 1),
      pagePixmap_(std::move(pagePixmap)),
      textureData_(pagePixmap_, gdx::Pixmap::Format::RGBA8888, true, false, true),
      textureObjectHandle_(nextTextureHandleCounter().fetch_add(1, std::memory_order_relaxed)) {
    {
        std::lock_guard<std::mutex> lock(liveMipmapRegistryMutex());
        liveMipmapRegistry()[static_cast<const gdx::Texture*>(this)] = this;
    }
    load(textureData_);
}

MipmappedFontTexture::MipmappedFontTexture(gdx::Pixmap pagePixmap)
    : MipmappedFontTexture(std::make_shared<gdx::Pixmap>(std::move(pagePixmap))) {}

MipmappedFontTexture::~MipmappedFontTexture() {
    dispose();
    std::lock_guard<std::mutex> lock(liveMipmapRegistryMutex());
    liveMipmapRegistry().erase(static_cast<const gdx::Texture*>(this));
}

void MipmappedFontTexture::uploadGlyph(const gdx::Pixmap& pixmap, int x, int y) {
    // Bypass our draw-time bind hook: adding another glyph must not regenerate
    // mipmaps left dirty by a previous label. The packer already updated pagePixmap,
    // and we also keep our CPU copy in sync if called directly.
    blitGlyphToPage(pixmap, x, y);

    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.invalidateTextureBindings) {
        hooks.invalidateTextureBindings();
    }
    if (hooks.bindTexture) {
        hooks.bindTexture(*this);
    }
    if (hooks.uploadSubImage) {
        hooks.uploadSubImage(*this, pixmap, x, y);
    }
    mipmapsDirty_ = true;
}

void MipmappedFontTexture::bind() {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.invalidateTextureBindings) {
        hooks.invalidateTextureBindings();
    }
    if (hooks.bindTexture) {
        hooks.bindTexture(*this);
    }
    updateMipmaps();
}

void MipmappedFontTexture::bind(int unit) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.invalidateTextureBindings) {
        hooks.invalidateTextureBindings();
    }
    if (hooks.bindTextureUnit) {
        hooks.bindTextureUnit(*this, unit);
    } else if (hooks.bindTexture) {
        hooks.bindTexture(*this);
    }
    updateMipmaps();
}

void MipmappedFontTexture::prepareForDraw(int unit) {
    if (mipmapsDirty_) {
        bind(unit);
    }
}

void MipmappedFontTexture::updateMipmaps() {
    if (!mipmapsDirty_) {
        return;
    }
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.generateMipmap) {
        hooks.generateMipmap(*this);
    }
    mipmapsDirty_ = false;
}

void MipmappedFontTexture::load(const PixmapTextureData& data) {
    // A full upload (including context restoration) builds mipmaps from the CPU page.
    // Do not regenerate the old GPU contents when Texture::load calls bind().
    mipmapsDirty_ = false;
    textureData_ = data;
    if (data.pixmap && data.pixmap != pagePixmap_) {
        pagePixmap_ = data.pixmap;
    }
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.loadFullTexture) {
        hooks.loadFullTexture(*this, textureData_);
    } else {
        if (hooks.bindTexture) {
            hooks.bindTexture(*this);
        }
        if (textureData_.useMipMaps && hooks.generateMipmap) {
            hooks.generateMipmap(*this);
        }
    }
}

void MipmappedFontTexture::dispose() {
    if (disposed_) {
        return;
    }
    disposed_ = true;
    gdx::Texture::dispose();
    if (pagePixmap_) {
        pagePixmap_->dispose();
    }
}

const MipmappedFontTexture* MipmappedFontTexture::findByTexture(const gdx::Texture* texture) noexcept {
    if (texture == nullptr) {
        return nullptr;
    }
    std::lock_guard<std::mutex> lock(liveMipmapRegistryMutex());
    const auto& reg = liveMipmapRegistry();
    const auto it = reg.find(texture);
    return it != reg.end() ? it->second : nullptr;
}

MipmappedFontTexture* MipmappedFontTexture::findByTexture(gdx::Texture* texture) noexcept {
    if (texture == nullptr) {
        return nullptr;
    }
    std::lock_guard<std::mutex> lock(liveMipmapRegistryMutex());
    const auto& reg = liveMipmapRegistry();
    const auto it = reg.find(texture);
    return it != reg.end() ? it->second : nullptr;
}

void MipmappedFontTexture::setFilter(gdx::Texture::TextureFilter minFilter,
                                     gdx::Texture::TextureFilter magFilter) {
    minFilter_ = minFilter;
    magFilter_ = magFilter;
    gdx::Texture::setFilter(minFilter, magFilter);
}

void MipmappedFontTexture::blitGlyphToPage(const gdx::Pixmap& pixmap, int dstX, int dstY) {
    if (!pagePixmap_) {
        return;
    }
    const int srcW = pixmap.getWidth();
    const int srcH = pixmap.getHeight();
    const int pageW = pagePixmap_->getWidth();
    const int pageH = pagePixmap_->getHeight();
    if (srcW <= 0 || srcH <= 0 || pageW <= 0 || pageH <= 0) {
        return;
    }
    for (int row = 0; row < srcH; ++row) {
        const int py = dstY + row;
        if (py < 0 || py >= pageH) continue;
        for (int col = 0; col < srcW; ++col) {
            const int px = dstX + col;
            if (px < 0 || px >= pageW) continue;
            pagePixmap_->drawPixel(px, py, pixmap.getPixel(col, row));
        }
    }
}

void MipmappedFontTexture::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(mipmapHooksMutex());
    mipmapHooksSlot() = std::move(hooks);
}

MipmappedFontTexture::RuntimeHooks MipmappedFontTexture::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(mipmapHooksMutex());
    return mipmapHooksSlot();
}

void MipmappedFontTexture::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(mipmapHooksMutex());
    mipmapHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::components::fonts
