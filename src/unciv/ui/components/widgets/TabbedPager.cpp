#include "unciv/ui/components/widgets/TabbedPager.hpp"

#include "gdx/Math.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/widgets/UncivTextField.hpp"

#include <algorithm>
#include <cmath>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::ui::components::widgets {

namespace {

std::mutex& tabbedPagerHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

TabbedPager::RuntimeHooks& tabbedPagerHooksSlot() {
    static TabbedPager::RuntimeHooks hooks;
    return hooks;
}

const gdx::Skin& fallbackTabbedPagerSkin() {
    static const gdx::Skin instance;
    return instance;
}

const models::skins::SkinStrings& fallbackTabbedPagerSkinStrings() {
    static const models::skins::SkinStrings instance;
    return instance;
}

constexpr float kOriginalFontSize = 100.0f;

void setButtonEnabledVisual(gdx::Button& button, bool enabled) {
    button.setTouchable(enabled ? gdx::Touchable::enabled : gdx::Touchable::disabled);
    button.setDisabled(!enabled);
}

} // namespace

// --- LinkedScrollPane listeners ---

class TabbedPager::LinkedScrollPane::SyncedScrollListener final : public gdx::InputListener {
public:
    explicit SyncedScrollListener(LinkedScrollPane* pane) : pane_(pane) {}

    bool scrolled(gdx::InputEvent&, float, float, float amountX, float amountY) override {
        if (pane_ == nullptr) return false;
        bool moved = false;
        if (!pane_->isScrollingDisabledX() && amountX != 0.0f) {
            const float nextX =
                gdx::MathUtils::clamp(pane_->getScrollX() + amountX * 40.0f, 0.0f, pane_->getMaxX());
            pane_->setScrollX(nextX);
            moved = true;
        }
        if (!pane_->isScrollingDisabledY() && amountY != 0.0f) {
            const float nextY =
                gdx::MathUtils::clamp(pane_->getScrollY() + amountY * 40.0f, 0.0f, pane_->getMaxY());
            pane_->setScrollY(nextY);
            moved = true;
        }
        pane_->sync(/*updateVisual=*/false);
        return moved;
    }

private:
    LinkedScrollPane* pane_ = nullptr;
};

class TabbedPager::LinkedScrollPane::LinkedCaptureListener final : public gdx::InputListener {
public:
    explicit LinkedCaptureListener(LinkedScrollPane* pane) : pane_(pane) {}

    bool touchDown(gdx::InputEvent&, float x, float y, int pointer, int) override {
        if (pane_ == nullptr) return false;
        dragging_ = true;
        dragPointer_ = pointer;
        lastX_ = x;
        lastY_ = y;
        pane_->sync();
        return false;
    }

    void touchDragged(gdx::InputEvent&, float x, float y, int pointer) override {
        if (pane_ == nullptr || !dragging_ || pointer != dragPointer_) return;
        const float dx = x - lastX_;
        const float dy = y - lastY_;
        lastX_ = x;
        lastY_ = y;
        if (!pane_->isScrollingDisabledX()) {
            pane_->setScrollX(
                gdx::MathUtils::clamp(pane_->getScrollX() - dx, 0.0f, pane_->getMaxX()));
        }
        if (!pane_->isScrollingDisabledY()) {
            pane_->setScrollY(
                gdx::MathUtils::clamp(pane_->getScrollY() + dy, 0.0f, pane_->getMaxY()));
        }
        pane_->sync();
    }

    void touchUp(gdx::InputEvent&, float, float, int pointer, int) override {
        if (pane_ == nullptr || pointer != dragPointer_) return;
        dragging_ = false;
        pane_->sync();
    }

    bool mouseMoved(gdx::InputEvent&, float, float) override {
        // Syncing on mouseMoved leads to stutter.
        return false;
    }

private:
    LinkedScrollPane* pane_ = nullptr;
    bool dragging_ = false;
    int dragPointer_ = -1;
    float lastX_ = 0.0f;
    float lastY_ = 0.0f;
};

// --- LinkedScrollPane ---

TabbedPager::LinkedScrollPane::LinkedScrollPane(bool horizontalOnly,
                                                std::shared_ptr<gdx::Actor> widget,
                                                LinkedScrollPane* linkTo)
    : AutoScrollPane(std::move(widget), TabbedPager::activeSkin()) {
    if (horizontalOnly) {
        setScrollingDisabled(false, true);
    }
    setOverscroll(false, false);
    setScrollbarsOnTop(true);
    setupFadeScrollBars(0.0f, 0.0f);

    addListener(std::make_shared<SyncedScrollListener>(this));
    addListener(std::make_shared<LinkedCaptureListener>(this));

    if (linkTo != nullptr) {
        linkedScrolls.insert(linkTo);
        linkTo->linkedScrolls.insert(this);
    }
}

void TabbedPager::LinkedScrollPane::sync(bool updateVisual) {
    if (!enableSync) return;
    const float currentX = getScrollX();
    for (LinkedScrollPane* linkedScroll : linkedScrolls) {
        if (linkedScroll == nullptr) continue;
        if (linkedScroll->getScrollX() == currentX) continue;
        linkedScroll->setScrollX(currentX);
        if (updateVisual) {
            linkedScroll->updateVisualScroll();
        }
    }
}

void TabbedPager::LinkedScrollPane::setScrollXSynced(float px, bool updateVisual) {
    setScrollX(px);
    if (updateVisual) {
        updateVisualScroll();
    }
    sync(updateVisual);
}

void TabbedPager::LinkedScrollPane::act(float delta) {
    const bool wasFlinging = flinging_;
    AutoScrollPane::act(delta);
    if (wasFlinging) {
        sync();
    }
}

// --- DimensionMeasurement ---

TabbedPager::DimensionMeasurement TabbedPager::DimensionMeasurement::from(float minV,
                                                                          float maxV,
                                                                          float lim) {
    if (maxV == std::numeric_limits<float>::max()) {
        return DimensionMeasurement(minV, minV, 0.0f, lim, true);
    }
    const float fixedMax = std::min(maxV, lim);
    return DimensionMeasurement(minV, minV, fixedMax, fixedMax, false);
}

bool TabbedPager::DimensionMeasurement::measure(float newMin, float newPref, float newMax) {
    bool needLayout = false;
    const float clampedMin = std::min(newMin, limit);
    if (clampedMin > min) {
        min = clampedMin;
        needLayout = true;
    }
    const float clampedPref = std::min(std::max(newPref, min), limit);
    if (clampedPref > pref) {
        pref = clampedPref;
        needLayout = true;
    }
    if (!growMax) return needLayout;
    const float clampedMax = std::min(std::max(newMax, pref), limit);
    if (clampedMax > max) {
        max = clampedMax;
        needLayout = true;
    }
    return needLayout;
}

bool TabbedPager::DimensionMeasurement::measureWidth(gdx::WidgetGroup* group) {
    if (group == nullptr) return false;
    group->pack();
    return measure(group->getMinWidth(), group->getPrefWidth(), group->getPrefWidth());
}

bool TabbedPager::DimensionMeasurement::measureHeight(gdx::WidgetGroup* group) {
    if (group == nullptr) return false;
    group->pack();
    return measure(group->getMinHeight(), group->getPrefHeight(), group->getPrefHeight());
}

void TabbedPager::DimensionMeasurement::combine(const DimensionMeasurement& top,
                                                const DimensionMeasurement& bottom) {
    min = std::min(std::max(top.min + bottom.min, min), limit);
    pref = gdx::MathUtils::clamp(std::max(top.pref + bottom.pref, pref), min, limit);
    if (growMax) {
        max = gdx::MathUtils::clamp(std::max(top.max + bottom.max, max), pref, limit);
    }
}

// --- PageState ---

std::string TabbedPager::PageState::toString() const {
    return "PageState(" + caption + ", key=" + shortcutKey.toString() +
           ", disabled=" + (disabled ? "true" : "false") + ")";
}

// --- TabbedPager static methods ---

void TabbedPager::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(tabbedPagerHooksMutex());
    tabbedPagerHooksSlot() = std::move(hooks);
}

TabbedPager::RuntimeHooks TabbedPager::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(tabbedPagerHooksMutex());
    return tabbedPagerHooksSlot();
}

void TabbedPager::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(tabbedPagerHooksMutex());
    tabbedPagerHooksSlot() = RuntimeHooks{};
}

const gdx::Skin& TabbedPager::activeSkin() {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getSkin) {
        if (const gdx::Skin* skin = hooks.getSkin()) {
            return *skin;
        }
    }
    return fallbackTabbedPagerSkin();
}

const models::skins::SkinStrings& TabbedPager::activeSkinStrings() {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getSkinStrings) {
        if (const models::skins::SkinStrings* strings = hooks.getSkinStrings()) {
            return *strings;
        }
    }
    return fallbackTabbedPagerSkinStrings();
}

gdx::Color TabbedPager::darkenColor(const gdx::Color& base, float t) {
    gdx::Color c = base.cpy();
    c.lerp(gdx::Color::BLACK, t);
    return c;
}

std::int32_t TabbedPager::javaStringHashCode(const std::string& text) noexcept {
    // Compute UTF-16 Java String.hashCode() over UTF-8 input.
    std::uint32_t h = 0;
    std::size_t i = 0;
    while (i < text.size()) {
        std::uint32_t cp = 0;
        const unsigned char b0 = static_cast<unsigned char>(text[i]);
        if (b0 < 0x80U) {
            cp = b0;
            ++i;
        } else if ((b0 & 0xE0U) == 0xC0U && i + 1 < text.size()) {
            cp = ((b0 & 0x1FU) << 6) | (static_cast<unsigned char>(text[i + 1]) & 0x3FU);
            i += 2;
        } else if ((b0 & 0xF0U) == 0xE0U && i + 2 < text.size()) {
            cp = ((b0 & 0x0FU) << 12) |
                 ((static_cast<unsigned char>(text[i + 1]) & 0x3FU) << 6) |
                 (static_cast<unsigned char>(text[i + 2]) & 0x3FU);
            i += 3;
        } else if ((b0 & 0xF8U) == 0xF0U && i + 3 < text.size()) {
            cp = ((b0 & 0x07U) << 18) |
                 ((static_cast<unsigned char>(text[i + 1]) & 0x3FU) << 12) |
                 ((static_cast<unsigned char>(text[i + 2]) & 0x3FU) << 6) |
                 (static_cast<unsigned char>(text[i + 3]) & 0x3FU);
            i += 4;
        } else {
            cp = b0;
            ++i;
        }

        if (cp <= 0xFFFFU) {
            h = 31U * h + cp;
        } else {
            const std::uint32_t adjusted = cp - 0x10000U;
            const std::uint32_t high = 0xD800U + (adjusted >> 10);
            const std::uint32_t low = 0xDC00U + (adjusted & 0x3FFU);
            h = 31U * h + high;
            h = 31U * h + low;
        }
    }
    return static_cast<std::int32_t>(h);
}

std::shared_ptr<gdx::Button> TabbedPager::buildHeaderButton(const std::string& caption,
                                                            std::shared_ptr<gdx::Actor> icon,
                                                            float iconSize,
                                                            int fontSize,
                                                            const gdx::Color& fontColor,
                                                            float headerPadding) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.createHeaderButton) {
        if (auto btn = hooks.createHeaderButton(
                caption, std::move(icon), iconSize, fontSize, fontColor, headerPadding)) {
            btn->setName(caption);
            return btn;
        }
    }

    auto button = std::make_shared<gdx::Button>();
    button->setName(caption);
    button->pad(10.0f);

    if (icon) {
        const float resolvedSize = iconSize != 0.0f ? iconSize : static_cast<float>(fontSize);
        icon->setSize(resolvedSize, resolvedSize);
        icon->setOrigin(gdx::Align::center);
        gdx::Cell& iconCell = button->add(std::move(icon));
        iconCell.size(resolvedSize).padRight(headerPadding * 0.5f);
    } else {
        // An explicit empty actor disambiguates `Table::add(shared_ptr<Actor>)` from
        // `Table::add(const std::string&)`, both of which accept `nullptr`.
        button->add(std::shared_ptr<gdx::Actor>{}).padRight(static_cast<float>(fontSize) * 0.5f);
    }

    gdx::Label::LabelStyle ls;
    ls.fontColor = fontColor;
    auto label = std::make_shared<gdx::Label>(
        models::translations::tr(caption, /*hideIcons=*/true), std::move(ls));
    if (fontSize != Constants::defaultFontSize) {
        label->setFontScale(static_cast<float>(fontSize) / kOriginalFontSize);
    }
    button->add(std::move(label));
    return button;
}

// --- TabbedPager constructor & sizing ---

TabbedPager::TabbedPager(float minimumWidth,
                         float maximumWidth,
                         float minimumHeight,
                         float maximumHeight,
                         int headerFontSize,
                         const gdx::Color& headerFontColor,
                         const gdx::Color& highlightColor,
                         std::optional<gdx::Color> backgroundColor,
                         float headerPadding,
                         const gdx::Color& separatorColor,
                         screens::basescreen::BaseScreen* shortcutScreen,
                         int capacity)
    : gdx::Table(),
      headerFontSize_(headerFontSize),
      headerFontColor_(headerFontColor),
      highlightColor_(highlightColor),
      headerPadding_(headerPadding),
      shortcutScreen_(shortcutScreen),
      header_(std::make_shared<gdx::Table>()),
      fixedContentScroll_(std::make_shared<LinkedScrollPane>(/*horizontalOnly=*/true)),
      contentScroll_(std::make_shared<LinkedScrollPane>(
          /*horizontalOnly=*/false, nullptr, fixedContentScroll_.get())) {
    pages_.reserve(static_cast<std::size_t>(std::max(0, capacity)));
    headerScroll = std::make_shared<LinkedScrollPane>(/*horizontalOnly=*/true, header_);

    float screenWidth = std::numeric_limits<float>::max();
    float screenHeight = std::numeric_limits<float>::max();
    if (UncivGame::isCurrentInitialized()) {
        if (auto currentScreen = UncivGame::current().getScreen()) {
            const RuntimeHooks hooks = getRuntimeHooks();
            if (hooks.getScreenStageSize) {
                auto [w, h] = hooks.getScreenStageSize(*currentScreen);
                screenWidth = w;
                screenHeight = h;
            } else {
                const auto gameHooks = UncivGame::getRuntimeHooks();
                if (gameHooks.getScreenStage) {
                    if (gdx::Stage* st = gameHooks.getScreenStage(*currentScreen)) {
                        screenWidth = st->getWidth();
                        screenHeight = st->getHeight();
                    }
                }
            }
        }
    }

    dimW_ = DimensionMeasurement::from(minimumWidth, maximumWidth, screenWidth);
    dimH_ = DimensionMeasurement::from(minimumHeight, maximumHeight, screenHeight);

    const models::skins::SkinStrings& skinStrings = activeSkinStrings();
    const gdx::Color bgTint =
        backgroundColor.value_or(darkenColor(skinStrings.skinConfig.baseColor, 0.5f));
    setBackground(skinStrings.getUiBackground("General/TabbedPager", std::nullopt, bgTint));

    header_->defaults().pad(headerPadding_, headerPadding_ * 0.5f,
                            headerPadding_, headerPadding_ * 0.5f);

    // Measure header height with a temporary dummy page.
    removePage(addPage("Dummy"));

    add(headerScroll).growX().minHeight(headerHeight_);
    headerDecorationRightCell_ = &add(std::shared_ptr<gdx::Actor>{}).pad(0.0f);
    row();

    if (separatorColor != gdx::Color::CLEAR) {
        auto sep = std::make_shared<gdx::Image>(
            std::make_shared<gdx::ColorDrawable>(separatorColor));
        add(std::move(sep)).colspan(2).height(1.0f).fillX().row();
    }

    fixedContentScrollCell_ = &add(fixedContentScroll_);
    fixedContentScrollCell_->colspan(2).growX().row();
    add(contentScroll_).colspan(2).grow().row();
}

void TabbedPager::setPrefWidth(float width) {
    if (dimW_.growMax && width > dimW_.max) {
        dimW_.max = width;
    }
    if (width < dimW_.min || width > dimW_.max) {
        throw std::invalid_argument("Width is not in the required range");
    }
    dimW_.pref = width;
    invalidateHierarchy();
}

void TabbedPager::setPrefHeight(float height) {
    const float contentHeight = gdx::MathUtils::clamp(height - headerHeight_, 0.0f, dimH_.limit);
    if (dimH_.growMax && contentHeight > dimH_.max) {
        dimH_.max = contentHeight;
    }
    if (contentHeight < dimH_.min || contentHeight > dimH_.max) {
        throw std::invalid_argument("Content height is not in the required range");
    }
    dimH_.pref = contentHeight;
    invalidateHierarchy();
}

// --- Page API ---

int TabbedPager::getPageIndex(const std::string& caption) const {
    for (int i = static_cast<int>(pages_.size()) - 1; i >= 0; --i) {
        if (pages_[static_cast<std::size_t>(i)]->caption == caption) {
            return i;
        }
    }
    return -1;
}

int TabbedPager::getPageIndex(const PageState* page) const {
    for (int i = 0; i < static_cast<int>(pages_.size()); ++i) {
        if (pages_[static_cast<std::size_t>(i)].get() == page) {
            return i;
        }
    }
    return -1;
}

bool TabbedPager::selectPage(int index, bool centerButton) {
    if (index < -1 || index >= static_cast<int>(pages_.size())) return false;
    if (activePage_ == index) return false;
    if (index >= 0 && pages_[static_cast<std::size_t>(index)]->disabled) return false;

    if (activePage_ != -1) {
        PageState& prevPage = *pages_[static_cast<std::size_t>(activePage_)];
        if (auto* ext = dynamic_cast<IPageExtensions*>(prevPage.content.get())) {
            ext->deactivated(activePage_, prevPage.caption, *this);
        }
        prevPage.button->setColor(gdx::Color::WHITE);
        fixedContentScroll_->setActor(nullptr);
        prevPage.scrollX = contentScroll_->getScrollX();
        prevPage.scrollY = contentScroll_->getScrollY();
        contentScroll_->setActor(nullptr);
    }

    activePage_ = index;

    if (index != -1) {
        PageState& page = *pages_[static_cast<std::size_t>(index)];
        page.button->setColor(highlightColor_);

        if (page.scrollAlign != 0) {
            const bool isCenterH =
                (page.scrollAlign & (gdx::Align::left | gdx::Align::right)) == 0;
            const bool isRight = (page.scrollAlign & gdx::Align::right) != 0;
            const bool isCenterV =
                (page.scrollAlign & (gdx::Align::top | gdx::Align::bottom)) == 0;
            const bool isBottom = (page.scrollAlign & gdx::Align::bottom) != 0;

            if (isCenterH) {
                page.scrollX = (page.content->getWidth() - getWidth()) * 0.5f;
            } else if (isRight) {
                page.scrollX = std::numeric_limits<float>::max();
            }
            if (isCenterV) {
                page.scrollY = (page.content->getHeight() - getHeight()) * 0.5f;
            } else if (isBottom) {
                page.scrollY = std::numeric_limits<float>::max();
            }
            page.scrollAlign = 0; // once only
        }

        fixedContentScroll_->setActor(page.fixedContent);
        fixedContentScroll_->setHeight(page.fixedHeight);
        if (fixedContentScrollCell_) {
            fixedContentScrollCell_->minHeight(page.fixedHeight);
        }
        fixedContentScroll_->layout();
        fixedContentScroll_->setScrollX(
            gdx::MathUtils::clamp(page.scrollX, 0.0f, fixedContentScroll_->getMaxX()));
        fixedContentScroll_->updateVisualScroll();
        fixedContentScroll_->enableSync = page.syncScroll;

        contentScroll_->setActor(page.content);
        contentScroll_->layout();
        contentScroll_->setScrollX(
            gdx::MathUtils::clamp(page.scrollX, 0.0f, contentScroll_->getMaxX()));
        contentScroll_->setScrollY(
            gdx::MathUtils::clamp(page.scrollY, 0.0f, contentScroll_->getMaxY()));
        contentScroll_->updateVisualScroll();
        contentScroll_->enableSync = page.syncScroll;

        if (centerButton) {
            headerScroll->setScrollX(
                page.buttonX + (page.buttonW - headerScroll->getWidth()) * 0.5f);
        } else {
            const float minScroll = page.buttonX + page.buttonW - headerScroll->getWidth();
            const float maxScroll = page.buttonX;
            if (minScroll <= maxScroll) {
                headerScroll->setScrollX(
                    gdx::MathUtils::clamp(headerScroll->getScrollX(), minScroll, maxScroll));
            }
        }

        if (auto* ext = dynamic_cast<IPageExtensions*>(page.content.get())) {
            ext->activated(index, page.caption, *this);
        }
        if (onSelectionCallback_) {
            onSelectionCallback_(index, page.caption, *this);
        }
    }
    return true;
}

bool TabbedPager::selectPage(const std::string& caption, bool centerButton) {
    return selectPage(getPageIndex(caption), centerButton);
}

bool TabbedPager::selectPageByState(const PageState* page) {
    return selectPage(getPageIndex(page), /*centerButton=*/false);
}

bool TabbedPager::setPageDisabled(int index, bool disabled) {
    if (index < 0 || index >= static_cast<int>(pages_.size())) return false;
    PageState& page = *pages_[static_cast<std::size_t>(index)];
    const bool oldValue = page.disabled;
    page.disabled = disabled;
    setButtonEnabledVisual(*page.button, !disabled);
    if (disabled && index == activePage_) {
        selectPage(-1);
    }
    return oldValue;
}

bool TabbedPager::setPageDisabled(const std::string& caption, bool disabled) {
    return setPageDisabled(getPageIndex(caption), disabled);
}

std::shared_ptr<gdx::Button> TabbedPager::getPageButton(int index) const {
    return pages_.at(static_cast<std::size_t>(index))->button;
}

float TabbedPager::getPageScrollY(int index) const {
    if (index == activePage_) return contentScroll_->getScrollY();
    if (index < 0 || index >= static_cast<int>(pages_.size())) return 0.0f;
    return pages_[static_cast<std::size_t>(index)]->scrollY;
}

void TabbedPager::setPageScrollY(int index, float scrollY, bool animation) {
    if (index < 0 || index >= static_cast<int>(pages_.size())) return;
    pages_[static_cast<std::size_t>(index)]->scrollY = scrollY;
    if (index != activePage_) return;
    contentScroll_->setScrollY(scrollY);
    if (!animation) {
        contentScroll_->updateVisualScroll();
    }
}

void TabbedPager::pageScrollTo(const gdx::Actor& actor, bool animation) {
    if (activePage_ < 0) return;
    if (auto contentActor = contentScroll_->getActor()) {
        contentActor->validate();
    }
    contentScroll_->scrollTo(actor.getX(), actor.getY(), actor.getWidth(), actor.getHeight(),
                             false, false);
    pages_[static_cast<std::size_t>(activePage_)]->scrollY = contentScroll_->getScrollY();
    if (!animation) {
        contentScroll_->updateVisualScroll();
    }
}

void TabbedPager::setScrollDisabled(bool disabled) {
    if (disabled == contentScroll_->isScrollingDisabledY()) return;
    contentScroll_->setScrollingDisabled(disabled, disabled);
    if (disabled) {
        savedScrollListeners_ = contentScroll_->getListeners();
        contentScroll_->clearListeners();
    } else {
        for (const auto& listener : savedScrollListeners_) {
            contentScroll_->addListener(listener);
        }
        savedScrollListeners_.clear();
    }
}

void TabbedPager::rebuildHeaderCellsAfterRemoval(
    const std::shared_ptr<gdx::Button>& removedButton) {
    // gdx::Table::getCells() is const; rebuild header children/cells cleanly preserving remaining actors.
    struct SavedCell {
        std::shared_ptr<gdx::Actor> actor;
        float padTop;
        float padBottom;
        float padLeft;
        float padRight;
    };
    std::vector<SavedCell> kept;
    kept.reserve(header_->getCells().size());
    for (const auto& cell : header_->getCells()) {
        if (!cell) continue;
        if (cell->actor == removedButton) continue;
        kept.push_back({cell->actor, cell->padTop_, cell->padBottom_, cell->padLeft_, cell->padRight_});
    }
    header_->clearChildren();
    for (auto& item : kept) {
        header_->add(std::move(item.actor))
            .pad(item.padTop, item.padLeft, item.padBottom, item.padRight);
    }
}

bool TabbedPager::removePage(int index) {
    if (index < 0 || index >= static_cast<int>(pages_.size())) return false;
    if (index == activePage_) {
        selectPage(-1);
    } else if (activePage_ > index) {
        --activePage_;
    }
    auto page = pages_[static_cast<std::size_t>(index)];
    pages_.erase(pages_.begin() + index);
    rebuildHeaderCellsAfterRemoval(page->button);
    return true;
}

bool TabbedPager::removePage(const std::string& caption) {
    return removePage(getPageIndex(caption));
}

void TabbedPager::replacePage(int index, std::shared_ptr<gdx::Actor> content) {
    if (index < 0 || index >= static_cast<int>(pages_.size())) return;
    const bool isActive = (index == activePage_);
    if (isActive) selectPage(-1);
    PageState& page = *pages_[static_cast<std::size_t>(index)];
    page.content = content ? std::move(content) : std::make_shared<gdx::Group>();
    if (auto* ext = dynamic_cast<IPageExtensions*>(page.content.get())) {
        page.fixedContent = ext->getFixedContent();
    } else {
        page.fixedContent.reset();
    }
    measureContent(page);
    if (isActive) selectPage(index);
}

void TabbedPager::replacePage(const std::string& caption, std::shared_ptr<gdx::Actor> content) {
    replacePage(getPageIndex(caption), std::move(content));
}

int TabbedPager::addPage(const std::string& caption,
                         std::shared_ptr<gdx::Actor> content,
                         std::shared_ptr<gdx::Actor> icon,
                         float iconSize,
                         int insertBefore,
                         bool secret,
                         bool disabled,
                         KeySpec shortcutKey,
                         int scrollAlign,
                         bool syncScroll) {
    auto page = std::make_shared<PageState>();
    page->caption = caption;
    page->content = content ? std::move(content) : std::make_shared<gdx::Group>();
    if (auto* ext = dynamic_cast<IPageExtensions*>(page->content.get())) {
        page->fixedContent = ext->getFixedContent();
    }
    page->disabled = disabled;
    page->shortcutKey = shortcutKey;
    page->scrollAlign = scrollAlign;
    page->syncScroll = syncScroll;
    page->button = buildHeaderButton(
        caption, std::move(icon), iconSize, headerFontSize_, headerFontColor_, headerPadding_);

    setButtonEnabledVisual(*page->button, !disabled);

    const RuntimeHooks hooks = getRuntimeHooks();
    PageState* rawPage = page.get();
    if (hooks.bindActivation) {
        hooks.bindActivation(*page->button, [this, rawPage]() { selectPageByState(rawPage); });
    } else {
        page->button->addListener(std::make_shared<gdx::ClickListener>(
            [this, rawPage]() { selectPageByState(rawPage); }));
    }
    if (hooks.bindShortcutAndTooltip && shortcutKey != KeySpec::UNKNOWN) {
        hooks.bindShortcutAndTooltip(*page->button, shortcutKey, iconSize > 0.0f ? iconSize : 18.0f);
    }

    page->button->pack();
    if (page->button->getHeight() + 2.0f * headerPadding_ > headerHeight_) {
        headerHeight_ = page->button->getHeight() + 2.0f * headerPadding_;
        if (activePage_ >= 0) {
            invalidateHierarchy();
        }
    }

    if (secret) {
        deferredSecretPages_.push_back(std::move(page));
        return -1;
    }

    return addAndShowPage(std::move(page), insertBefore);
}

void TabbedPager::askForPassword(std::int32_t secretHashCode) {
    if (!UncivGame::isCurrentInitialized() || askPasswordLock_ || deferredSecretPages_.empty()) {
        return;
    }
    askPasswordLock_ = true;

    auto unlockAction = [this]() { addDeferredSecrets(); };
    auto lockAction = [this]() { deferredSecretPages_.clear(); };

    const RuntimeHooks hooks = getRuntimeHooks();
    auto screen = UncivGame::current().getScreen();
    if (screen && hooks.openPasswordPopup) {
        hooks.openPasswordPopup(*screen, secretHashCode, std::move(unlockAction), std::move(lockAction));
        return;
    }

    // Standalone fallback modal popup on stage if available.
    gdx::Stage* st = getStage();
    if (st == nullptr && screen) {
        const auto gameHooks = UncivGame::getRuntimeHooks();
        if (gameHooks.getScreenStage) {
            st = gameHooks.getScreenStage(*screen);
        }
    }
    if (st == nullptr) {
        lockAction();
        return;
    }

    auto popup = std::make_shared<gdx::Table>();
    popup->setName("PassPopup");
    auto passEntry = std::make_shared<UncivTextField>("Password");
    passEntry->setPasswordMode(true);
    popup->add(passEntry).row();

    std::weak_ptr<gdx::Table> weakPopup = popup;
    auto okButton = std::make_shared<gdx::TextButton>(models::translations::tr(Constants::OK));
    okButton->addListener(std::make_shared<gdx::ClickListener>(
        [weakPopup, passEntry, secretHashCode, unlockAction, lockAction]() {
            if (auto locked = weakPopup.lock()) {
                locked->remove();
            }
            if (javaStringHashCode(passEntry->getText()) == secretHashCode) {
                unlockAction();
            } else {
                lockAction();
            }
        }));
    popup->add(okButton).row();
    popup->pack();
    st->addActor(popup);
    st->setKeyboardFocus(passEntry.get());
}

float TabbedPager::getHeaderPrefWidth() const {
    return header_->getPrefWidth();
}

void TabbedPager::decorateHeader(std::shared_ptr<gdx::Actor> actor, bool leftSide, bool fixed) {
    if (!actor) return;
    if (fixed) {
        if (headerDecorationRightCell_) {
            headerDecorationRightCell_->pad(headerPadding_).setActor(actor);
        }
        addActor(actor);
    } else {
        gdx::Cell& cell = insertHeaderCellAt(leftSide ? 0 : -1);
        cell.setActor(actor);
        header_->addActor(actor);
    }
    invalidate();
    if (!leftSide || fixed) return;
    const float addWidth = actor->getWidth();
    for (const auto& page : pages_) {
        page->buttonX += addWidth;
    }
}

void TabbedPager::onSelection(SelectionCallback action) {
    onSelectionCallback_ = std::move(action);
}

// --- Private helpers ---

void TabbedPager::measureContent(PageState& page) {
    DimensionMeasurement dimFixedH(dimH_.limit);
    DimensionMeasurement dimContentH(dimH_.limit);
    auto* fixedGroup = dynamic_cast<gdx::WidgetGroup*>(page.fixedContent.get());
    auto* contentGroup = dynamic_cast<gdx::WidgetGroup*>(page.content.get());
    dimW_.measureWidth(fixedGroup);
    dimFixedH.measureHeight(fixedGroup);
    page.fixedHeight = dimFixedH.min;
    dimW_.measureWidth(contentGroup);
    dimContentH.measureHeight(contentGroup);
    dimH_.combine(dimFixedH, dimContentH);
}

int TabbedPager::addAndShowPage(std::shared_ptr<PageState> page, int insertBefore) {
    int newIndex = 0;
    gdx::Cell* buttonCell = nullptr;

    if (insertBefore >= 0 && insertBefore < static_cast<int>(pages_.size())) {
        newIndex = insertBefore;
        int cellIndex = -1;
        const auto& targetButton = pages_[static_cast<std::size_t>(insertBefore)]->button;
        const auto& cells = header_->getCells();
        for (int i = 0; i < static_cast<int>(cells.size()); ++i) {
            if (cells[static_cast<std::size_t>(i)] &&
                cells[static_cast<std::size_t>(i)]->actor == targetButton) {
                cellIndex = i;
                break;
            }
        }
        pages_.insert(pages_.begin() + insertBefore, page);
        if (activePage_ >= insertBefore) {
            ++activePage_;
        }
        buttonCell = &insertHeaderCellAt(cellIndex);
        buttonCell->setActor(page->button);
        header_->addActor(page->button);
    } else {
        newIndex = static_cast<int>(pages_.size());
        pages_.push_back(page);
        buttonCell = &header_->add(page->button);
    }

    page->buttonX = (newIndex == 0)
                        ? 0.0f
                        : (pages_[static_cast<std::size_t>(newIndex - 1)]->buttonX +
                           pages_[static_cast<std::size_t>(newIndex - 1)]->buttonW);
    const float prefW =
        buttonCell->actor ? buttonCell->actor->getPrefWidth() : page->button->getPrefWidth();
    page->buttonW = prefW + buttonCell->padLeft_ + buttonCell->padRight_;
    for (int i = newIndex + 1; i < static_cast<int>(pages_.size()); ++i) {
        pages_[static_cast<std::size_t>(i)]->buttonX += page->buttonW;
    }

    measureContent(*page);
    return newIndex;
}

gdx::Cell& TabbedPager::insertHeaderCellAt(int insertBefore) {
    const int count = static_cast<int>(header_->getCells().size());
    if (insertBefore < 0 || insertBefore >= count) {
        return header_->add(std::shared_ptr<gdx::Actor>{});
    }
    header_->add(std::shared_ptr<gdx::Actor>{});
    const auto& cells = header_->getCells();
    for (int i = static_cast<int>(cells.size()) - 1; i > insertBefore; --i) {
        auto movedActor = cells[static_cast<std::size_t>(i - 1)]->actor;
        cells[static_cast<std::size_t>(i)]->setActor(std::move(movedActor));
    }
    cells[static_cast<std::size_t>(insertBefore)]->clearActor();
    return *cells[static_cast<std::size_t>(insertBefore)];
}

void TabbedPager::addDeferredSecrets() {
    while (!deferredSecretPages_.empty()) {
        auto page = std::move(deferredSecretPages_.front());
        deferredSecretPages_.pop_front();
        addAndShowPage(std::move(page), -1);
    }
}

} // namespace unciv::ui::components::widgets
