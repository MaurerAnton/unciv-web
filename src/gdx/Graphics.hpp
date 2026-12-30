#pragma once

#include "gdx/Math.hpp"
#include "gdx/KotlinCompat.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace gdx {

struct Color {
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
    float a = 1.0f;

    constexpr Color() = default;
    constexpr Color(float r, float g, float b, float a = 1.0f) : r(r), g(g), b(b), a(a) {}
    explicit Color(std::uint32_t rgba8888);

    Color cpy() const { return *this; }
    Color& set(float nr, float ng, float nb, float na = 1.0f) {
        r = nr; g = ng; b = nb; a = na; return clamp();
    }
    Color& set(const Color& c) { r = c.r; g = c.g; b = c.b; a = c.a; return *this; }
    Color& clamp() {
        r = MathUtils::clamp(r, 0.0f, 1.0f);
        g = MathUtils::clamp(g, 0.0f, 1.0f);
        b = MathUtils::clamp(b, 0.0f, 1.0f);
        a = MathUtils::clamp(a, 0.0f, 1.0f);
        return *this;
    }
    Color& mul(float s) { r *= s; g *= s; b *= s; a *= s; return clamp(); }
    Color& mul(const Color& c) { r *= c.r; g *= c.g; b *= c.b; a *= c.a; return clamp(); }
    Color& add(const Color& c) { r += c.r; g += c.g; b += c.b; a += c.a; return clamp(); }
    Color& sub(const Color& c) { r -= c.r; g -= c.g; b -= c.b; a -= c.a; return clamp(); }
    Color& lerp(const Color& target, float t) {
        r += t * (target.r - r);
        g += t * (target.g - g);
        b += t * (target.b - b);
        a += t * (target.a - a);
        return clamp();
    }

    std::uint32_t rgba8888() const;
    std::uint32_t rgb888() const;
    std::string toHexString(bool includeAlpha = true) const;
    void toHsv(float hsv[3]) const;
    Color& fromHsv(float h, float s, float v);

    static Color valueOf(const std::string& hex);
    static Color fromRGB(int r, int g, int b, int a = 255);

    bool operator==(const Color& o) const {
        return MathUtils::isEqual(r, o.r, 1e-4f) && MathUtils::isEqual(g, o.g, 1e-4f) &&
               MathUtils::isEqual(b, o.b, 1e-4f) && MathUtils::isEqual(a, o.a, 1e-4f);
    }
    bool operator!=(const Color& o) const { return !(*this == o); }

    static const Color WHITE;
    static const Color LIGHT_GRAY;
    static const Color GRAY;
    static const Color DARK_GRAY;
    static const Color BLACK;
    static const Color CLEAR;
    static const Color BLUE;
    static const Color NAVY;
    static const Color ROYAL;
    static const Color SLATE;
    static const Color SKY;
    static const Color CYAN;
    static const Color TEAL;
    static const Color GREEN;
    static const Color CHARTREUSE;
    static const Color LIME;
    static const Color FOREST;
    static const Color OLIVE;
    static const Color YELLOW;
    static const Color GOLD;
    static const Color GOLDENROD;
    static const Color ORANGE;
    static const Color BROWN;
    static const Color TAN;
    static const Color FIREBRICK;
    static const Color RED;
    static const Color SCARLET;
    static const Color CORAL;
    static const Color SALMON;
    static const Color PINK;
    static const Color MAGENTA;
    static const Color PURPLE;
    static const Color VIOLET;
    static const Color MAROON;
};

class Pixmap {
public:
    enum class Format { RGBA8888, RGB888, Alpha };

    Pixmap() = default;
    Pixmap(int width, int height, Format format = Format::RGBA8888);

    int getWidth() const { return width_; }
    int getHeight() const { return height_; }
    void setColor(const Color& color) { drawColor_ = color; }
    void fill();
    void drawPixel(int x, int y, const Color& color);
    Color getPixel(int x, int y) const;
    void fillRectangle(int x, int y, int w, int h);
    void fillCircle(int cx, int cy, int radius);
    const std::vector<std::uint8_t>& pixels() const { return pixels_; }
    void dispose() { pixels_.clear(); width_ = height_ = 0; }

private:
    int width_ = 0;
    int height_ = 0;
    Color drawColor_ = Color::WHITE;
    std::vector<std::uint8_t> pixels_;
};

class Texture {
public:
    enum class TextureFilter { Nearest, Linear, MipMapLinearLinear };

    Texture() = default;
    Texture(int width, int height, std::string path = "");
    explicit Texture(const Pixmap& pixmap);
    ~Texture() = default;

    int getWidth() const { return width_; }
    int getHeight() const { return height_; }
    const std::string& path() const { return path_; }
    const std::vector<std::uint8_t>& getPixels() const { return pixels_; }
    bool hasPixels() const { return !pixels_.empty(); }
    void setFilter(TextureFilter minFilter, TextureFilter magFilter) {
        minFilter_ = minFilter; magFilter_ = magFilter;
    }
    void* nativeHandle() const { return nativeHandle_; }
    void setNativeHandle(void* handle) { nativeHandle_ = handle; }
    void dispose() { nativeHandle_ = nullptr; pixels_.clear(); }

private:
    int width_ = 1;
    int height_ = 1;
    std::string path_;
    std::vector<std::uint8_t> pixels_;
    TextureFilter minFilter_ = TextureFilter::Linear;
    TextureFilter magFilter_ = TextureFilter::Linear;
    void* nativeHandle_ = nullptr;
};

class TextureRegion {
public:
    TextureRegion() = default;
    explicit TextureRegion(std::shared_ptr<Texture> texture);
    TextureRegion(std::shared_ptr<Texture> texture, int x, int y, int w, int h);

    std::shared_ptr<Texture> getTexture() const { return texture_; }
    int getRegionX() const { return regionX_; }
    int getRegionY() const { return regionY_; }
    int getRegionWidth() const { return regionWidth_; }
    int getRegionHeight() const { return regionHeight_; }
    void setRegion(int x, int y, int w, int h) {
        regionX_ = x; regionY_ = y; regionWidth_ = w; regionHeight_ = h;
    }
    void flip(bool x, bool y) { flipX_ ^= x; flipY_ ^= y; }
    bool isFlipX() const { return flipX_; }
    bool isFlipY() const { return flipY_; }

private:
    std::shared_ptr<Texture> texture_;
    int regionX_ = 0;
    int regionY_ = 0;
    int regionWidth_ = 1;
    int regionHeight_ = 1;
    bool flipX_ = false;
    bool flipY_ = false;
};

class NinePatch {
public:
    NinePatch() = default;
    NinePatch(TextureRegion region, int left, int right, int top, int bottom);

    const TextureRegion& getRegion() const { return region_; }
    int getLeftWidth() const { return left_; }
    int getRightWidth() const { return right_; }
    int getTopHeight() const { return top_; }
    int getBottomHeight() const { return bottom_; }
    float getTotalWidth() const { return static_cast<float>(left_ + right_); }
    float getTotalHeight() const { return static_cast<float>(top_ + bottom_); }
    void setColor(const Color& c) { color_ = c; }
    const Color& getColor() const { return color_; }

private:
    TextureRegion region_;
    int left_ = 0, right_ = 0, top_ = 0, bottom_ = 0;
    Color color_ = Color::WHITE;
};

class TextureAtlas {
public:
    struct AtlasRegion : public TextureRegion {
        std::string name;
        int index = -1;
        int splits[4] = {0, 0, 0, 0};
        bool hasSplits = false;
    };

    TextureAtlas() = default;
    bool loadFromFile(const std::string& atlasPath);
    bool loadFromString(const std::string& atlasText, const std::string& baseDir = "");

    std::shared_ptr<AtlasRegion> findRegion(const std::string& name) const;
    std::vector<std::shared_ptr<AtlasRegion>> findRegions(const std::string& name) const;
    const std::vector<std::shared_ptr<AtlasRegion>>& getRegions() const { return regions_; }
    void addRegion(const std::string& name, std::shared_ptr<Texture> tex, int x, int y, int w, int h);
    void dispose();

private:
    std::vector<std::shared_ptr<AtlasRegion>> regions_;
    std::unordered_map<std::string, std::shared_ptr<AtlasRegion>> byName_;
};

class BitmapFont {
public:
    struct Data {
        float scaleX = 1.0f;
        float scaleY = 1.0f;
        float lineHeight = 20.0f;
        float capHeight = 14.0f;
        float ascent = -4.0f;
        float descent = -4.0f;
        bool markupEnabled = false;
        void setScale(float s) { scaleX = s; scaleY = s; }
        void setScale(float sx, float sy) { scaleX = sx; scaleY = sy; }
    };

    BitmapFont() = default;
    explicit BitmapFont(float pixelSize);

    Data& getData() { return data_; }
    const Data& getData() const { return data_; }
    float getLineHeight() const { return data_.lineHeight * data_.scaleY; }
    float getCapHeight() const { return data_.capHeight * data_.scaleY; }
    float measureTextWidth(const std::string& text) const;
    float measureTextHeight(const std::string& text, float wrapWidth = 0.0f) const;
    void setColor(const Color& c) { color_ = c; }
    const Color& getColor() const { return color_; }
    void dispose() {}

private:
    Data data_;
    Color color_ = Color::WHITE;
};

struct GlyphLayout {
    float width = 0.0f;
    float height = 0.0f;
    std::string text;

    GlyphLayout() = default;
    GlyphLayout(const BitmapFont& font, const std::string& str, float targetWidth = 0.0f) {
        setText(font, str, targetWidth);
    }
    void setText(const BitmapFont& font, const std::string& str, float targetWidth = 0.0f);
};

class OrthographicCamera {
public:
    Vector3 position{0.0f, 0.0f, 0.0f};
    float viewportWidth = 1280.0f;
    float viewportHeight = 720.0f;
    float zoom = 1.0f;

    OrthographicCamera() = default;
    OrthographicCamera(float vw, float vh) : viewportWidth(vw), viewportHeight(vh) {}

    void setToOrtho(bool yDown, float vw, float vh);
    void update() {}
    Vector3 unproject(const Vector3& screenCoords) const;
    Vector3 project(const Vector3& worldCoords) const;
};

class Viewport {
public:
    Viewport() = default;
    Viewport(float worldW, float worldH, std::shared_ptr<OrthographicCamera> cam = nullptr);
    virtual ~Viewport() = default;

    virtual void update(int screenW, int screenH, bool centerCamera = false);
    float getWorldWidth() const { return worldWidth_; }
    float getWorldHeight() const { return worldHeight_; }
    int getScreenWidth() const { return screenWidth_; }
    int getScreenHeight() const { return screenHeight_; }
    std::shared_ptr<OrthographicCamera> getCamera() const { return camera_; }
    Vector2 unproject(Vector2 screenCoords) const;
    Vector2 project(Vector2 worldCoords) const;

protected:
    float worldWidth_ = 1280.0f;
    float worldHeight_ = 720.0f;
    int screenWidth_ = 1280;
    int screenHeight_ = 720;
    std::shared_ptr<OrthographicCamera> camera_ = std::make_shared<OrthographicCamera>();
};

class ExtendViewport : public Viewport {
public:
    ExtendViewport(float minWorldW, float minWorldH);
    void update(int screenW, int screenH, bool centerCamera = false) override;
private:
    float minWorldWidth_;
    float minWorldHeight_;
};

class SpriteBatch {
public:
    void begin();
    void end();
    bool isDrawing() const { return drawing_; }
    void setColor(const Color& c) { color_ = c; }
    void setColor(float r, float g, float b, float a) { color_.set(r, g, b, a); }
    const Color& getColor() const { return color_; }
    void draw(const TextureRegion& region, float x, float y, float w, float h,
              float originX = 0.0f, float originY = 0.0f,
              float scaleX = 1.0f, float scaleY = 1.0f, float rotation = 0.0f);
    void draw(const NinePatch& patch, float x, float y, float w, float h);
    void drawRect(float x, float y, float w, float h, const Color& fill);
    void drawText(const BitmapFont& font, const std::string& text, float x, float y,
                  const Color& tint);
    void flush() {}
    void dispose() {}
    int getDrawCalls() const { return drawCalls_; }
    void resetDrawCalls() { drawCalls_ = 0; }
    static void setActiveSdlRenderer(void* renderer);
    static void* activeSdlRenderer();

private:
    bool drawing_ = false;
    Color color_ = Color::WHITE;
    int drawCalls_ = 0;
};

} // namespace gdx
