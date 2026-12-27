#include "gdx/Graphics.hpp"

#include <fstream>
#include <iomanip>
#include <sstream>

namespace gdx {

Color::Color(std::uint32_t rgba) {
    r = static_cast<float>((rgba >> 24) & 0xFF) / 255.0f;
    g = static_cast<float>((rgba >> 16) & 0xFF) / 255.0f;
    b = static_cast<float>((rgba >> 8) & 0xFF) / 255.0f;
    a = static_cast<float>(rgba & 0xFF) / 255.0f;
}

std::uint32_t Color::rgba8888() const {
    auto c = [](float v) -> std::uint32_t {
        return static_cast<std::uint32_t>(
            MathUtils::clamp(static_cast<int>(std::lround(v * 255.0f)), 0, 255));
    };
    return (c(r) << 24) | (c(g) << 16) | (c(b) << 8) | c(a);
}

std::uint32_t Color::rgb888() const {
    auto c = [](float v) -> std::uint32_t {
        return static_cast<std::uint32_t>(
            MathUtils::clamp(static_cast<int>(std::lround(v * 255.0f)), 0, 255));
    };
    return (c(r) << 16) | (c(g) << 8) | c(b);
}

std::string Color::toHexString(bool includeAlpha) const {
    std::ostringstream oss;
    oss << std::hex << std::setfill('0');
    if (includeAlpha) oss << std::setw(8) << rgba8888();
    else oss << std::setw(6) << rgb888();
    return oss.str();
}

void Color::toHsv(float hsv[3]) const {
    const float maxVal = std::max({r, g, b});
    const float minVal = std::min({r, g, b});
    const float range = maxVal - minVal;
    if (range == 0.0f) hsv[0] = 0.0f;
    else if (maxVal == r) hsv[0] = std::fmod(60.0f * (g - b) / range + 360.0f, 360.0f);
    else if (maxVal == g) hsv[0] = 60.0f * (b - r) / range + 120.0f;
    else hsv[0] = 60.0f * (r - g) / range + 240.0f;
    hsv[1] = maxVal > 0.0f ? (1.0f - minVal / maxVal) : 0.0f;
    hsv[2] = maxVal;
}

Color& Color::fromHsv(float h, float s, float v) {
    const float x = std::fmod(h / 60.0f + 6.0f, 6.0f);
    const int i = static_cast<int>(x);
    const float f = x - static_cast<float>(i);
    const float p = v * (1.0f - s);
    const float q = v * (1.0f - s * f);
    const float t = v * (1.0f - s * (1.0f - f));
    switch (i) {
        case 0: r = v; g = t; b = p; break;
        case 1: r = q; g = v; b = p; break;
        case 2: r = p; g = v; b = t; break;
        case 3: r = p; g = q; b = v; break;
        case 4: r = t; g = p; b = v; break;
        default: r = v; g = p; b = q; break;
    }
    return clamp();
}

Color Color::valueOf(const std::string& raw) {
    std::string hex = raw;
    if (!hex.empty() && hex[0] == '#') hex.erase(0, 1);
    auto byteAt = [&](std::size_t off) -> float {
        if (off + 2 > hex.size()) return 1.0f;
        try {
            return static_cast<float>(std::stoul(hex.substr(off, 2), nullptr, 16)) / 255.0f;
        } catch (...) {
            return 1.0f;
        }
    };
    if (hex.size() >= 8) return Color(byteAt(0), byteAt(2), byteAt(4), byteAt(6));
    if (hex.size() >= 6) return Color(byteAt(0), byteAt(2), byteAt(4), 1.0f);
    return WHITE;
}

Color Color::fromRGB(int r, int g, int b, int a) {
    return Color(r / 255.0f, g / 255.0f, b / 255.0f, a / 255.0f);
}

const Color Color::WHITE{1.0f, 1.0f, 1.0f, 1.0f};
const Color Color::LIGHT_GRAY{0.75f, 0.75f, 0.75f, 1.0f};
const Color Color::GRAY{0.5f, 0.5f, 0.5f, 1.0f};
const Color Color::DARK_GRAY{0.25f, 0.25f, 0.25f, 1.0f};
const Color Color::BLACK{0.0f, 0.0f, 0.0f, 1.0f};
const Color Color::CLEAR{0.0f, 0.0f, 0.0f, 0.0f};
const Color Color::BLUE{0.0f, 0.0f, 1.0f, 1.0f};
const Color Color::NAVY{0.0f, 0.0f, 0.5f, 1.0f};
const Color Color::ROYAL{0.255f, 0.412f, 0.882f, 1.0f};
const Color Color::SLATE{0.439f, 0.502f, 0.565f, 1.0f};
const Color Color::SKY{0.529f, 0.808f, 0.922f, 1.0f};
const Color Color::CYAN{0.0f, 1.0f, 1.0f, 1.0f};
const Color Color::TEAL{0.0f, 0.5f, 0.5f, 1.0f};
const Color Color::GREEN{0.0f, 1.0f, 0.0f, 1.0f};
const Color Color::CHARTREUSE{0.5f, 1.0f, 0.0f, 1.0f};
const Color Color::LIME{0.196f, 0.804f, 0.196f, 1.0f};
const Color Color::FOREST{0.133f, 0.545f, 0.133f, 1.0f};
const Color Color::OLIVE{0.42f, 0.557f, 0.137f, 1.0f};
const Color Color::YELLOW{1.0f, 1.0f, 0.0f, 1.0f};
const Color Color::GOLD{1.0f, 0.843f, 0.0f, 1.0f};
const Color Color::GOLDENROD{0.855f, 0.647f, 0.125f, 1.0f};
const Color Color::ORANGE{1.0f, 0.647f, 0.0f, 1.0f};
const Color Color::BROWN{0.545f, 0.271f, 0.075f, 1.0f};
const Color Color::TAN{0.824f, 0.706f, 0.549f, 1.0f};
const Color Color::FIREBRICK{0.698f, 0.133f, 0.133f, 1.0f};
const Color Color::RED{1.0f, 0.0f, 0.0f, 1.0f};
const Color Color::SCARLET{1.0f, 0.204f, 0.11f, 1.0f};
const Color Color::CORAL{1.0f, 0.498f, 0.314f, 1.0f};
const Color Color::SALMON{0.98f, 0.502f, 0.447f, 1.0f};
const Color Color::PINK{1.0f, 0.412f, 0.706f, 1.0f};
const Color Color::MAGENTA{1.0f, 0.0f, 1.0f, 1.0f};
const Color Color::PURPLE{0.627f, 0.125f, 0.941f, 1.0f};
const Color Color::VIOLET{0.933f, 0.51f, 0.933f, 1.0f};
const Color Color::MAROON{0.69f, 0.188f, 0.376f, 1.0f};

Pixmap::Pixmap(int width, int height, Format)
    : width_(std::max(0, width)), height_(std::max(0, height)),
      pixels_(static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_) * 4, 0) {}

void Pixmap::fill() {
    for (int y = 0; y < height_; ++y)
        for (int x = 0; x < width_; ++x)
            drawPixel(x, y, drawColor_);
}

void Pixmap::drawPixel(int x, int y, const Color& color) {
    if (x < 0 || y < 0 || x >= width_ || y >= height_) return;
    const std::size_t idx = (static_cast<std::size_t>(y) * static_cast<std::size_t>(width_) +
                             static_cast<std::size_t>(x)) * 4;
    pixels_[idx + 0] = static_cast<std::uint8_t>(MathUtils::clamp(color.r, 0.0f, 1.0f) * 255.0f);
    pixels_[idx + 1] = static_cast<std::uint8_t>(MathUtils::clamp(color.g, 0.0f, 1.0f) * 255.0f);
    pixels_[idx + 2] = static_cast<std::uint8_t>(MathUtils::clamp(color.b, 0.0f, 1.0f) * 255.0f);
    pixels_[idx + 3] = static_cast<std::uint8_t>(MathUtils::clamp(color.a, 0.0f, 1.0f) * 255.0f);
}

Color Pixmap::getPixel(int x, int y) const {
    if (x < 0 || y < 0 || x >= width_ || y >= height_) return Color::CLEAR;
    const std::size_t idx = (static_cast<std::size_t>(y) * static_cast<std::size_t>(width_) +
                             static_cast<std::size_t>(x)) * 4;
    return Color::fromRGB(pixels_[idx], pixels_[idx + 1], pixels_[idx + 2], pixels_[idx + 3]);
}

void Pixmap::fillRectangle(int rx, int ry, int rw, int rh) {
    for (int y = ry; y < ry + rh; ++y)
        for (int x = rx; x < rx + rw; ++x)
            drawPixel(x, y, drawColor_);
}

void Pixmap::fillCircle(int cx, int cy, int radius) {
    const int r2 = radius * radius;
    for (int y = cy - radius; y <= cy + radius; ++y)
        for (int x = cx - radius; x <= cx + radius; ++x)
            if ((x - cx) * (x - cx) + (y - cy) * (y - cy) <= r2)
                drawPixel(x, y, drawColor_);
}

Texture::Texture(int width, int height, std::string path)
    : width_(std::max(1, width)), height_(std::max(1, height)), path_(std::move(path)) {}

Texture::Texture(const Pixmap& pixmap)
    : width_(std::max(1, pixmap.getWidth())), height_(std::max(1, pixmap.getHeight())) {}

TextureRegion::TextureRegion(std::shared_ptr<Texture> texture)
    : texture_(std::move(texture)),
      regionWidth_(texture_ ? texture_->getWidth() : 1),
      regionHeight_(texture_ ? texture_->getHeight() : 1) {}

TextureRegion::TextureRegion(std::shared_ptr<Texture> texture, int x, int y, int w, int h)
    : texture_(std::move(texture)), regionX_(x), regionY_(y), regionWidth_(w), regionHeight_(h) {}

NinePatch::NinePatch(TextureRegion region, int left, int right, int top, int bottom)
    : region_(std::move(region)), left_(left), right_(right), top_(top), bottom_(bottom) {}

bool TextureAtlas::loadFromFile(const std::string& atlasPath) {
    std::ifstream in(atlasPath);
    if (!in) return false;
    std::ostringstream oss;
    oss << in.rdbuf();
    const std::string baseDir = str::substringBeforeLast(atlasPath, "/");
    return loadFromString(oss.str(), baseDir == atlasPath ? "" : baseDir);
}

bool TextureAtlas::loadFromString(const std::string& atlasText, const std::string& baseDir) {
    auto allLines = str::lines(atlasText);
    std::shared_ptr<Texture> currentPage;
    std::shared_ptr<AtlasRegion> currentRegion;

    for (const auto& raw : allLines) {
        const std::string trimmed = str::trim(raw);
        if (trimmed.empty()) {
            currentPage.reset();
            currentRegion.reset();
            continue;
        }
        if (raw.find(':') == std::string::npos) {
            if (!currentPage) {
                std::string fullPath = baseDir.empty() ? trimmed : (baseDir + "/" + trimmed);
                currentPage = std::make_shared<Texture>(512, 512, fullPath);
            } else {
                currentRegion = std::make_shared<AtlasRegion>();
                currentRegion->name = trimmed;
                regions_.push_back(currentRegion);
                byName_[trimmed] = currentRegion;
            }
            continue;
        }
        const std::string key = str::trim(str::substringBefore(trimmed, ":"));
        const std::string val = str::trim(str::substringAfter(trimmed, ":"));
        if (!currentRegion && currentPage) {
            if (key == "size") {
                auto parts = str::split(val, ',');
                if (parts.size() == 2) {
                    int w = str::toIntOrNull(parts[0]).value_or(512);
                    int h = str::toIntOrNull(parts[1]).value_or(512);
                    currentPage = std::make_shared<Texture>(w, h, currentPage->path());
                }
            }
        } else if (currentRegion) {
            if (key == "xy") {
                auto parts = str::split(val, ',');
                if (parts.size() == 2) {
                    int x = str::toIntOrNull(parts[0]).value_or(0);
                    int y = str::toIntOrNull(parts[1]).value_or(0);
                    currentRegion->setRegion(x, y, currentRegion->getRegionWidth(),
                                             currentRegion->getRegionHeight());
                }
            } else if (key == "size") {
                auto parts = str::split(val, ',');
                if (parts.size() == 2) {
                    int w = str::toIntOrNull(parts[0]).value_or(1);
                    int h = str::toIntOrNull(parts[1]).value_or(1);
                    currentRegion->setRegion(currentRegion->getRegionX(),
                                             currentRegion->getRegionY(), w, h);
                }
            } else if (key == "split") {
                auto parts = str::split(val, ',');
                if (parts.size() == 4) {
                    for (int i = 0; i < 4; ++i)
                        currentRegion->splits[i] = str::toIntOrNull(parts[i]).value_or(0);
                    currentRegion->hasSplits = true;
                }
            } else if (key == "index") {
                currentRegion->index = str::toIntOrNull(val).value_or(-1);
            }
        }
    }
    return true;
}

std::shared_ptr<TextureAtlas::AtlasRegion> TextureAtlas::findRegion(const std::string& name) const {
    auto it = byName_.find(name);
    return it != byName_.end() ? it->second : nullptr;
}

std::vector<std::shared_ptr<TextureAtlas::AtlasRegion>> TextureAtlas::findRegions(
    const std::string& name) const {
    std::vector<std::shared_ptr<AtlasRegion>> out;
    for (const auto& r : regions_) {
        if (r && r->name == name) out.push_back(r);
    }
    return out;
}

void TextureAtlas::addRegion(const std::string& name, std::shared_ptr<Texture> tex,
                             int x, int y, int w, int h) {
    auto r = std::make_shared<AtlasRegion>();
    r->name = name;
    *static_cast<TextureRegion*>(r.get()) = TextureRegion(std::move(tex), x, y, w, h);
    regions_.push_back(r);
    byName_[name] = r;
}

void TextureAtlas::dispose() {
    regions_.clear();
    byName_.clear();
}

BitmapFont::BitmapFont(float pixelSize) {
    data_.lineHeight = pixelSize * 1.25f;
    data_.capHeight = pixelSize * 0.85f;
}

float BitmapFont::measureTextWidth(const std::string& text) const {
    float maxLine = 0.0f;
    const float charAdv = data_.capHeight * 0.6f * data_.scaleX;
    for (const auto& line : str::lines(text)) {
        maxLine = std::max(maxLine, static_cast<float>(line.size()) * charAdv);
    }
    return maxLine;
}

float BitmapFont::measureTextHeight(const std::string& text, float wrapWidth) const {
    auto ls = str::lines(text);
    int totalLines = 0;
    const float charAdv = std::max(1.0f, data_.capHeight * 0.6f * data_.scaleX);
    for (const auto& line : ls) {
        if (wrapWidth > 0.0f && static_cast<float>(line.size()) * charAdv > wrapWidth) {
            int perLine = std::max(1, static_cast<int>(wrapWidth / charAdv));
            totalLines += std::max(1, static_cast<int>((line.size() + perLine - 1) / perLine));
        } else {
            totalLines += 1;
        }
    }
    return std::max(1, totalLines) * getLineHeight();
}

void GlyphLayout::setText(const BitmapFont& font, const std::string& strText, float targetWidth) {
    text = strText;
    float rawW = font.measureTextWidth(strText);
    width = (targetWidth > 0.0f) ? std::min(rawW, targetWidth) : rawW;
    height = font.measureTextHeight(strText, targetWidth);
}

void OrthographicCamera::setToOrtho(bool, float vw, float vh) {
    viewportWidth = vw;
    viewportHeight = vh;
    position.set(vw * 0.5f, vh * 0.5f, 0.0f);
}

Vector3 OrthographicCamera::unproject(const Vector3& screenCoords) const {
    float wx = position.x + (screenCoords.x - viewportWidth * 0.5f) * zoom;
    float wy = position.y + (viewportHeight * 0.5f - screenCoords.y) * zoom;
    return {wx, wy, 0.0f};
}

Vector3 OrthographicCamera::project(const Vector3& worldCoords) const {
    float sx = (worldCoords.x - position.x) / zoom + viewportWidth * 0.5f;
    float sy = viewportHeight * 0.5f - (worldCoords.y - position.y) / zoom;
    return {sx, sy, 0.0f};
}

Viewport::Viewport(float worldW, float worldH, std::shared_ptr<OrthographicCamera> cam)
    : worldWidth_(worldW), worldHeight_(worldH),
      screenWidth_(static_cast<int>(worldW)), screenHeight_(static_cast<int>(worldH)),
      camera_(cam ? std::move(cam) : std::make_shared<OrthographicCamera>(worldW, worldH)) {}

void Viewport::update(int screenW, int screenH, bool centerCamera) {
    screenWidth_ = std::max(1, screenW);
    screenHeight_ = std::max(1, screenH);
    if (camera_) {
        camera_->viewportWidth = worldWidth_;
        camera_->viewportHeight = worldHeight_;
        if (centerCamera) camera_->position.set(worldWidth_ * 0.5f, worldHeight_ * 0.5f, 0.0f);
    }
}

Vector2 Viewport::unproject(Vector2 screenCoords) const {
    float sx = screenCoords.x * (worldWidth_ / static_cast<float>(std::max(1, screenWidth_)));
    float sy = worldHeight_ -
               screenCoords.y * (worldHeight_ / static_cast<float>(std::max(1, screenHeight_)));
    return {sx, sy};
}

Vector2 Viewport::project(Vector2 worldCoords) const {
    float sx = worldCoords.x * (static_cast<float>(screenWidth_) / std::max(1.0f, worldWidth_));
    float sy = (worldHeight_ - worldCoords.y) *
               (static_cast<float>(screenHeight_) / std::max(1.0f, worldHeight_));
    return {sx, sy};
}

ExtendViewport::ExtendViewport(float minWorldW, float minWorldH)
    : Viewport(minWorldW, minWorldH), minWorldWidth_(minWorldW), minWorldHeight_(minWorldH) {}

void ExtendViewport::update(int screenW, int screenH, bool centerCamera) {
    screenWidth_ = std::max(1, screenW);
    screenHeight_ = std::max(1, screenH);
    const float scaleX = static_cast<float>(screenWidth_) / minWorldWidth_;
    const float scaleY = static_cast<float>(screenHeight_) / minWorldHeight_;
    const float scale = std::min(scaleX, scaleY);
    worldWidth_ = static_cast<float>(screenWidth_) / scale;
    worldHeight_ = static_cast<float>(screenHeight_) / scale;
    Viewport::update(screenW, screenH, centerCamera);
}

void SpriteBatch::begin() { drawing_ = true; }
void SpriteBatch::end() { drawing_ = false; }
void SpriteBatch::draw(const TextureRegion&, float, float, float, float,
                       float, float, float, float, float) {}
void SpriteBatch::draw(const NinePatch&, float, float, float, float) {}
void SpriteBatch::drawRect(float, float, float, float, const Color&) {}
void SpriteBatch::drawText(const BitmapFont&, const std::string&, float, float, const Color&) {}

} // namespace gdx
