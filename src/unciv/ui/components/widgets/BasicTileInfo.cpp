#include "unciv/ui/components/widgets/BasicTileInfo.hpp"

#include "unciv/Constants.hpp"
#include "unciv/GUI.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"

#include <cmath>
#include <mutex>
#include <utility>

namespace unciv::ui::components::widgets {

namespace {

std::mutex& basicTileInfoHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

BasicTileInfo::RuntimeHooks& basicTileInfoHooksSlot() {
    static BasicTileInfo::RuntimeHooks hooks;
    return hooks;
}

BasicTileInfo::RuntimeHooks currentBasicTileInfoHooks() {
    std::lock_guard<std::mutex> lock(basicTileInfoHooksMutex());
    return basicTileInfoHooksSlot();
}

} // namespace

void BasicTileInfo::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(basicTileInfoHooksMutex());
    basicTileInfoHooksSlot() = std::move(hooks);
}

BasicTileInfo::RuntimeHooks BasicTileInfo::getRuntimeHooks() {
    return currentBasicTileInfoHooks();
}

void BasicTileInfo::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(basicTileInfoHooksMutex());
    basicTileInfoHooksSlot() = RuntimeHooks{};
}

gdx::Color BasicTileInfo::darkenColor(const gdx::Color& color, float amount) {
    gdx::Color copy = color.cpy();
    copy.lerp(gdx::Color::BLACK, amount);
    return copy;
}

std::shared_ptr<gdx::Label> BasicTileInfo::makeLabel(const std::string& text) {
    const RuntimeHooks hooks = currentBasicTileInfoHooks();
    if (hooks.createLabel) {
        return hooks.createLabel(text);
    }
    return std::make_shared<gdx::Label>(models::translations::tr(text));
}

const models::skins::SkinStrings& BasicTileInfo::resolveSkinStrings() {
    const RuntimeHooks hooks = currentBasicTileInfoHooks();
    if (hooks.getSkinStrings) {
        if (const auto* skinStrings = hooks.getSkinStrings()) {
            return *skinStrings;
        }
    }
    static const models::skins::SkinStrings fallbackSkinStrings;
    return fallbackSkinStrings;
}

BasicTileInfo::BasicTileInfo(screens::basescreen::BaseScreen* parentScreen,
                             view::CivView* civView,
                             view::CityView* cityView,
                             bool isSpying,
                             const std::string& backgroundTexture,
                             float borderWidth,
                             const std::string& borderTexture,
                             const gdx::Color& borderTint)
    : civView_(civView),
      cityView_(cityView),
      isSpying_(isSpying),
      parentScreen_(parentScreen),
      innerTable_(std::make_shared<gdx::Table>()) {
    setName("BasicTileInfo");
    const auto& skinStrings = resolveSkinStrings();
    innerTable_->setBackground(skinStrings.getUiBackground(
        backgroundTexture,
        std::nullopt,
        darkenColor(skinStrings.skinConfig.baseColor, 0.5f)));
    add(innerTable_).pad(borderWidth).fill();
    setBackground(skinStrings.getUiBackground(borderTexture, std::nullopt, borderTint));
    innerTable_->pad(5.0f);
    innerTable_->defaults().space(5.0f);
}

BasicTileInfo::BasicTileInfo(screens::basescreen::BaseScreen* parentScreen,
                             view::CivView* civView,
                             const std::string& backgroundTexture,
                             const std::string& borderTexture,
                             view::CityView* cityView,
                             bool isSpying,
                             float borderWidth,
                             const gdx::Color& borderTint)
    : BasicTileInfo(parentScreen,
                    civView,
                    cityView,
                    isSpying,
                    backgroundTexture,
                    borderWidth,
                    borderTexture,
                    borderTint) {}

void BasicTileInfo::update(view::CivView* civView, const view::TileView* tileView) {
    setCivView(civView);
    update(tileView);
}

void BasicTileInfo::update(const view::TileView* tileView) {
    innerTable_->clearChildren();
    if (tileView == nullptr || !shouldBeVisible(*tileView)) {
        setVisible(false);
        return;
    }
    setVisible(true);
    innerTable_->add(getStatsTable(*tileView)).fillX().row();
    innerTable_->add(getDescription(*tileView)).row();
    addAdditionalContent(*innerTable_, *tileView);
    pack();
}

bool BasicTileInfo::shouldBeVisible(const view::TileView& tileView) const {
    (void)tileView;
    return true;
}

void BasicTileInfo::addAdditionalContent(gdx::Table& targetTable, const view::TileView& tileView) {
    (void)targetTable;
    (void)tileView;
}

std::shared_ptr<gdx::Table> BasicTileInfo::getDescription(const view::TileView& tileView) {
    const RuntimeHooks hooks = currentBasicTileInfoHooks();
    auto openCivilopediaCb = [this](const std::string& link) {
        const RuntimeHooks cbHooks = currentBasicTileInfoHooks();
        if (parentScreen_ != nullptr && cbHooks.openCivilopedia) {
            cbHooks.openCivilopedia(*parentScreen_, link);
            return;
        }
        const auto guiHooks = GUI::getRuntimeHooks();
        if (parentScreen_ != nullptr && guiHooks.openScreenCivilopedia) {
            guiHooks.openScreenCivilopedia(*parentScreen_, link);
            return;
        }
        GUI::openCivilopedia(link);
    };

    if (hooks.renderTileDescription) {
        const view::CityView* spyCity = isSpying_ ? getCityView() : nullptr;
        auto rendered = hooks.renderTileDescription(tileView, isSpying_, spyCity,
                                                    std::move(openCivilopediaCb));
        if (rendered) {
            return rendered;
        }
    }

    auto fallbackTable = std::make_shared<gdx::Table>();
    fallbackTable->defaults().pad(0.0f).align(gdx::Align::left);
    fallbackTable->pack();
    return fallbackTable;
}

std::shared_ptr<gdx::Table> BasicTileInfo::getStatsTable(const view::TileView& tileView) {
    auto statsTable = std::make_shared<gdx::Table>();
    statsTable->defaults().pad(2.0f);

    const RuntimeHooks hooks = currentBasicTileInfoHooks();
    models::stats::Stats tileStats;
    if (hooks.getTileStats) {
        tileStats = hooks.getTileStats(tileView, getCivView(), getCityView());
    }

    for (const auto& [stat, value] : tileStats) {
        const int rounded = static_cast<int>(std::lround(value));
        const std::string text = models::stats::StatUtil::character(stat) + std::to_string(rounded);
        statsTable->add(makeLabel(text)).align(gdx::Align::left).padRight(5.0f);
    }

    statsTable->setTouchable(gdx::Touchable::enabled);
    const view::TileView* tilePtr = &tileView;
    auto onClickAction = [this, tilePtr]() {
        if (tilePtr != nullptr) {
            showStatBreakdownPopup(*tilePtr);
        }
    };

    if (hooks.bindOnClick) {
        hooks.bindOnClick(*statsTable, std::move(onClickAction));
    } else {
        statsTable->addListener(std::make_shared<gdx::ClickListener>(std::move(onClickAction)));
    }
    return statsTable;
}

void BasicTileInfo::showStatBreakdownPopup(const view::TileView& tileView) {
    const RuntimeHooks hooks = currentBasicTileInfoHooks();

    std::vector<std::pair<std::string, models::stats::Stats>> breakdown;
    if (hooks.getTileStatsBreakdown) {
        breakdown = hooks.getTileStatsBreakdown(tileView, getCivView(), getCityView());
    }

    std::vector<std::string> lines;
    lines.reserve(breakdown.size());
    for (const auto& [entryName, entryStats] : breakdown) {
        lines.push_back("{" + entryName + "}: {" + entryStats.clone().toString() + "}");
    }

    if (parentScreen_ != nullptr && hooks.openStatBreakdownPopup) {
        hooks.openStatBreakdownPopup(*parentScreen_, lines);
        return;
    }

    auto popup = std::make_shared<StatBreakdownPopup>(*this, tileView);
    popup->open();
}

BasicTileInfo::StatBreakdownPopup::StatBreakdownPopup(BasicTileInfo& owner,
                                                      const view::TileView& tileView)
    : owner_(owner),
      popupContent_(std::make_shared<gdx::Table>()) {
    setName("StatBreakdownPopup");
    setFillParent(true);
    setTouchable(gdx::Touchable::enabled);

    const auto& skinStrings = BasicTileInfo::resolveSkinStrings();
    gdx::Color backdrop = gdx::Color::GRAY.cpy();
    backdrop.a = 0.5f;
    setBackground(skinStrings.getUiBackground("General/Popup/Background", std::nullopt, backdrop));

    popupContent_->setBackground(skinStrings.getUiBackground(
        "General/Popup/InnerTable",
        std::nullopt,
        BasicTileInfo::darkenColor(skinStrings.skinConfig.baseColor, 0.5f)));
    popupContent_->pad(20.0f);
    popupContent_->defaults().pad(5.0f);

    const RuntimeHooks hooks = currentBasicTileInfoHooks();
    if (hooks.getTileStatsBreakdown) {
        const auto breakdown = hooks.getTileStatsBreakdown(
            tileView, owner_.getCivView(), owner_.getCityView());
        for (const auto& [entryName, entryStats] : breakdown) {
            std::string formatted = "{" + entryName + "}: {" + entryStats.clone().toString() + "}";
            lines_.push_back(formatted);
            popupContent_->add(BasicTileInfo::makeLabel(formatted)).row();
        }
    }

    auto closeButton = std::make_shared<gdx::TextButton>(
        models::translations::tr(Constants::close));
    closeButton->addListener(std::make_shared<gdx::ClickListener>([this]() { close(); }));
    popupContent_->add(closeButton).row();

    add(popupContent_);
    pack();
}

void BasicTileInfo::StatBreakdownPopup::open() {
    gdx::Stage* stage = nullptr;
    const RuntimeHooks hooks = currentBasicTileInfoHooks();
    if (owner_.getParentScreen() != nullptr && hooks.getScreenStage) {
        stage = hooks.getScreenStage(*owner_.getParentScreen());
    }
    if (stage == nullptr) {
        stage = owner_.getStage();
    }
    if (stage != nullptr) {
        stage->addActor(shared_from_this());
        pack();
        setPosition((stage->getWidth() - getWidth()) * 0.5f,
                    (stage->getHeight() - getHeight()) * 0.5f);
    }
    setVisible(true);
}

void BasicTileInfo::StatBreakdownPopup::close() {
    setVisible(false);
    remove();
}

} // namespace unciv::ui::components::widgets
