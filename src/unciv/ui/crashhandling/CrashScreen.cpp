#include "unciv/ui/crashhandling/CrashScreen.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/Versioning.hpp"
#include "unciv/logic/files/UncivFiles.hpp"
#include "unciv/models/metadata/GameParameters.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/models/skins/SkinStrings.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/screenreader/ScreenReaderController.hpp"
#include "unciv/utils/Concurrency.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <limits>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <typeinfo>
#include <utility>
#include <vector>

namespace unciv::ui::crashhandling {

namespace {

std::mutex& crashScreenHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

CrashScreen::RuntimeHooks& crashScreenHooksSlot() {
    static CrashScreen::RuntimeHooks hooks;
    return hooks;
}

// Mirrors Kotlin `ApplicationType.toString()` (enum constant name in LibGDX).
std::string applicationTypeToString(gdx::ApplicationType type) {
    switch (type) {
        case gdx::ApplicationType::Desktop:
            return "Desktop";
        case gdx::ApplicationType::Android:
            return "Android";
        case gdx::ApplicationType::iOS:
            return "iOS";
        case gdx::ApplicationType::WebGL:
            return "WebGL";
        case gdx::ApplicationType::HeadlessDesktop:
            return "HeadlessDesktop";
    }
    return "Desktop";
}

// Formats a list/set of strings in Java/Kotlin `Collection.toString()` format: `[a, b, c]`.
std::string formatCollectionToString(const std::vector<std::string>& items) {
    return gdx::str::join(items, ", ", "[", "]");
}

// Appends nested std::exception chain recursively (mirrors Java Throwable.printStackTrace()).
void appendExceptionChain(std::ostringstream& oss, const std::exception& ex, int depth) {
    if (depth > 0) {
        oss << "\nCaused by: ";
    }
    oss << typeid(ex).name() << ": " << (ex.what() ? ex.what() : "");
    if (depth >= 16) {
        return;
    }
    try {
        std::rethrow_if_nested(ex);
    } catch (const std::exception& nested) {
        appendExceptionChain(oss, nested, depth + 1);
    } catch (...) {
        oss << "\nCaused by: <non-std::exception throwable>";
    }
}

std::string formatCaughtExceptionSummary(const std::exception& ex) {
    std::string out = typeid(ex).name();
    if (ex.what() != nullptr && ex.what()[0] != '\0') {
        out += ": ";
        out += ex.what();
    }
    return out;
}

// Mirrors Kotlin stdlib `String.prependIndent(indent)`:
// - Each non-empty line is prefixed with `indent`.
// - Empty lines: if the whole input is empty, returns `indent`; otherwise blank lines
//   shorter than `indent` become `indent` while longer blank lines stay unchanged.
// Then `.removePrefix(indent)` strips the leading indent from the first line only so
// multi-line substitutions align inside a `trimIndent()` template.
std::string prependIndent(std::string_view text, std::string_view indent) {
    const std::vector<std::string> lines = gdx::str::lines(text);
    std::string result;
    result.reserve(text.size() + lines.size() * indent.size());
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (i > 0) {
            result.push_back('\n');
        }
        const std::string& line = lines[i];
        if (gdx::str::isBlank(line)) {
            if (line.size() < indent.size()) {
                result.append(indent);
            } else {
                result.append(line);
            }
        } else {
            result.append(indent);
            result.append(line);
        }
    }
    return result;
}

std::string prependIndentToOnlyNewLines(std::string_view text, std::string_view indent) {
    return gdx::str::removePrefix(prependIndent(text, indent), indent);
}

// Mirrors Kotlin stdlib `String.trimIndent()`.
std::string trimIndent(std::string_view text) {
    std::vector<std::string> lines = gdx::str::lines(text);

    // Drop leading and trailing blank lines if present (matching Kotlin trimIndent).
    if (!lines.empty() && gdx::str::isBlank(lines.front())) {
        lines.erase(lines.begin());
    }
    if (!lines.empty() && gdx::str::isBlank(lines.back())) {
        lines.pop_back();
    }

    std::size_t minIndent = std::numeric_limits<std::size_t>::max();
    for (const std::string& line : lines) {
        if (gdx::str::isBlank(line)) {
            continue;
        }
        std::size_t idx = 0;
        while (idx < line.size() && std::isspace(static_cast<unsigned char>(line[idx]))) {
            ++idx;
        }
        minIndent = std::min(minIndent, idx);
    }
    if (minIndent == std::numeric_limits<std::size_t>::max()) {
        minIndent = 0;
    }

    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (i > 0) {
            out.push_back('\n');
        }
        const std::string& line = lines[i];
        if (line.size() >= minIndent) {
            out.append(line, minIndent, std::string::npos);
        } else if (!gdx::str::isBlank(line)) {
            out.append(line);
        }
    }
    return out;
}

// Lightweight AutoScrollPane equivalent: grabs scroll focus on mouse enter and restores on exit.
class CrashScrollPane : public gdx::ScrollPane {
public:
    explicit CrashScrollPane(std::shared_ptr<gdx::Actor> actor)
        : gdx::ScrollPane(std::move(actor)) {
        addListener(std::make_shared<MouseOverListener>(this));
    }

private:
    class MouseOverListener : public gdx::ClickListener {
    public:
        explicit MouseOverListener(CrashScrollPane* owner) : owner_(owner) {}

        void enter(gdx::InputEvent&, float, float, int, gdx::Actor* fromActor) override {
            if (!owner_) return;
            gdx::Stage* st = owner_->getStage();
            if (!st) return;
            if (isDescendant(fromActor, owner_)) return;
            owner_->savedFocus_ = st->getScrollFocus();
            st->setScrollFocus(owner_);
        }

        void exit(gdx::InputEvent&, float, float, int, gdx::Actor* toActor) override {
            if (!owner_) return;
            gdx::Stage* st = owner_->getStage();
            if (!st) return;
            if (isDescendant(toActor, owner_)) return;
            if (st->getScrollFocus() == owner_) {
                st->setScrollFocus(owner_->savedFocus_);
            }
            owner_->savedFocus_ = nullptr;
        }

    private:
        static bool isDescendant(gdx::Actor* candidate, const gdx::Actor* ancestor) {
            for (gdx::Actor* cur = candidate; cur != nullptr; cur = cur->getParent()) {
                if (cur == ancestor) return true;
            }
            return false;
        }

        CrashScrollPane* owner_ = nullptr;
    };

    gdx::Actor* savedFocus_ = nullptr;
};

// Mirrors Fonts.ORIGINAL_FONT_SIZE / GameSettings::kOriginalFontSize.
constexpr float kOriginalFontSize = models::metadata::GameSettings::kOriginalFontSize;
// Mirrors default ToastPopup display duration (2000 ms = 2.0 s).
constexpr float kDefaultToastDurationSeconds = 2.0f;

} // namespace

// ============================================================================
// CrashScreen construction / destruction
// ============================================================================

CrashScreen::CrashScreen(std::exception_ptr ex)
    : screens::basescreen::BaseScreen(
          screens::basescreen::BaseScreen::ConstructionOptions{
              /*isGameStartScreen=*/false, /*isCrashScreen=*/true}),
      exception(std::move(ex)) {
    initialize();
}

CrashScreen::CrashScreen(const std::exception& ex)
    : screens::basescreen::BaseScreen(
          screens::basescreen::BaseScreen::ConstructionOptions{
              /*isGameStartScreen=*/false, /*isCrashScreen=*/true}),
      exception(std::make_exception_ptr(std::runtime_error(
          formatCaughtExceptionSummary(ex)))) {
    initialize();
}

CrashScreen::CrashScreen(const std::string& message)
    : screens::basescreen::BaseScreen(
          screens::basescreen::BaseScreen::ConstructionOptions{
              /*isGameStartScreen=*/false, /*isCrashScreen=*/true}),
      exception(std::make_exception_ptr(std::runtime_error(message))) {
    initialize();
}

CrashScreen::~CrashScreen() {
    if (!disposed_) {
        dispose();
    }
}

void CrashScreen::initialize() {
    const RuntimeHooks hooks = getRuntimeHooks();

    // Initialize Skin (mirroring BaseScreen.skin).
    if (hooks.getSkin) {
        skin_ = hooks.getSkin();
    }
    if (!skin_) {
        skin_ = std::make_shared<gdx::Skin>();
        skin_->defaultFont = std::make_shared<gdx::BitmapFont>(kOriginalFontSize);
    }

    // BaseScreen's constructor already built the UncivStage with ExtendViewport matching
    // BaseScreen's virtual height calculation; only create a fallback stage if missing.
    if (!stage) {
        float virtualHeight = 600.0f;
        if (UncivGame::isCurrentInitialized()) {
            virtualHeight = models::metadata::GameSettings::screenSizeGetHeight(
                UncivGame::current().settings.screenSize);
        }
        if (virtualHeight <= 0.0f) {
            virtualHeight = 600.0f;
        }

        auto viewport = std::make_shared<gdx::ExtendViewport>(virtualHeight, virtualHeight);
        if (gdx::Gdx::isInitialized()) {
            const int screenW = std::max(1, gdx::Gdx::graphics().getWidth());
            const int screenH = std::max(1, gdx::Gdx::graphics().getHeight());
            viewport->update(screenW, screenH, true);
        }
        stage = std::make_shared<screens::basescreen::UncivStage>(std::move(viewport));
    }

    // Resolve last screen type before any new screen state replaces it.
    lastScreenType_ = resolveLastScreenType();

    // Build displayed report (deliberately excluding save mods / save game to avoid OOM).
    displayedText = formatReport(stringifyThrowable(exception));

    // Mirrors `System.gc()` in CrashScreen.init - optional host memory-reclaim hook.
    if (hooks.onBeforeLayout) {
        try {
            hooks.onBeforeLayout();
        } catch (...) {
            // Never let a cleanup hook prevent rendering the crash screen.
        }
    }

    layoutTable_ = makeLayoutTable();
    stage->addActor(layoutTable_);
}

// ============================================================================
// Report construction & lazy fullText
// ============================================================================

std::string CrashScreen::stringifyThrowable(std::exception_ptr ex) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.formatThrowable) {
        try {
            return hooks.formatThrowable(ex);
        } catch (...) {
            // Fall back to standard formatting below.
        }
    }

    if (!ex) {
        return "null\n";
    }
    std::ostringstream oss;
    try {
        std::rethrow_exception(ex);
    } catch (const std::exception& e) {
        appendExceptionChain(oss, e, 0);
        oss << '\n';
    } catch (...) {
        oss << "Unknown non-std::exception throwable\n";
    }
    return oss.str();
}

std::string CrashScreen::stringifyThrowable(const std::exception& ex) {
    std::ostringstream oss;
    appendExceptionChain(oss, ex, 0);
    oss << '\n';
    return oss.str();
}

std::string CrashScreen::resolveLastScreenType() const {
    try {
        const RuntimeHooks hooks = getRuntimeHooks();
        if (hooks.getLastScreenType) {
            return hooks.getLastScreenType();
        }
        if (!UncivGame::isCurrentInitialized()) {
            throw std::logic_error("UncivGame::Current is not initialized");
        }
        const auto activeScreen = UncivGame::current().getScreen();
        if (!activeScreen) {
            throw std::logic_error("UncivGame::Current.screen is null");
        }
        const auto gameHooks = UncivGame::getRuntimeHooks();
        if (gameHooks.describeBaseScreen) {
            return gameHooks.describeBaseScreen(*activeScreen);
        }
        if (gameHooks.baseScreenToGdxScreen) {
            if (const auto gdxScreen = gameHooks.baseScreenToGdxScreen(activeScreen)) {
                const gdx::Screen& ref = *gdxScreen;
                return typeid(ref).name();
            }
        }
        if (gameHooks.getScreenTypeIndex) {
            return gameHooks.getScreenTypeIndex(*activeScreen).name();
        }
        return "unciv::ui::screens::basescreen::BaseScreen";
    } catch (const std::exception& e) {
        return "Could not get screen type: " + formatCaughtExceptionSummary(e);
    } catch (...) {
        return "Could not get screen type: unknown error";
    }
}

std::string CrashScreen::applicationTypeName(gdx::ApplicationType type) {
    return applicationTypeToString(type);
}

const std::string& CrashScreen::fullText() const {
    std::lock_guard<std::mutex> lock(fullTextMutex_);
    if (!fullText_.has_value()) {
        fullText_ = displayedText + tryGetSaveMods() + tryGetSaveGame();
    }
    return *fullText_;
}

std::string CrashScreen::tryGetSaveGame() const {
    const std::shared_ptr<logic::GameInfo> gameInfo = UncivGame::getGameInfoOrNull();
    if (!gameInfo) {
        return "";
    }
    std::string serialized;
    try {
        serialized = logic::files::UncivFiles::gameInfoToString(*gameInfo, true);
    } catch (const std::exception& e) {
        serialized = "No save data: " + formatCaughtExceptionSummary(e);
    } catch (...) {
        serialized = "No save data: unknown error";
    }
    return "\n**Save Data:**\n<details><summary>Show Saved Game</summary>\n\n```\n" +
           serialized + "\n```\n</details>\n";
}

std::string CrashScreen::tryGetSaveMods() const {
    std::string sb;
    sb.reserve(160); // capacity: mirrors StringBuilder(160)
    const std::shared_ptr<logic::GameInfo> gameInfo = UncivGame::getGameInfoOrNull();
    if (gameInfo != nullptr) {
        sb.append("\n**Save Mods:**\n```\n");
        try {
            const gdx::OrderedSet<std::string> mods =
                gameInfo->gameParameters.getModsAndBaseRuleset();
            sb.append(formatCollectionToString(mods.toVector()));
        } catch (const std::exception& e) {
            sb.append("No mod data: ");
            sb.append(formatCaughtExceptionSummary(e));
        } catch (...) {
            sb.append("No mod data: unknown error");
        }
        sb.append("\n```\n");
    }

    if (!UncivGame::isCurrentInitialized()) {
        return sb;
    }
    const gdx::OrderedSet<std::string>& visualMods = UncivGame::current().settings.visualMods;
    if (visualMods.empty()) {
        return sb;
    }
    sb.append("**Permanent audiovisual Mods**:\n```\n");
    sb.append(formatCollectionToString(visualMods.toVector()));
    sb.append("\n```\n");
    return sb;
}

std::string CrashScreen::formatReport(std::string_view message) const {
    const std::string indent(4, ' ');
    const std::string baseIndent = indent + indent + indent; // 12 spaces, matching template indent
    const std::string subIndent = baseIndent + indent;       // 16 spaces, one level deeper

    const std::string platformStr = applicationTypeToString(gdx::Gdx::app().getType());
    const std::string versionStr = UncivGame::version().toNiceString();
    const std::string rulesetsStr =
        formatCollectionToString(models::ruleset::RulesetCache::instance().keys());
    const bool aStarEnabled =
        UncivGame::isCurrentInitialized() ? UncivGame::current().settings.useAStarPathfinding : false;
    const std::string systemInfoStr = utils::Log::getSystemInfo();

    std::string raw;
    raw.reserve(512 + message.size() + systemInfoStr.size());
    raw.append("\n");
    raw.append(baseIndent).append("**Platform:** ")
       .append(prependIndentToOnlyNewLines(platformStr, subIndent)).append("\n");
    raw.append(baseIndent).append("**Version:** ")
       .append(prependIndentToOnlyNewLines(versionStr, subIndent)).append("\n");
    raw.append(baseIndent).append("**Rulesets:** ")
       .append(prependIndentToOnlyNewLines(rulesetsStr, subIndent)).append("\n");
    raw.append(baseIndent).append("**Last Screen:** `").append(lastScreenType_).append("`\n");
    raw.append(baseIndent).append("**A-star pathing enabled:** ")
       .append(aStarEnabled ? "true" : "false").append("\n");
    raw.append("\n");
    raw.append(baseIndent).append("--------------------------------\n");
    raw.append("\n");
    raw.append(baseIndent).append(prependIndentToOnlyNewLines(systemInfoStr, baseIndent)).append("\n");
    raw.append("\n");
    raw.append(baseIndent).append("--------------------------------\n");
    raw.append("\n\n");
    raw.append(baseIndent).append("**Message:**\n");
    raw.append(baseIndent).append("```\n");
    raw.append(baseIndent).append(prependIndentToOnlyNewLines(message, baseIndent)).append("\n");
    raw.append(baseIndent).append("```\n");
    raw.append(baseIndent);

    return trimIndent(raw);
}

// ============================================================================
// UI construction mirroring CrashScreen.kt
// ============================================================================

std::shared_ptr<gdx::Table> CrashScreen::makeLayoutTable() {
    auto layoutTable = std::make_shared<gdx::Table>();
    layoutTable->setWidth(stage->getWidth());
    layoutTable->setHeight(stage->getHeight());

    layoutTable->add(makeTitleLabel())
        .padBottom(15.0f)
        .width(stage->getWidth())
        .row();
    layoutTable->add(makeErrorScroll())
        .maxWidth(stage->getWidth() * 0.7f)
        .maxHeight(stage->getHeight() * 0.5f)
        .minHeight(stage->getHeight() * 0.2f)
        .row();
    layoutTable->add(makeInstructionLabel())
        .padTop(15.0f)
        .width(stage->getWidth())
        .row();
    layoutTable->add(makeActionButtonsTable())
        .padTop(10.0f);

    return layoutTable;
}

std::shared_ptr<gdx::Label> CrashScreen::makeTitleLabel() const {
    auto label = createLabel(
        "An unrecoverable error has occurred in Unciv:",
        Constants::headingFontSize,
        gdx::Color::WHITE,
        gdx::Align::center,
        false);
    label->setWrap(true);
    label->setAlignment(gdx::Align::center);
    return label;
}

std::shared_ptr<gdx::Actor> CrashScreen::makeErrorScroll() {
    gdx::Label::LabelStyle labelStyle;
    labelStyle.font = skin_ && skin_->defaultFont
                          ? skin_->defaultFont
                          : std::make_shared<gdx::BitmapFont>(kOriginalFontSize);
    labelStyle.fontColor = gdx::Color::WHITE;

    errorLabel_ = std::make_shared<gdx::Label>(displayedText, std::move(labelStyle));
    // Mirrors `errorLabel.setFontSize(15)` -> `setFontScale(15 / Fonts.ORIGINAL_FONT_SIZE)`.
    errorLabel_->setFontScale(15.0f / kOriginalFontSize);

    auto errorTable = std::make_shared<gdx::Table>();
    errorTable->add(errorLabel_).pad(10.0f);

    errorScrollPane_ = std::make_shared<CrashScrollPane>(errorTable);
    return addBorder(errorScrollPane_, 4.0f, gdx::Color::DARK_GRAY, false);
}

std::shared_ptr<gdx::Label> CrashScreen::makeInstructionLabel() const {
    auto label = createLabel(
        "{If this keeps happening, you can try disabling mods.}\n"
        "{You can also report this on the issue tracker.}",
        Constants::defaultFontSize,
        gdx::Color::WHITE,
        gdx::Align::center,
        false);
    label->setWrap(true);
    label->setAlignment(gdx::Align::center);
    return label;
}

std::shared_ptr<gdx::Table> CrashScreen::makeActionButtonsTable() {
    copyButton_ = createIconTextButton("Copy", nullptr, Constants::headingFontSize);
    attachOnClick(copyButton_, [this]() { copyReportToClipboard(); });

    std::shared_ptr<gdx::Actor> linkIcon;
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getImage) {
        try {
            linkIcon = hooks.getImage("OtherIcons/Link");
        } catch (...) {
            linkIcon.reset();
        }
    }
    reportButton_ = createIconTextButton(
        "Open Issue Tracker", std::move(linkIcon), Constants::headingFontSize);
    attachOnClick(reportButton_, [this]() { openIssueTracker(); });

    closeButton_ = createIconTextButton("Close Unciv", nullptr, Constants::headingFontSize);
    attachOnClick(closeButton_, [this]() { closeUnciv(); });

    auto buttonsTable = std::make_shared<gdx::Table>();
    buttonsTable->add(copyButton_).pad(10.0f);
    gdx::Cell& reportCell = buttonsTable->add(reportButton_).pad(10.0f);
    if (isCrampedPortrait()) {
        reportCell.row();
        buttonsTable->add();
    }
    buttonsTable->add(closeButton_).pad(10.0f);

    return buttonsTable;
}

// ============================================================================
// Action handlers
// ============================================================================

void CrashScreen::copyReportToClipboard() {
    utils::Concurrency::run([this]() {
        try {
            // This can take a while since it is serializing the saved game, and it is non-GL related.
            const std::string report = getFullText();
            gdx::Gdx::app().getClipboard().setContents(report);
            copied_ = true;
            utils::Concurrency::runOnGLThread([this]() {
                showToast("Error report copied.");
            });
        } catch (const std::exception& ex) {
            utils::Log::debug("Could not copy to clipboard", ex);
            utils::Concurrency::runOnGLThread([this]() {
                showToast("Could not copy to clipboard!");
            });
        } catch (...) {
            utils::Log::debug("Could not copy to clipboard", std::current_exception());
            utils::Concurrency::runOnGLThread([this]() {
                showToast("Could not copy to clipboard!");
            });
        }
    });
}

void CrashScreen::openIssueTracker() {
    if (copied_) {
        gdx::Gdx::net().openURI(std::string(Constants::uncivRepoURL) + "issues");
    } else {
        showToast("Please copy the error report first.");
    }
}

void CrashScreen::closeUnciv() {
    gdx::Gdx::app().exit();
}

// ============================================================================
// Toast & widget helpers
// ============================================================================

void CrashScreen::showToast(const std::string& message) {
    if (disposed_) {
        return;
    }
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.showToast) {
        hooks.showToast(message, *this);
        return;
    }
    if (!stage) {
        return;
    }

    // Fallback Scene2D toast matching ToastPopup layout at top of stage.
    auto toastTable = std::make_shared<gdx::Table>();
    toastTable->setName("ToastPopup");
    toastTable->setBackground(
        std::make_shared<gdx::ColorDrawable>(gdx::Color(0.1f, 0.1f, 0.15f, 0.9f)));
    toastTable->pad(12.0f);

    auto toastLabel = createLabel(
        message, Constants::defaultFontSize, gdx::Color::WHITE, gdx::Align::center, false);
    toastLabel->setWrap(true);
    toastLabel->setAlignment(gdx::Align::center);
    toastTable->add(toastLabel).width(stage->getWidth() * 0.5f);
    toastTable->pack();
    toastTable->setPosition(
        (stage->getWidth() - toastTable->getWidth()) * 0.5f,
        stage->getHeight() - (toastTable->getHeight() + 20.0f));
    toastTable->addAction(gdx::Actions::sequence({
        gdx::Actions::delay(kDefaultToastDurationSeconds),
        gdx::Actions::removeActor()
    }));
    stage->addActor(std::move(toastTable));
}

std::shared_ptr<gdx::Label> CrashScreen::createLabel(const std::string& text,
                                                     int fontSize,
                                                     const gdx::Color& fontColor,
                                                     int alignment,
                                                     bool hideIcons) const {
    gdx::Label::LabelStyle style;
    style.font = skin_ && skin_->defaultFont
                     ? skin_->defaultFont
                     : std::make_shared<gdx::BitmapFont>(kOriginalFontSize);
    style.fontColor = fontColor;

    std::string translated;
    try {
        translated = models::translations::tr(text, hideIcons);
    } catch (...) {
        translated = text;
    }

    auto label = std::make_shared<gdx::Label>(std::move(translated), std::move(style));
    label->setFontScale(static_cast<float>(fontSize) / kOriginalFontSize);
    label->setAlignment(alignment);
    return label;
}

std::shared_ptr<gdx::Button> CrashScreen::createIconTextButton(
    const std::string& text,
    std::shared_ptr<gdx::Actor> icon,
    int fontSize,
    const gdx::Color& fontColor) const {
    gdx::Button::ButtonStyle buttonStyle;
    if (skin_) {
        buttonStyle.up = skin_->getDrawable("button");
    }
    if (!buttonStyle.up) {
        buttonStyle.up = std::make_shared<gdx::ColorDrawable>(gdx::Color(0.2f, 0.3f, 0.5f, 1.0f));
    }

    auto button = std::make_shared<gdx::Button>(std::move(buttonStyle));
    auto label = createLabel(text, fontSize, fontColor, gdx::Align::left, /*hideIcons=*/true);

    if (icon) {
        const float size = static_cast<float>(fontSize);
        icon->setSize(size, size);
        icon->setOrigin(gdx::Align::center);
        button->add(std::move(icon)).size(size).padRight(size / 3.0f);
    } else {
        button->add().padRight(static_cast<float>(fontSize) / 2.0f);
    }

    button->add(std::move(label));
    button->pad(10.0f);
    button->pack();
    return button;
}

std::shared_ptr<gdx::Table> CrashScreen::addBorder(std::shared_ptr<gdx::Actor> actor,
                                                   float size,
                                                   const gdx::Color& color,
                                                   bool expandCell) const {
    auto table = std::make_shared<gdx::Table>();
    table->pad(size);

    std::shared_ptr<gdx::Drawable> borderBg;
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getBorderDrawable) {
        try {
            borderBg = hooks.getBorderDrawable("General/Border", color);
        } catch (...) {
            borderBg.reset();
        }
    }
    if (!borderBg) {
        try {
            models::skins::SkinStrings skinStrings;
            borderBg = skinStrings.getUiBackground("General/Border", std::nullopt, color);
        } catch (...) {
            borderBg.reset();
        }
    }
    if (!borderBg) {
        borderBg = std::make_shared<gdx::ColorDrawable>(color);
    }
    table->setBackground(std::move(borderBg));

    gdx::Cell& cell = table->add(std::move(actor));
    if (expandCell) {
        cell.expand();
    }
    cell.fill();
    table->pack();
    return table;
}

void CrashScreen::attachOnClick(const std::shared_ptr<gdx::Actor>& actor,
                                std::function<void()> action) const {
    if (!actor) {
        return;
    }
    actor->addListener(std::make_shared<gdx::ClickListener>(
        [fn = std::move(action)]() {
            const RuntimeHooks hooks = getRuntimeHooks();
            if (hooks.playClickSound) {
                try {
                    hooks.playClickSound();
                } catch (...) {
                    // Sound failure on crash screen must not block action execution.
                }
            }
            if (fn) {
                fn();
            }
        }));
}

// ============================================================================
// BaseScreen geometry / gdx::Screen lifecycle
// ============================================================================

bool CrashScreen::isPortrait() const {
    return screens::basescreen::BaseScreen::isPortrait();
}

bool CrashScreen::isCrampedPortrait() const {
    return screens::basescreen::BaseScreen::isCrampedPortrait();
}

void CrashScreen::show() {
    screens::basescreen::BaseScreen::show();
}

void CrashScreen::render(float delta) {
    if (disposed_) {
        return;
    }
    screens::basescreen::BaseScreen::render(delta);
}

void CrashScreen::resize(int width, int height) {
    screens::basescreen::BaseScreen::resize(width, height);
}

void CrashScreen::pause() {
    screens::basescreen::BaseScreen::pause();
}

void CrashScreen::resume() {
    screens::basescreen::BaseScreen::resume();
}

void CrashScreen::hide() {
    screens::basescreen::BaseScreen::hide();
}

void CrashScreen::dispose() {
    if (disposed_) {
        return;
    }
    disposed_ = true;
    screens::basescreen::BaseScreen::dispose();
}

// ============================================================================
// RuntimeHooks registry
// ============================================================================

void CrashScreen::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(crashScreenHooksMutex());
    crashScreenHooksSlot() = std::move(hooks);
}

CrashScreen::RuntimeHooks CrashScreen::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(crashScreenHooksMutex());
    return crashScreenHooksSlot();
}

void CrashScreen::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(crashScreenHooksMutex());
    crashScreenHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::crashhandling
