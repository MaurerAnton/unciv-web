#pragma once

#include "gdx/Graphics.hpp"

#include <cstdint>
#include <functional>
#include <memory>

namespace unciv::ui::components::fonts {

/**
 * Lightweight descriptor of CPU-backed pixmap texture data mirroring
 * com.badlogic.gdx.graphics.glutils.PixmapTextureData for mipmapped font pages.
 */
struct PixmapTextureData {
    std::shared_ptr<gdx::Pixmap> pixmap;
    gdx::Pixmap::Format format = gdx::Pixmap::Format::RGBA8888;
    bool useMipMaps = true;
    bool disposePixmap = false;
    bool managed = true;

    PixmapTextureData() = default;
    PixmapTextureData(std::shared_ptr<gdx::Pixmap> pixmapValue,
                      gdx::Pixmap::Format formatValue = gdx::Pixmap::Format::RGBA8888,
                      bool useMipMapsValue = true,
                      bool disposePixmapValue = false,
                      bool managedValue = true)
        : pixmap(std::move(pixmapValue)),
          format(formatValue),
          useMipMaps(useMipMapsValue),
          disposePixmap(disposePixmapValue),
          managed(managedValue) {}

    bool isPrepared() const noexcept { return pixmap != nullptr; }
    void prepare() {}
    std::shared_ptr<gdx::Pixmap> consumePixmap() const { return pixmap; }
    bool shouldUseMipMaps() const noexcept { return useMipMaps; }
    int getWidth() const noexcept { return pixmap ? pixmap->getWidth() : 0; }
    int getHeight() const noexcept { return pixmap ? pixmap->getHeight() : 0; }
};

/**
 * A font atlas page whose mipmaps are refreshed before drawing, including cached batch bindings.
 * The packer retains the complete CPU image for context restoration; glyph uploads update only
 * level zero, so multiple labels can share one mipmap regeneration.
 *
 * Mirrors com.unciv.ui.components.fonts.MipmappedFontTexture 1:1.
 */
class MipmappedFontTexture : public gdx::Texture {
public:
    /**
     * Optional runtime callbacks decoupling MipmappedFontTexture from the GL backend
     * and TextureArraySpriteBatch (until higher-layer batch/GL classes are linked).
     */
    struct RuntimeHooks {
        /** Mirrors TextureArraySpriteBatch.invalidateTextureBindings(). */
        std::function<void()> invalidateTextureBindings;

        /** Mirrors super.bind() / glBindTexture on current active unit. */
        std::function<void(const MipmappedFontTexture& texture)> bindTexture;

        /** Mirrors super.bind(unit) / glActiveTexture + glBindTexture. */
        std::function<void(const MipmappedFontTexture& texture, int unit)> bindTextureUnit;

        /** Mirrors Gdx.gl.glTexSubImage2D(glTarget, 0, x, y, w, h, glFormat, glType, pixels). */
        std::function<void(const MipmappedFontTexture& texture,
                           const gdx::Pixmap& pixmap,
                           int x,
                           int y)>
            uploadSubImage;

        /** Mirrors Gdx.gl.glGenerateMipmap(glTarget). */
        std::function<void(const MipmappedFontTexture& texture)> generateMipmap;

        /** Mirrors Texture.load(TextureData) full upload to GPU. */
        std::function<void(const MipmappedFontTexture& texture, const PixmapTextureData& data)>
            loadFullTexture;
    };

    explicit MipmappedFontTexture(std::shared_ptr<gdx::Pixmap> pagePixmap);
    explicit MipmappedFontTexture(gdx::Pixmap pagePixmap);
    virtual ~MipmappedFontTexture();

    /** Uploads a newly rasterized glyph into level 0 and marks mipmaps dirty without regenerating yet. */
    void uploadGlyph(const gdx::Pixmap& pixmap, int x, int y);

    /** Binds this texture on the active unit and regenerates mipmaps if dirty. */
    virtual void bind();

    /** Binds this texture on texture unit [unit] and regenerates mipmaps if dirty. */
    virtual void bind(int unit);

    /** Refresh a cached page only when new glyphs require it, keeping its assigned slot. */
    void prepareForDraw(int unit);

    /**
     * Performs a full upload (including context restoration), rebuilding mipmaps from the CPU page.
     * Clears mipmapsDirty before uploading so old GPU contents are not regenerated.
     */
    virtual void load(const PixmapTextureData& data);

    /** Releases GPU handle and disposes the owned CPU page pixmap (idempotent). */
    virtual void dispose();

    /** Looks up a live MipmappedFontTexture from a base gdx::Texture pointer without requiring polymorphic gdx::Texture. */
    static const MipmappedFontTexture* findByTexture(const gdx::Texture* texture) noexcept;
    static MipmappedFontTexture* findByTexture(gdx::Texture* texture) noexcept;

    /** Accessors for the owned CPU page pixmap, texture data descriptor, and state. */
    const std::shared_ptr<gdx::Pixmap>& getPagePixmap() const noexcept { return pagePixmap_; }
    const PixmapTextureData& getTextureData() const noexcept { return textureData_; }
    bool isMipmapsDirty() const noexcept { return mipmapsDirty_; }
    bool isDisposed() const noexcept { return disposed_; }
    int getTextureObjectHandle() const noexcept { return textureObjectHandle_; }
    void setTextureObjectHandle(int handle) noexcept { textureObjectHandle_ = handle; }
    gdx::Texture::TextureFilter getMinFilter() const noexcept { return minFilter_; }
    gdx::Texture::TextureFilter getMagFilter() const noexcept { return magFilter_; }
    void setFilter(gdx::Texture::TextureFilter minFilter, gdx::Texture::TextureFilter magFilter);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    void updateMipmaps();
    void blitGlyphToPage(const gdx::Pixmap& pixmap, int dstX, int dstY);

    std::shared_ptr<gdx::Pixmap> pagePixmap_;
    PixmapTextureData textureData_;
    gdx::Texture::TextureFilter minFilter_ = gdx::Texture::TextureFilter::Linear;
    gdx::Texture::TextureFilter magFilter_ = gdx::Texture::TextureFilter::Linear;
    int textureObjectHandle_ = 0;
    bool mipmapsDirty_ = false;
    bool disposed_ = false;
};

} // namespace unciv::ui::components::fonts
