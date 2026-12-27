#include "unciv/ui/components/widgets/WrappableLabel.hpp"

#include "unciv/models/translations/TranslationExtensions.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <mutex>
#include <utility>
#include <vector>

namespace unciv::ui::components::widgets {

namespace {

std::mutex& wrappableLabelHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

WrappableLabel::RuntimeHooks& wrappableLabelHooksSlot() {
    static WrappableLabel::RuntimeHooks hooks;
    return hooks;
}

gdx::Label::LabelStyle resolveBaseLabelStyle(const gdx::Color& fontColor, int fontSize) {
    const auto hooks = WrappableLabel::getRuntimeHooks();
    gdx::Label::LabelStyle style =
        hooks.getDefaultLabelStyle ? hooks.getDefaultLabelStyle() : gdx::Label::LabelStyle{};

    if (fontColor != gdx::Color::WHITE || fontSize != unciv::Constants::defaultFontSize) {
        style.fontColor = fontColor;
        if (fontSize != unciv::Constants::defaultFontSize && hooks.getGlobalFont) {
            if (auto globalFont = hooks.getGlobalFont()) {
                style.font = std::move(globalFont);
            }
        }
    }
    return style;
}

bool isWordChar(unsigned char c) noexcept {
    // Mirrors Java/Kotlin \b word character definition for ASCII plus UTF-8 multibyte letters.
    return std::isalnum(c) != 0 || c == '_' || c >= 0x80u;
}

// Mirrors Kotlin text.split(Regex("\\b")) boundary splitting without locale-dependent std::regex pitfalls.
std::vector<std::string> splitOnWordBoundaries(const std::string& text) {
    std::vector<std::string> tokens;
    if (text.empty()) {
        return tokens;
    }

    std::size_t start = 0;
    bool prevWord = isWordChar(static_cast<unsigned char>(text[0]));
    for (std::size_t i = 1; i < text.size(); ++i) {
        const bool curWord = isWordChar(static_cast<unsigned char>(text[i]));
        if (curWord != prevWord) {
            tokens.push_back(text.substr(start, i - start));
            start = i;
            prevWord = curWord;
        }
    }
    tokens.push_back(text.substr(start));
    return tokens;
}

bool isNotBlankString(const std::string& s) noexcept {
    for (unsigned char c : s) {
        if (std::isspace(c) == 0) {
            return true;
        }
    }
    return false;
}

} // namespace

WrappableLabel::WrappableLabel(const std::string& text,
                               float expectedWidth,
                               const gdx::Color& fontColor,
                               int fontSize,
                               bool hideIcons)
    : gdx::Label(unciv::models::translations::tr(text, hideIcons, hideIcons),
                 resolveBaseLabelStyle(fontColor, fontSize)),
      expectedWidth_(expectedWidth),
      fontSize_(fontSize) {
    if (fontColor != gdx::Color::WHITE || fontSize != unciv::Constants::defaultFontSize) {
        if (fontSize != unciv::Constants::defaultFontSize) {
            const auto hooks = getRuntimeHooks();
            if (hooks.getGlobalFont) {
                setFontScale(static_cast<float>(fontSize) / ORIGINAL_FONT_SIZE);
            } else {
                // Standalone fallback when BitmapFont defaults to 18px instead of 100px.
                setFontScale(static_cast<float>(fontSize) /
                             static_cast<float>(unciv::Constants::defaultFontSize));
            }
        }
    }
    setSize(getPrefWidth(), getPrefHeight());
}

void WrappableLabel::setWrap(bool wrap) {
    measuredWidth_ = gdx::Label::getPrefWidth();
    wrapState_ = wrap;
    gdx::Label::setWrap(wrap);
}

float WrappableLabel::getMeasuredWidth() const {
    return wrapState_ ? measuredWidth_ : gdx::Label::getPrefWidth();
}

float WrappableLabel::getMinWidth() const {
    return 48.0f; // ~ 2 chars
}

float WrappableLabel::getPrefWidth() const {
    return std::min({getMeasuredWidth(), expectedWidth_, optimizedWidth_});
}

float WrappableLabel::getMaxWidth() const {
    return getMeasuredWidth();
}

float WrappableLabel::optimizePrefWidth() {
    if (!wrapState_) {
        return measuredWidth_;
    }

    const float labelRows =
        (expectedWidth_ > 0.0f) ? (std::floor(measuredWidth_ / expectedWidth_) + 1.0f) : 1.0f;
    float candidateWidth = measuredWidth_ / labelRows;
    float lineWidth = 0.0f;

    for (const std::string& word : splitOnWordBoundaries(getText())) {
        if (word.empty()) continue;
        WrappableLabel wordLabel(word,
                                 std::numeric_limits<float>::max(),
                                 gdx::Color::WHITE,
                                 fontSize_);
        const float wordWidth = wordLabel.getPrefWidth();
        lineWidth += wordWidth;
        if (lineWidth > candidateWidth) {
            if (isNotBlankString(word)) {
                candidateWidth = lineWidth;
            }
            lineWidth = 0.0f;
        }
    }

    optimizedWidth_ = std::min(candidateWidth, expectedWidth_);
    return candidateWidth;
}

void WrappableLabel::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(wrappableLabelHooksMutex());
    wrappableLabelHooksSlot() = std::move(hooks);
}

WrappableLabel::RuntimeHooks WrappableLabel::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(wrappableLabelHooksMutex());
    return wrappableLabelHooksSlot();
}

void WrappableLabel::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(wrappableLabelHooksMutex());
    wrappableLabelHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::components::widgets
