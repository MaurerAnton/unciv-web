#include "unciv/ui/screens/worldscreen/chat/ChatPopup.hpp"

#include "gdx/Graphics.hpp"
#include "gdx/Input.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/widgets/ColorMarkupLabel.hpp"
#include "unciv/ui/components/widgets/IconCircleButton.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"

#include <cstdint>
#include <mutex>
#include <unordered_map>
#include <utility>
#include <vector>

namespace unciv::ui::screens::worldscreen::chat {

namespace {

constexpr double kNameMinContrast = 3.0;
constexpr float kNameLighten = 0.18f;
constexpr float kNameMinLightness = 0.55f;

const std::unordered_map<std::string, gdx::Color>& civChatColorsMap() {
    static const std::unordered_map<std::string, gdx::Color> kColors{
        {"System", gdx::Color::WHITE},
        {"Server", gdx::Color::LIGHT_GRAY},
    };
    return kColors;
}

/** Approximate Popup InnerTable tone - for nation-name contrast checks. */
gdx::Color chatPanelBackground() {
    return gdx::Color::DARK_GRAY;
}

bool isTooCloseToWhite(const gdx::Color& color) {
    return color.r > 0.82f && color.g > 0.82f && color.b > 0.82f;
}

/**
 * Computes Java/Kotlin UTF-16 `String.hashCode()` for deterministic cross-platform
 * fallback hue selection matching upstream `name.hashCode()`.
 */
std::int32_t kotlinStringHashCode(const std::string& utf8) {
    std::uint32_t h = 0u;
    std::size_t pos = 0;
    while (pos < utf8.size()) {
        const unsigned char b0 = static_cast<unsigned char>(utf8[pos]);
        char32_t cp = 0;
        if (b0 < 0x80u) {
            cp = b0;
            ++pos;
        } else if ((b0 & 0xE0u) == 0xC0u && pos + 1 < utf8.size()) {
            cp = (static_cast<char32_t>(b0 & 0x1Fu) << 6) |
                 static_cast<char32_t>(static_cast<unsigned char>(utf8[pos + 1]) & 0x3Fu);
            pos += 2;
        } else if ((b0 & 0xF0u) == 0xE0u && pos + 2 < utf8.size()) {
            cp = (static_cast<char32_t>(b0 & 0x0Fu) << 12) |
                 (static_cast<char32_t>(static_cast<unsigned char>(utf8[pos + 1]) & 0x3Fu) << 6) |
                 static_cast<char32_t>(static_cast<unsigned char>(utf8[pos + 2]) & 0x3Fu);
            pos += 3;
        } else if ((b0 & 0xF8u) == 0xF0u && pos + 3 < utf8.size()) {
            cp = (static_cast<char32_t>(b0 & 0x07u) << 18) |
                 (static_cast<char32_t>(static_cast<unsigned char>(utf8[pos + 1]) & 0x3Fu) << 12) |
                 (static_cast<char32_t>(static_cast<unsigned char>(utf8[pos + 2]) & 0x3Fu) << 6) |
                 static_cast<char32_t>(static_cast<unsigned char>(utf8[pos + 3]) & 0x3Fu);
            pos += 4;
        } else {
            cp = b0;
            ++pos;
        }

        if (cp <= 0xFFFFu) {
            h = h * 31u + static_cast<std::uint32_t>(cp);
        } else {
            const std::uint32_t adjusted = static_cast<std::uint32_t>(cp - 0x10000u);
            const std::uint32_t highSurrogate = 0xD800u + (adjusted >> 10);
            const std::uint32_t lowSurrogate = 0xDC00u + (adjusted & 0x3FFu);
            h = h * 31u + highSurrogate;
            h = h * 31u + lowSurrogate;
        }
    }
    return static_cast<std::int32_t>(h);
}

gdx::Color fallbackColorForName(const std::string& name) {
    const int hue = ((kotlinStringHashCode(name) % 360) + 360) % 360;
    gdx::Color result;
    result.fromHsv(static_cast<float>(hue), 0.70f, 0.95f);
    return result;
}

/**
 * Readable nation color on the dark chat panel.
 * Prefer outer, then inner; skip near-white (body is white); else a stable hash hue.
 */
gdx::Color pickNationNameColor(const models::ruleset::nation::Nation* nation,
                               const std::string& senderName) {
    std::vector<gdx::Color> candidates;
    if (nation != nullptr) {
        candidates.push_back(nation->getOuterColor());
        candidates.push_back(nation->getInnerColor());
    }

    const gdx::Color panelBg = chatPanelBackground();
    for (const gdx::Color& color : candidates) {
        if (isTooCloseToWhite(color)) {
            continue;
        }
        if (components::extensions::getContrastRatio(panelBg, color) < kNameMinContrast) {
            continue;
        }
        gdx::Color brightened = components::extensions::brighten(color, kNameLighten);
        brightened.a = 1.0f;
        return brightened;
    }

    for (const gdx::Color& color : candidates) {
        if (isTooCloseToWhite(color)) {
            continue;
        }
        gdx::Color coerced = components::extensions::coerceLightnessAtLeast(color, kNameMinLightness);
        coerced.a = 1.0f;
        return coerced;
    }

    return fallbackColorForName(senderName);
}

const models::ruleset::nation::Nation* resolveNation(const logic::GameInfo& gameInfo,
                                                     const std::string& senderCivName) {
    if (const auto* civ = gameInfo.getCivilizationOrNull(senderCivName)) {
        if (const auto* civNation = civ->getNationOrNull()) {
            return civNation;
        }
    }
    return gameInfo.ruleset.nations.getPtr(senderCivName);
}

gdx::Label::LabelStyle resolveBaseLabelStyle() {
    gdx::Label::LabelStyle style = basescreen::BaseScreen::defaultLabelStyle;
    if (!style.font && basescreen::BaseScreen::skin && basescreen::BaseScreen::skin->defaultFont) {
        style.font = basescreen::BaseScreen::skin->defaultFont;
    }
    return style;
}

std::mutex& chatPopupHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

ChatPopup::RuntimeHooks& chatPopupHooksSlot() {
    static ChatPopup::RuntimeHooks hooks;
    return hooks;
}

gdx::Stage& fallbackChatStage() {
    static gdx::Stage stage;
    return stage;
}

const logic::GameInfo& fallbackGameInfo() {
    static const logic::GameInfo info;
    return info;
}

} // namespace

// ============================================================================
// Top-level message line builder
// ============================================================================

std::shared_ptr<gdx::Table> createChatMessageLine(
    const logic::GameInfo& gameInfo,
    const std::string& senderCivName,
    const std::string& message,
    const std::optional<std::string>& suffix) {
    auto row = std::make_shared<gdx::Table>();

    const auto& specialColors = civChatColorsMap();
    const auto colorIt = specialColors.find(senderCivName);
    if (colorIt != specialColors.end()) {
        std::string labelText = models::translations::tr(senderCivName);
        if (suffix.has_value()) {
            labelText += " [";
            labelText += models::translations::tr(*suffix);
            labelText += "]";
        }
        labelText += ": ";
        labelText += models::translations::tr(message);

        auto line = std::make_shared<gdx::Label>(std::move(labelText), resolveBaseLabelStyle());
        line->setWrap(true);
        line->setAlignment(gdx::Align::left);
        line->setColor(colorIt->second);
        row->add(line).growX().left();
        return row;
    }

    const gdx::Color nameColor =
        pickNationNameColor(resolveNation(gameInfo, senderCivName), senderCivName);
    const std::string suffixPart =
        suffix.has_value() ? (std::string(" ({") + *suffix + "})") : std::string();
    const std::string nameMarkup = std::string("#") + nameColor.toHexString(false);
    const std::string markupText =
        std::string("\xC2\xAB") + nameMarkup + "\xC2\xBB{" + senderCivName + "}" +
        suffixPart + ":\xC2\xABWHITE\xC2\xBB " + message;

    auto line = std::make_shared<components::widgets::ColorMarkupLabel>(
        markupText, Constants::defaultFontSize, gdx::Color::WHITE);
    line->setWrap(true);
    line->setAlignment(gdx::Align::left);
    row->add(line).growX().left();
    return row;
}

// ============================================================================
// ChatPopup::EnterKeyListener
// ============================================================================

class ChatPopup::EnterKeyListener final : public gdx::InputListener {
public:
    explicit EnterKeyListener(ChatPopup* owner) : owner_(owner) {}

    bool keyDown(gdx::InputEvent& /*event*/, int keycode) override {
        if (keycode == gdx::Input::Keys::ENTER || keycode == gdx::Input::Keys::NUMPAD_ENTER) {
            if (owner_ != nullptr) {
                owner_->sendMessage();
            }
        }
        return true;
    }

private:
    ChatPopup* owner_ = nullptr;
};

// ============================================================================
// ChatPopup
// ============================================================================

void ChatPopup::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(chatPopupHooksMutex());
    chatPopupHooksSlot() = std::move(hooks);
}

ChatPopup::RuntimeHooks ChatPopup::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(chatPopupHooksMutex());
    return chatPopupHooksSlot();
}

void ChatPopup::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(chatPopupHooksMutex());
    chatPopupHooksSlot() = RuntimeHooks{};
}

gdx::Stage& ChatPopup::resolveWorldScreenStage(WorldScreen& worldScreenRef) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getWorldScreenStage) {
        if (gdx::Stage* st = hooks.getWorldScreenStage(worldScreenRef)) {
            return *st;
        }
    }
    if (UncivGame::isCurrentInitialized()) {
        if (auto screen = UncivGame::current().getScreen()) {
            const auto gameHooks = UncivGame::getRuntimeHooks();
            if (gameHooks.getScreenStage) {
                if (gdx::Stage* st = gameHooks.getScreenStage(*screen)) {
                    return *st;
                }
            }
            if (auto stPtr = screen->getStagePtr()) {
                return *stPtr;
            }
        }
    }
    return fallbackChatStage();
}

std::shared_ptr<logic::GameInfo> ChatPopup::resolveGameInfo() const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getWorldScreenGameInfo) {
        if (auto info = hooks.getWorldScreenGameInfo(worldScreen_)) {
            return info;
        }
    }
    const auto gameHooks = UncivGame::getRuntimeHooks();
    if (gameHooks.getWorldScreenGameInfo) {
        if (auto info = gameHooks.getWorldScreenGameInfo(worldScreen_)) {
            return info;
        }
    }
    return UncivGame::getGameInfoOrNull();
}

ChatPopup::ChatPopup(logic::multiplayer::chat::Chat& chatRef, WorldScreen& worldScreenRef)
    : popups::Popup(resolveWorldScreenStage(worldScreenRef), Scrollability::None),
      chat(chatRef),
      worldScreen_(worldScreenRef),
      chatTable_(std::make_shared<gdx::Table>()),
      scrollPane_(std::make_shared<gdx::ScrollPane>(chatTable_)),
      messageField_(std::make_shared<components::widgets::UncivTextField>("Type something...")),
      aliveFlag_(std::make_shared<bool>(true)) {
    // Register immediately using a non-owning aliasing bridge pointer (matching Kotlin
    // `init { ChatStore.chatPopup = this }`). Using a non-owning alias avoids re-entrant
    // destruction inside `ChatStore`'s mutex while `~ChatPopup()` clears the slot before exit.
    logic::multiplayer::chat::ChatStore::setChatPopup(
        std::shared_ptr<logic::multiplayer::chat::ChatPopupBridge>(
            std::shared_ptr<void>{}, this));

    chatTable_->defaults().growX().pad(5.0f).left();

    /**
     * Layout:
     * |  ChatHeader | CloseButton |
     * |  ChatTable (colSpan = 2)  |
     * | MessageField | SendButton |
     */
    auto chatHeader = std::make_shared<gdx::Table>();
    auto chatLabel =
        components::extensions::toLabel("Chat", gdx::Color::WHITE, 30, gdx::Align::center);
    auto chatIcon = images::ImageGetter::getImage("OtherIcons/Chat");

    const float labelHeight = chatLabel->getHeight();
    chatHeader->add(chatIcon)
        .size(labelHeight * 1.6f)
        .padRight(labelHeight / 3.0f)
        .padBottom(labelHeight / 4.0f);
    chatHeader->add(chatLabel).expandX();

    add(chatHeader).left().pad(5.0f).expandX();

    components::widgets::ImageButton::ImageButtonStyle closeStyle;
    if (auto closeImage = images::ImageGetter::getImage("OtherIcons/Close")) {
        closeStyle.imageUp = closeImage->getDrawable();
    }
    auto closeButton = std::make_shared<components::widgets::ImageButton>(std::move(closeStyle));
    components::input::onClick(*closeButton, [this]() {
        logic::multiplayer::chat::ChatStore::setChatPopup(nullptr);
        close();
    });
    add(closeButton).size(labelHeight * 1.3f).right().row();

    scrollPane_->setFadeScrollBars(false);
    scrollPane_->setScrollingDisabled(true, false);
    add(scrollPane_)
        .colspan(2)
        .size(0.5f * stageToShowOn.getWidth(), 0.5f * stageToShowOn.getHeight())
        .expand()
        .fill()
        .row();

    add(messageField_).expandX().fillX();
    auto sendButton = std::make_shared<gdx::Button>(basescreen::BaseScreen::defaultButtonStyle);
    sendButton->add(images::ImageGetter::getImage("OtherIcons/Send"));
    add(sendButton)
        .size(messageField_->getHeight() * 1.2f, messageField_->getHeight())
        .padLeft(1.0f)
        .row();

    populateChat();

    components::input::onClick(*sendButton, [this]() { sendMessage(); });

    messageField_->addListener(std::make_shared<EnterKeyListener>(this));
}

ChatPopup::~ChatPopup() {
    if (aliveFlag_) {
        *aliveFlag_ = false;
    }
    if (logic::multiplayer::chat::ChatStore::chatPopup().get() ==
        static_cast<logic::multiplayer::chat::ChatPopupBridge*>(this)) {
        logic::multiplayer::chat::ChatStore::setChatPopup(nullptr);
    }
}

std::shared_ptr<ChatPopup> ChatPopup::create(
    logic::multiplayer::chat::Chat& chatRef,
    WorldScreen& worldScreenRef) {
    return std::make_shared<ChatPopup>(chatRef, worldScreenRef);
}

void ChatPopup::close() {
    auto selfGuard = weak_from_this().lock();
    if (logic::multiplayer::chat::ChatStore::chatPopup().get() ==
        static_cast<logic::multiplayer::chat::ChatPopupBridge*>(this)) {
        logic::multiplayer::chat::ChatStore::setChatPopup(nullptr);
    }
    popups::Popup::close();
}

void ChatPopup::sendMessage() {
    const std::string message = gdx::str::trim(messageField_->getText());

    const std::string userId = UncivGame::isCurrentInitialized()
                                   ? UncivGame::current().settings.multiplayer.getUserId()
                                   : std::string();

    std::string civName = "Unknown";
    if (const auto gameInfo = resolveGameInfo()) {
        const auto* currentPlayerCiv = gameInfo->currentPlayerCiv;
        if (currentPlayerCiv != nullptr && currentPlayerCiv->playerId == userId) {
            civName = currentPlayerCiv->civID;
        } else {
            // what do I do if someone is a spectator?
            for (const auto& civ : gameInfo->civilizations) {
                if (civ != nullptr && civ->playerId == userId) {
                    civName = civ->civID;
                    break;
                }
            }
        }
    }

    if (!message.empty()) {
        chat.requestMessageSend(civName, message);
        messageField_->setText("");
    }
}

void ChatPopup::addMessage(const std::string& senderCivName,
                           const std::string& message,
                           const std::optional<std::string>& suffix,
                           bool scroll) {
    const auto gameInfo = resolveGameInfo();
    const logic::GameInfo& infoRef = gameInfo ? *gameInfo : fallbackGameInfo();
    chatTable_->add(createChatMessageLine(infoRef, senderCivName, message, suffix))
        .growX()
        .left()
        .row();
    if (scroll) {
        scrollToBottom();
    }
}

void ChatPopup::populateChat() {
    chatTable_->clearChildren();
    chat.forEachMessage([this](const std::string& civName, const std::string& message) {
        addMessage(civName, message);
    });
    const std::shared_ptr<bool> alive = aliveFlag_;
    logic::multiplayer::chat::ChatStore::pollGlobalMessages(
        [this, alive](const std::string& civName, const std::string& message) {
            if (!alive || !*alive) {
                return;
            }
            addMessage(civName, message, std::string("one time"));
        });
    scrollToBottom();
}

void ChatPopup::scrollToBottom() {
    chatTable_->invalidate();
    scrollPane_->layout();
    scrollPane_->setScrollY(0.0f);
    scrollPane_->setScrollY(scrollPane_->getMaxY());
}

} // namespace unciv::ui::screens::worldscreen::chat
