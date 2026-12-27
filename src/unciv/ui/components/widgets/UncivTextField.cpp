#include "unciv/ui/components/widgets/UncivTextField.hpp"

#include "gdx/Gdx.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <mutex>
#include <thread>
#include <utility>

namespace unciv::ui::components::widgets {

namespace {

std::mutex& uncivTextFieldHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

UncivTextField::RuntimeHooks& uncivTextFieldHooksSlot() {
    static UncivTextField::RuntimeHooks hooks;
    return hooks;
}

const gdx::Skin& fallbackUncivTextFieldSkin() {
    static const gdx::Skin instance;
    return instance;
}

gdx::Rectangle actorStageBoundingBox(const gdx::Actor& actor) {
    const gdx::Vector2 bottomLeft = actor.localToStageCoordinates(gdx::Vector2{0.0f, 0.0f});
    const gdx::Vector2 topRight =
        actor.localToStageCoordinates(gdx::Vector2{actor.getWidth(), actor.getHeight()});
    return gdx::Rectangle(bottomLeft.x,
                          bottomLeft.y,
                          topRight.x - bottomLeft.x,
                          topRight.y - bottomLeft.y);
}

bool rectangleContains(const gdx::Rectangle& outer, const gdx::Rectangle& inner) noexcept {
    const float xmin = inner.x;
    const float xmax = inner.x + inner.width;
    const float ymin = inner.y;
    const float ymax = inner.y + inner.height;
    return (xmin > outer.x && xmin < outer.x + outer.width) &&
           (xmax > outer.x && xmax < outer.x + outer.width) &&
           (ymin > outer.y && ymin < outer.y + outer.height) &&
           (ymax > outer.y && ymax < outer.y + outer.height);
}

std::optional<gdx::Rectangle> rectangleOverlap(const gdx::Rectangle& a,
                                               const gdx::Rectangle& b) noexcept {
    const float overlapX = std::max(a.x, b.x);
    const float overlapWidth = std::min(a.x + a.width, b.x + b.width) - overlapX;
    const float overlapY = std::max(a.y, b.y);
    const float overlapHeight = std::min(a.y + a.height, b.y + b.height) - overlapY;
    if (overlapWidth <= 0.0f || overlapHeight <= 0.0f) {
        return std::nullopt;
    }
    return gdx::Rectangle(overlapX, overlapY, overlapWidth, overlapHeight);
}

gdx::ScrollPane* findAscendantScrollPane(const gdx::Actor* actor) noexcept {
    for (gdx::Group* cur = actor ? actor->getParent() : nullptr; cur != nullptr;
         cur = cur->getParent()) {
        if (auto* sp = dynamic_cast<gdx::ScrollPane*>(cur)) {
            return sp;
        }
    }
    return nullptr;
}

gdx::Vector2 localToAscendantCoordinates(const gdx::Actor* actor,
                                         const gdx::Actor* ascendant,
                                         gdx::Vector2 coords) noexcept {
    for (const gdx::Actor* cur = actor; cur != nullptr && cur != ascendant; cur = cur->getParent()) {
        coords.x += cur->getX();
        coords.y += cur->getY();
    }
    return coords;
}

} // namespace

// --- UncivTextFieldFocusListener ---

class UncivTextField::UncivTextFieldFocusListener final : public gdx::EventListener {
public:
    explicit UncivTextFieldFocusListener(UncivTextField* owner) : owner_(owner) {}

    bool handle(gdx::Event& event) override {
        auto* focusEvent = dynamic_cast<gdx::FocusEvent*>(&event);
        if (focusEvent == nullptr || focusEvent->type != gdx::FocusEvent::Type::keyboard) {
            return false;
        }
        if (owner_ == nullptr) return false;
        if (focusEvent->focused) {
            owner_->scrollAscendantToTextField();
        }
        if (owner_->onFocusChange_) {
            owner_->onFocusChange_(*owner_, focusEvent->focused);
        }
        return false;
    }

private:
    UncivTextField* owner_ = nullptr;
};

// --- VisibleAreaChangedListener ---

class UncivTextField::VisibleAreaChangedListener final : public gdx::InputListener {
public:
    explicit VisibleAreaChangedListener(UncivTextField* owner) : owner_(owner) {
        const RuntimeHooks hooks = UncivTextField::getRuntimeHooks();
        if (hooks.subscribeVisibleAreaChanged) {
            hooks.subscribeVisibleAreaChanged(events_, [owner = owner_]() {
                if (owner == nullptr) return;
                gdx::Stage* st = owner->getStage();
                if (st == nullptr || st->getKeyboardFocus() != owner) return;
                utils::Concurrency::run([owner]() {
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
                    utils::withGLContext([owner]() {
                        if (owner->getStage() == nullptr) return;
                        if (owner->scrollAscendantToTextField()) {
                            if (auto* scrollPane = findAscendantScrollPane(owner)) {
                                scrollPane->updateVisualScroll();
                            }
                        } else {
                            owner->openTextfieldPopup();
                        }
                    });
                });
            });
        }
    }

private:
    UncivTextField* owner_ = nullptr;
    logic::event::EventReceiver events_;
};

// --- UncivTextField ---

void UncivTextField::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(uncivTextFieldHooksMutex());
    uncivTextFieldHooksSlot() = std::move(hooks);
}

UncivTextField::RuntimeHooks UncivTextField::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(uncivTextFieldHooksMutex());
    return uncivTextFieldHooksSlot();
}

void UncivTextField::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(uncivTextFieldHooksMutex());
    uncivTextFieldHooksSlot() = RuntimeHooks{};
}

const gdx::Skin& UncivTextField::activeSkin() {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getSkin) {
        if (const gdx::Skin* skin = hooks.getSkin()) {
            return *skin;
        }
    }
    return fallbackUncivTextFieldSkin();
}

UncivTextField::UncivTextField(const std::string& hint,
                               const std::string& preEnteredText,
                               std::function<void(gdx::TextField&, bool)> onFocusChange)
    : TextFieldWithFixes(preEnteredText, activeSkin()),
      onFocusChange_(std::move(onFocusChange)) {
    setMessageText(models::translations::tr(hint));
    addListener(std::make_shared<UncivTextFieldFocusListener>(this));
    if (isAndroid_) {
        addListener(std::make_shared<VisibleAreaChangedListener>(this));
    }
}

bool UncivTextField::scrollAscendantToTextField() {
    gdx::Stage* st = getStage();
    if (st == nullptr) return false;

    const RuntimeHooks hooks = getRuntimeHooks();
    std::optional<gdx::Rectangle> visibleAreaOpt;
    if (hooks.getStageVisibleArea) {
        visibleAreaOpt = hooks.getStageVisibleArea(*st);
    }
    if (!visibleAreaOpt.has_value()) {
        return false;
    }

    const gdx::Rectangle visibleArea = *visibleAreaOpt;
    gdx::ScrollPane* scrollPane = findAscendantScrollPane(this);
    const gdx::Rectangle textFieldStageBoundingBox = actorStageBoundingBox(*this);
    if (scrollPane == nullptr) {
        return rectangleContains(visibleArea, textFieldStageBoundingBox);
    }

    const gdx::Rectangle scrollPaneBounds = actorStageBoundingBox(*scrollPane);
    const std::optional<gdx::Rectangle> visibleScrollPaneAreaOpt =
        rectangleOverlap(scrollPaneBounds, visibleArea);
    if (!visibleScrollPaneAreaOpt.has_value()) {
        return false;
    }
    const gdx::Rectangle visibleScrollPaneArea = *visibleScrollPaneAreaOpt;
    if (rectangleContains(visibleScrollPaneArea, textFieldStageBoundingBox)) {
        return true;
    }

    const std::shared_ptr<gdx::Actor> scrollContent = scrollPane->getActor();
    if (!scrollContent) {
        return false;
    }

    const gdx::Vector2 textFieldScrollContentCoords =
        localToAscendantCoordinates(this, scrollContent.get(), gdx::Vector2{0.0f, 0.0f});

    const float pixelsNotVisibleOnLeftSide =
        std::max(0.0f, visibleScrollPaneArea.x - scrollPaneBounds.x);
    const float textFieldDistanceFromLeftSide = textFieldScrollContentCoords.x;
    const float pixelsNotVisibleOnRightSide =
        std::max(0.0f,
                 (scrollPaneBounds.x + scrollPaneBounds.width) -
                     (visibleScrollPaneArea.x + visibleScrollPaneArea.width));
    const float textFieldDistanceFromRightSide =
        scrollContent->getWidth() - (textFieldScrollContentCoords.x + getWidth());
    const float pixelsNotVisibleOnTop =
        std::max(0.0f,
                 (scrollPaneBounds.y + scrollPaneBounds.height) -
                     (visibleScrollPaneArea.y + visibleScrollPaneArea.height));
    const float textFieldDistanceFromTop =
        scrollContent->getHeight() - (textFieldScrollContentCoords.y + getHeight());
    const float pixelsNotVisibleOnBottom =
        std::max(0.0f, visibleScrollPaneArea.y - scrollPaneBounds.y);
    const float textFieldDistanceFromBottom = textFieldScrollContentCoords.y;

    if (visibleScrollPaneArea.width < getWidth() ||
        visibleScrollPaneArea.height < getHeight() ||
        pixelsNotVisibleOnLeftSide > textFieldDistanceFromLeftSide ||
        pixelsNotVisibleOnRightSide > textFieldDistanceFromRightSide ||
        pixelsNotVisibleOnTop > textFieldDistanceFromTop ||
        pixelsNotVisibleOnBottom > textFieldDistanceFromBottom) {
        return false;
    }

    const float scrollXMiddle =
        textFieldScrollContentCoords.x - getWidth() * 0.5f + visibleScrollPaneArea.width * 0.5f;
    scrollPane->setScrollX(pixelsNotVisibleOnLeftSide + scrollXMiddle);

    const float scrollYMiddleGdxOrigin =
        textFieldScrollContentCoords.y + getHeight() * 0.5f + visibleScrollPaneArea.height * 0.5f;
    scrollPane->setScrollY(
        pixelsNotVisibleOnTop + scrollContent->getHeight() - scrollYMiddleGdxOrigin);

    return true;
}

void UncivTextField::openTextfieldPopup() {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.openEmergencyPopup) {
        hooks.openEmergencyPopup(*this);
        return;
    }

    gdx::Stage* st = getStage();
    if (st == nullptr) return;

    auto popup = std::make_shared<gdx::Table>();
    popup->setName("TextfieldPopup");
    auto popupTextfield = std::make_shared<TextFieldWithFixes>(*this);

    auto titleLabel = std::make_shared<gdx::Label>(popupTextfield->getMessageText());
    titleLabel->setWrap(true);
    titleLabel->setAlignment(gdx::Align::center);
    popup->add(titleLabel).width(st->getWidth() * 0.5f).colspan(2).row();
    popup->add(popupTextfield).width(st->getWidth() * 0.5f).colspan(2).row();

    std::weak_ptr<gdx::Table> weakPopup = popup;
    auto closePopup = [weakPopup, st]() {
        if (auto locked = weakPopup.lock()) {
            locked->remove();
        }
        st->setKeyboardFocus(nullptr);
        if (gdx::Gdx::isInitialized()) {
            gdx::Gdx::input().setOnscreenKeyboardVisible(false);
        }
    };

    auto cancelButton = std::make_shared<gdx::TextButton>(models::translations::tr(Constants::cancel));
    cancelButton->addListener(std::make_shared<gdx::ClickListener>(closePopup));
    popup->add(cancelButton).left();

    auto okButton = std::make_shared<gdx::TextButton>(models::translations::tr(Constants::OK));
    okButton->addListener(std::make_shared<gdx::ClickListener>([this, popupTextfield, closePopup]() {
        copyTextAndSelection(*popupTextfield);
        closePopup();
    }));
    popup->add(okButton).right().row();

    popup->pack();
    st->addActor(popup);
    st->setKeyboardFocus(popupTextfield.get());
}

// --- UncivTextField::Numeric ---

UncivTextField::Numeric::Numeric(const std::string& hint,
                                 std::optional<double> initialValue,
                                 bool integerOnly,
                                 std::function<void(gdx::TextField&, bool)> onFocusChange)
    : UncivTextField(hint, "", std::move(onFocusChange)),
      integerOnly_(integerOnly) {
    if (UncivGame::isCurrentInitialized()) {
        formatter_ = UncivGame::current().settings.getAndModifyCurrentNumberFormat(
            [](models::metadata::DecimalFormat& fmt) {
                fmt.groupingUsed = false;
            });
    } else {
        formatter_ = models::metadata::DecimalFormat::forLocale(
            models::metadata::Locale::getDefault());
        formatter_.groupingUsed = false;
    }

    if (integerOnly_) {
        formatter_.minimumFractionDigits = 0;
        formatter_.maximumFractionDigits = 0;
    }

    thousandsChar_ = formatter_.groupingSeparator;
    minusChar_ = formatter_.negativePrefix.empty() ? '-' : formatter_.negativePrefix[0];

    if (!integerOnly_) {
        allowedSymbols_.push_back(formatter_.decimalSeparator);
    }
    allowedSymbols_.push_back(minusChar_);
    if (minusChar_ != '-') {
        allowedSymbols_.push_back('-');
    }
    allowedSymbols_.push_back(thousandsChar_);
    if (std::isspace(static_cast<unsigned char>(thousandsChar_)) != 0) {
        // Space, NBSP (U+00A0), and NNBSP (U+202F)
        allowedSymbols_.append(" \xC2\xA0\xE2\x80\xAF");
    }

    setNumericText(initialValue);
    setTextFieldFilter([this](const TextFieldWithFixes&, char c) {
        return std::isdigit(static_cast<unsigned char>(c)) != 0 ||
               allowedSymbols_.find(c) != std::string::npos;
    });
    setMaxLength(26);
}

std::optional<double> UncivTextField::Numeric::getValue() const {
    const std::string& raw = getText();
    if (raw.empty()) {
        return std::nullopt;
    }

    const bool thousandsIsSpace = std::isspace(static_cast<unsigned char>(thousandsChar_)) != 0;

    // Strip thousands separators (including UTF-8 NBSP/NNBSP when thousandsChar is whitespace)
    // and normalize minus/decimal separators to standard ASCII for exact full-string parsing.
    std::string cleaned;
    cleaned.reserve(raw.size());
    for (std::size_t i = 0; i < raw.size();) {
        // Check UTF-8 NBSP (\xC2\xA0) and NNBSP (\xE2\x80\xAF)
        if (thousandsIsSpace) {
            if (i + 1 < raw.size() &&
                static_cast<unsigned char>(raw[i]) == 0xC2U &&
                static_cast<unsigned char>(raw[i + 1]) == 0xA0U) {
                i += 2;
                continue;
            }
            if (i + 2 < raw.size() &&
                static_cast<unsigned char>(raw[i]) == 0xE2U &&
                static_cast<unsigned char>(raw[i + 1]) == 0x80U &&
                static_cast<unsigned char>(raw[i + 2]) == 0xAFU) {
                i += 3;
                continue;
            }
        }
        // Check UTF-8 U+2212 Unicode minus (\xE2\x88\x92)
        if (i + 2 < raw.size() &&
            static_cast<unsigned char>(raw[i]) == 0xE2U &&
            static_cast<unsigned char>(raw[i + 1]) == 0x88U &&
            static_cast<unsigned char>(raw[i + 2]) == 0x92U) {
            cleaned.push_back('-');
            i += 3;
            continue;
        }
        const char ch = raw[i];
        ++i;
        if (ch == thousandsChar_ ||
            (thousandsIsSpace && std::isspace(static_cast<unsigned char>(ch)) != 0)) {
            continue;
        }
        if (ch == minusChar_) {
            cleaned.push_back('-');
        } else if (!integerOnly_ && ch == formatter_.decimalSeparator) {
            cleaned.push_back('.');
        } else {
            cleaned.push_back(ch);
        }
    }

    if (cleaned.empty()) {
        return std::nullopt;
    }

    // Validate full-string numeric grammar (no leading/trailing whitespace or stray characters).
    std::size_t idx = 0;
    if (cleaned[0] == '-') {
        idx = 1;
    }
    if (idx >= cleaned.size()) {
        return std::nullopt;
    }
    bool sawDigit = false;
    bool sawDot = false;
    for (; idx < cleaned.size(); ++idx) {
        const char ch = cleaned[idx];
        if (std::isdigit(static_cast<unsigned char>(ch)) != 0) {
            sawDigit = true;
        } else if (!integerOnly_ && ch == '.' && !sawDot) {
            sawDot = true;
        } else {
            return std::nullopt;
        }
    }
    if (!sawDigit) {
        return std::nullopt;
    }

    if (integerOnly_) {
        if (auto parsed = gdx::str::toLongOrNull(cleaned)) {
            return static_cast<double>(*parsed);
        }
        return std::nullopt;
    }
    return gdx::str::toDoubleOrNull(cleaned);
}

void UncivTextField::Numeric::setValue(std::optional<double> value) {
    setNumericText(value);
}

void UncivTextField::Numeric::setNumericText(std::optional<double> value) {
    if (!value.has_value()) {
        TextFieldWithFixes::setText("");
    } else if (integerOnly_) {
        TextFieldWithFixes::setText(
            formatter_.format(static_cast<std::int64_t>(std::llround(*value))));
    } else {
        TextFieldWithFixes::setText(formatter_.format(*value));
    }
}

void UncivTextField::Numeric::setText(std::string str) {
    TextFieldWithFixes::setText(std::move(str));
}

// --- UncivTextField::Integer ---

UncivTextField::Integer::Integer(const std::string& hint,
                                 std::optional<int> initialValue,
                                 std::function<void(gdx::TextField&, bool)> onFocusChange)
    : UncivTextField::Numeric(
          hint,
          initialValue.has_value() ? std::make_optional(static_cast<double>(*initialValue))
                                   : std::nullopt,
          /*integerOnly=*/true,
          std::move(onFocusChange)) {
    setMaxLength(11);
}

std::optional<int> UncivTextField::Integer::getIntValue() const {
    const auto v = getValue();
    if (!v.has_value()) {
        return std::nullopt;
    }
    return static_cast<int>(*v);
}

void UncivTextField::Integer::setIntValue(std::optional<int> value) {
    if (value.has_value()) {
        setValue(static_cast<double>(*value));
    } else {
        setValue(std::nullopt);
    }
}

} // namespace unciv::ui::components::widgets
