#include "render/Renderer.hpp"

#include <utility>

namespace unciv {

namespace {

const SDL_Color kDefaultClearColor = makeColor(0, 0, 0, 255);

} // namespace

Renderer::Renderer() = default;

Renderer::~Renderer() {
    shutdown();
}

// -------------------------------------------------------------------- window

bool Renderer::initialize(int width, int height, const std::string& title) {
    if (initialized_) {
        return true;
    }

    if (width <= 0 || height <= 0) {
        lastError_ = "Renderer::initialize called with a non-positive window size";
        return false;
    }

    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        recordError();
        return false;
    }

    window_ = SDL_CreateWindow(title.empty() ? "UnCiv" : title.c_str(),
                               SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                               width, height,
                               SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
    if (window_ == nullptr) {
        recordError();
        return false;
    }

    // Accelerated + vsync when available, plain software rendering otherwise.
    renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (renderer_ == nullptr) {
        renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_SOFTWARE);
    }
    if (renderer_ == nullptr) {
        recordError();
        SDL_DestroyWindow(window_);
        window_ = nullptr;
        return false;
    }

    width_ = width;
    height_ = height;
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);

    // SDL_image: PNG is what the Unciv tilesets ship. A partial/failed init is
    // not fatal - loadTexture() then simply returns nullptr and every caller
    // falls back to its plain-colour drawing.
    const int requestedImageFormats = IMG_INIT_PNG | IMG_INIT_JPG;
    const int availableImageFormats = IMG_Init(requestedImageFormats);
    imageInitialized_ = (availableImageFormats & requestedImageFormats) != 0;
    if (!imageInitialized_) {
        imageInitialized_ = availableImageFormats != 0;
    }

    ttfInitialized_ = (TTF_Init() == 0);
    if (!ttfInitialized_) {
        // Text is optional too; the error is kept for diagnostics only.
        lastError_ = TTF_GetError() != nullptr ? std::string(TTF_GetError()) : std::string("TTF_Init failed");
    }

    initialized_ = true;
    return true;
}

void Renderer::shutdown() {
    // Caches first: textures/fonts belong to the renderer that is about to go.
    textures_.clear();
    fonts_.clear();

    if (renderer_ != nullptr) {
        SDL_DestroyRenderer(renderer_);
        renderer_ = nullptr;
    }
    if (window_ != nullptr) {
        SDL_DestroyWindow(window_);
        window_ = nullptr;
    }
    if (ttfInitialized_) {
        TTF_Quit();
        ttfInitialized_ = false;
    }
    if (imageInitialized_) {
        IMG_Quit();
        imageInitialized_ = false;
    }

    SDL_Quit();

    initialized_ = false;
    width_ = 0;
    height_ = 0;
}

bool Renderer::isInitialized() const {
    return initialized_ && renderer_ != nullptr && window_ != nullptr;
}

int Renderer::windowWidth() const {
    return width_;
}

int Renderer::windowHeight() const {
    return height_;
}

void Renderer::setWindowTitle(const std::string& title) {
    if (window_ != nullptr) {
        SDL_SetWindowTitle(window_, title.c_str());
    }
}

void Renderer::refreshWindowSize() {
    if (window_ != nullptr) {
        SDL_GetWindowSize(window_, &width_, &height_);
    }
}

// --------------------------------------------------------------------- frame

void Renderer::clear() {
    clear(kDefaultClearColor);
}

void Renderer::clear(const SDL_Color& color) {
    if (!ensureReady()) {
        return;
    }
    setDrawColor(color);
    SDL_RenderClear(renderer_);
}

void Renderer::present() {
    if (!ensureReady()) {
        return;
    }
    SDL_RenderPresent(renderer_);
}

// ------------------------------------------------------------------ textures

SDL_Texture* Renderer::loadTexture(const std::string& path) {
    if (path.empty() || renderer_ == nullptr) {
        return nullptr;
    }

    const auto cached = textures_.find(path);
    if (cached != textures_.end()) {
        return cached->second.get();
    }

    SDL_Texture* raw = IMG_LoadTexture(renderer_, path.c_str());
    if (raw == nullptr) {
        recordError();
        return nullptr;
    }

    auto inserted = textures_.emplace(path, TexturePtr(raw, &SDL_DestroyTexture));
    return inserted.first->second.get();
}

SDL_Texture* Renderer::findTexture(const std::string& path) const {
    const auto cached = textures_.find(path);
    return cached != textures_.end() ? cached->second.get() : nullptr;
}

void Renderer::releaseTexture(const std::string& path) {
    textures_.erase(path);
}

void Renderer::clearTextureCache() {
    textures_.clear();
}

std::size_t Renderer::textureCount() const {
    return textures_.size();
}

bool Renderer::drawTexture(SDL_Texture* texture, int x, int y) {
    if (texture == nullptr || !ensureReady()) {
        return false;
    }

    int textureWidth = 0;
    int textureHeight = 0;
    if (SDL_QueryTexture(texture, nullptr, nullptr, &textureWidth, &textureHeight) != 0) {
        recordError();
        return false;
    }

    return drawTexture(texture, makeRect(x, y, textureWidth, textureHeight));
}

bool Renderer::drawTexture(SDL_Texture* texture, const SDL_Rect& destination) {
    if (texture == nullptr || !ensureReady()) {
        return false;
    }
    if (SDL_RenderCopy(renderer_, texture, nullptr, &destination) != 0) {
        recordError();
        return false;
    }
    return true;
}

bool Renderer::drawTexture(SDL_Texture* texture, const SDL_Rect& source, const SDL_Rect& destination) {
    if (texture == nullptr || !ensureReady()) {
        return false;
    }
    if (SDL_RenderCopy(renderer_, texture, &source, &destination) != 0) {
        recordError();
        return false;
    }
    return true;
}

bool Renderer::drawTintedTexture(SDL_Texture* texture, const SDL_Rect& destination, const SDL_Color& tint) {
    if (texture == nullptr || !ensureReady()) {
        return false;
    }

    SDL_SetTextureColorMod(texture, tint.r, tint.g, tint.b);
    SDL_SetTextureAlphaMod(texture, tint.a);
    const bool ok = drawTexture(texture, destination);
    // Restore neutral modulation so the cached texture is reusable elsewhere.
    SDL_SetTextureColorMod(texture, 255, 255, 255);
    SDL_SetTextureAlphaMod(texture, 255);
    return ok;
}

// --------------------------------------------------------------------- fonts

std::string Renderer::fontCacheKey(const std::string& path, int pointSize) {
    return path + "|" + std::to_string(pointSize);
}

TTF_Font* Renderer::loadFont(const std::string& path, int pointSize) {
    if (path.empty() || pointSize <= 0) {
        return nullptr;
    }

    const std::string key = fontCacheKey(path, pointSize);
    const auto cached = fonts_.find(key);
    if (cached != fonts_.end()) {
        return cached->second.get();
    }

    TTF_Font* raw = TTF_OpenFont(path.c_str(), pointSize);
    if (raw == nullptr) {
        recordError();
        return nullptr;
    }

    auto inserted = fonts_.emplace(key, FontPtr(raw, &TTF_CloseFont));
    return inserted.first->second.get();
}

TTF_Font* Renderer::findFont(const std::string& path, int pointSize) const {
    const auto cached = fonts_.find(fontCacheKey(path, pointSize));
    return cached != fonts_.end() ? cached->second.get() : nullptr;
}

void Renderer::clearFontCache() {
    fonts_.clear();
}

std::size_t Renderer::fontCount() const {
    return fonts_.size();
}

// ---------------------------------------------------------------- primitives

bool Renderer::setDrawColor(const SDL_Color& color) {
    if (!ensureReady()) {
        return false;
    }
    if (SDL_SetRenderDrawColor(renderer_, color.r, color.g, color.b, color.a) != 0) {
        recordError();
        return false;
    }
    return true;
}

bool Renderer::drawRectFilled(const SDL_Rect& rect, const SDL_Color& color) {
    if (!ensureReady()) {
        return false;
    }
    if (!setDrawColor(color)) {
        return false;
    }
    if (SDL_RenderFillRect(renderer_, &rect) != 0) {
        recordError();
        return false;
    }
    return true;
}

bool Renderer::drawRectOutline(const SDL_Rect& rect, const SDL_Color& color) {
    if (!ensureReady()) {
        return false;
    }
    if (!setDrawColor(color)) {
        return false;
    }
    if (SDL_RenderDrawRect(renderer_, &rect) != 0) {
        recordError();
        return false;
    }
    return true;
}

bool Renderer::drawRect(const SDL_Rect& rect, const SDL_Color& color, bool filled) {
    return filled ? drawRectFilled(rect, color) : drawRectOutline(rect, color);
}

bool Renderer::drawLine(int x1, int y1, int x2, int y2, const SDL_Color& color) {
    if (!ensureReady()) {
        return false;
    }
    if (!setDrawColor(color)) {
        return false;
    }
    if (SDL_RenderDrawLine(renderer_, x1, y1, x2, y2) != 0) {
        recordError();
        return false;
    }
    return true;
}

bool Renderer::drawLines(const SDL_Point* points, int count, const SDL_Color& color) {
    if (points == nullptr || count < 2 || !ensureReady()) {
        return false;
    }
    if (!setDrawColor(color)) {
        return false;
    }
    if (SDL_RenderDrawLines(renderer_, points, count) != 0) {
        recordError();
        return false;
    }
    return true;
}

bool Renderer::drawPoint(int x, int y, const SDL_Color& color) {
    if (!ensureReady()) {
        return false;
    }
    if (!setDrawColor(color)) {
        return false;
    }
    if (SDL_RenderDrawPoint(renderer_, x, y) != 0) {
        recordError();
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------- text

bool Renderer::drawText(TTF_Font* font, const std::string& text, int x, int y, const SDL_Color& color) {
    if (font == nullptr || text.empty() || !ensureReady()) {
        return false;
    }

    SDL_Surface* surface = TTF_RenderUTF8_Blended(font, text.c_str(), color);
    if (surface == nullptr) {
        recordError();
        return false;
    }

    SDL_Texture* texture = SDL_CreateTextureFromSurface(renderer_, surface);
    SDL_FreeSurface(surface);
    if (texture == nullptr) {
        recordError();
        return false;
    }

    int textureWidth = 0;
    int textureHeight = 0;
    SDL_QueryTexture(texture, nullptr, nullptr, &textureWidth, &textureHeight);
    SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);

    const bool ok = drawTexture(texture, makeRect(x, y, textureWidth, textureHeight));
    // The texture is a throwaway: every call re-renders the string.
    SDL_DestroyTexture(texture);
    return ok;
}

bool Renderer::drawText(TTF_Font* font, const std::string& text, const SDL_Rect& bounds,
                        const SDL_Color& color, TextAlign align) {
    if (font == nullptr || text.empty() || !ensureReady()) {
        return false;
    }

    SDL_Rect size = makeRect(0, 0, 0, 0);
    if (!measureText(font, text, size)) {
        return false;
    }

    int x = bounds.x;
    switch (align) {
        case TextAlign::Center:
            x = bounds.x + (bounds.w - size.w) / 2;
            break;
        case TextAlign::Right:
            x = bounds.x + bounds.w - size.w;
            break;
        case TextAlign::Left:
        default:
            break;
    }
    const int y = bounds.y + (bounds.h - size.h) / 2;

    return drawText(font, text, x, y, color);
}

bool Renderer::measureText(TTF_Font* font, const std::string& text, int& outWidth, int& outHeight) const {
    if (font == nullptr) {
        return false;
    }
    if (TTF_SizeUTF8(font, text.c_str(), &outWidth, &outHeight) != 0) {
        return false;
    }
    return true;
}

bool Renderer::measureText(TTF_Font* font, const std::string& text, SDL_Rect& outSize) const {
    int width = 0;
    int height = 0;
    if (!measureText(font, text, width, height)) {
        outSize = makeRect(0, 0, 0, 0);
        return false;
    }
    outSize = makeRect(0, 0, width, height);
    return true;
}

// ---------------------------------------------------------------------- misc

SDL_Window* Renderer::window() const {
    return window_;
}

SDL_Renderer* Renderer::sdlRenderer() const {
    return renderer_;
}

const std::string& Renderer::lastError() const {
    return lastError_;
}

void Renderer::recordError() {
    const char* message = SDL_GetError();
    lastError_ = (message != nullptr) ? std::string(message) : std::string("unknown SDL error");
}

bool Renderer::ensureReady() const {
    return renderer_ != nullptr;
}

} // namespace unciv
