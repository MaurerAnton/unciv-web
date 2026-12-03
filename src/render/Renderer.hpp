#pragma once

// Renderer - the SDL2 drawing backend of the port.
//
// Replaces the parts of libGDX that the original Unciv gets "for free":
//   * com.badlogic.gdx.backends.lwjgl.LwjglApplication / LwjglGraphics, which
//     own the window, the GL context and the per-frame begin()/end() pair,
//   * com.badlogic.gdx.graphics.g2d.SpriteBatch, which every Unciv screen uses
//     for draw calls,
//   * com.unciv.ui.images.ImageGetter, which caches Textures by their file name
//     and owns the BitmapFonts loaded from the skin.
//
// All of that is concentrated here, so that no other layer of the port ever has
// to #include <SDL.h> itself.

#include <cstddef>
#include <memory>
#include <string>
#include <unordered_map>

#include <SDL.h>
#include <SDL_image.h>
#include <SDL_ttf.h>

namespace unciv {

// Alignment used by the text helpers below (the original code centres most
// labels inside their Table/Group cell instead of drawing at a raw offset).
enum class TextAlign {
    Left,
    Center,
    Right
};

// Convenience builders - callers do not have to remember SDL member order.
inline SDL_Rect makeRect(int x, int y, int w, int h) {
    SDL_Rect r;
    r.x = x;
    r.y = y;
    r.w = w;
    r.h = h;
    return r;
}

inline SDL_Color makeColor(Uint8 r, Uint8 g, Uint8 b, Uint8 a = 255) {
    SDL_Color c;
    c.r = r;
    c.g = g;
    c.b = b;
    c.a = a;
    return c;
}

class Renderer {
public:
    Renderer();
    ~Renderer();

    // Owns SDL resources and caches: not copyable, not movable.
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;
    Renderer(Renderer&&) = delete;
    Renderer& operator=(Renderer&&) = delete;

    // ---------------------------------------------------------------- window

    // Creates the window + renderer and initialises SDL_image / SDL_ttf.
    // Returns false (and records the SDL error) when any vital step fails.
    bool initialize(int width, int height, const std::string& title);
    void shutdown();
    bool isInitialized() const;

    int windowWidth() const;
    int windowHeight() const;
    void setWindowTitle(const std::string& title);
    // Re-reads the size after the user resized the window.
    void refreshWindowSize();

    // ---------------------------------------------------------------- frame

    void clear();
    void clear(const SDL_Color& color);
    void present();

    // -------------------------------------------------------------- textures

    // Caches by path; repeated calls for the same path return the same texture.
    // Returns nullptr when the file is missing or SDl_image is unavailable.
    SDL_Texture* loadTexture(const std::string& path);
    // Cached texture only - never touches the file system.
    SDL_Texture* findTexture(const std::string& path) const;
    void releaseTexture(const std::string& path);
    void clearTextureCache();
    std::size_t textureCount() const;

    bool drawTexture(SDL_Texture* texture, int x, int y);
    bool drawTexture(SDL_Texture* texture, const SDL_Rect& destination);
    bool drawTexture(SDL_Texture* texture, const SDL_Rect& source, const SDL_Rect& destination);
    // Same as above but tinted - SDL_ModTexture style colour modulation, used
    // for nation colours. The modulation is reset afterwards.
    bool drawTintedTexture(SDL_Texture* texture, const SDL_Rect& destination, const SDL_Color& tint);

    // ----------------------------------------------------------------- fonts

    // Caches by path + point size; nullptr when the font cannot be opened.
    TTF_Font* loadFont(const std::string& path, int pointSize);
    TTF_Font* findFont(const std::string& path, int pointSize) const;
    void clearFontCache();
    std::size_t fontCount() const;

    // ------------------------------------------------------------- primitives

    bool setDrawColor(const SDL_Color& color);
    bool drawRect(const SDL_Rect& rect, const SDL_Color& color, bool filled = true);
    bool drawRectOutline(const SDL_Rect& rect, const SDL_Color& color);
    bool drawRectFilled(const SDL_Rect& rect, const SDL_Color& color);
    bool drawLine(int x1, int y1, int x2, int y2, const SDL_Color& color);
    bool drawLines(const SDL_Point* points, int count, const SDL_Color& color);
    bool drawPoint(int x, int y, const SDL_Color& color);

    // ------------------------------------------------------------------ text

    // Renders UTF-8 text through SDL_ttf. (x, y) is the top-left corner.
    bool drawText(TTF_Font* font, const std::string& text, int x, int y, const SDL_Color& color);
    // Draws inside bounds, honouring the horizontal alignment. Vertically the
    // text is centred when the box is taller than the glyphs.
    bool drawText(TTF_Font* font, const std::string& text, const SDL_Rect& bounds,
                  const SDL_Color& color, TextAlign align = TextAlign::Left);
    bool measureText(TTF_Font* font, const std::string& text, int& outWidth, int& outHeight) const;
    bool measureText(TTF_Font* font, const std::string& text, SDL_Rect& outSize) const;

    // ------------------------------------------------------------------ misc

    SDL_Window* window() const;
    SDL_Renderer* sdlRenderer() const;
    const std::string& lastError() const;

private:
    using TexturePtr = std::unique_ptr<SDL_Texture, void (*)(SDL_Texture*)>;
    using FontPtr = std::unique_ptr<TTF_Font, void (*)(TTF_Font*)>;

    static std::string fontCacheKey(const std::string& path, int pointSize);

    void recordError();
    bool ensureReady() const;

    SDL_Window* window_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;

    std::unordered_map<std::string, TexturePtr> textures_;
    std::unordered_map<std::string, FontPtr> fonts_;

    int width_ = 0;
    int height_ = 0;
    bool initialized_ = false;
    bool imageInitialized_ = false;
    bool ttfInitialized_ = false;
    std::string lastError_;
};

} // namespace unciv
