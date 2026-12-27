#include "unciv/ui/components/tilegroups/YieldGroup.hpp"

#include "unciv/models/stats/Stat.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"

#include <algorithm>
#include <mutex>
#include <utility>

namespace unciv::ui::components::tilegroups {

namespace {

std::mutex& hooksMutex() {
    static std::mutex mtx;
    return mtx;
}

YieldGroupHooks& hooksSlot() {
    static YieldGroupHooks hooks;
    return hooks;
}

YieldGroupHooks currentHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    return hooksSlot();
}

std::shared_ptr<gdx::Image> fetchStatIcon(const std::string& statName) {
    const auto hooks = currentHooks();
    if (hooks.getStatIcon) {
        auto img = hooks.getStatIcon(statName);
        if (img) return img;
    }
    const auto sceneHooks = extensions::getScene2dExtensionsHooks();
    if (sceneHooks.getImage) {
        auto img = sceneHooks.getImage("StatIcons/" + statName);
        if (img) {
            img->setSize(20.0f, 20.0f);
            return img;
        }
    }
    auto fallback = std::make_shared<gdx::Image>(
        std::make_shared<gdx::ColorDrawable>(gdx::Color::WHITE));
    fallback->setName("StatIcons/" + statName);
    fallback->setSize(20.0f, 20.0f);
    return fallback;
}

void tintCircleChild(gdx::Group& circleGroup, const gdx::Color& color, float alpha) {
    gdx::Color tinted = color;
    tinted.a = alpha;
    if (auto circle = circleGroup.findActor("circle")) {
        circle->setColor(tinted);
    } else if (!circleGroup.getChildren().empty() && circleGroup.getChildren().front()) {
        circleGroup.getChildren().front()->setColor(tinted);
    }
}

} // namespace

void YieldGroup::setHooks(YieldGroupHooks hooks) {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = std::move(hooks);
}

YieldGroupHooks YieldGroup::getHooks() {
    return currentHooks();
}

void YieldGroup::resetHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = YieldGroupHooks{};
}

void YieldGroup::setStats(const models::stats::Stats& stats) {
    if (currentStats_.equals(stats)) {
        return; // Don't need to update - memory and time saver
    }
    currentStats_ = stats;
    clearChildren();
    for (const auto& [stat, amount] : stats) {
        if (amount > 0.0f) { // Defense against upstream bugs - negatives would show as "lots"
            addActor(getStatIconsTable(models::stats::StatUtil::name(stat),
                                       static_cast<int>(amount)));
        }
    }
    pack();
    setOrigin(gdx::Align::center);
}

std::shared_ptr<gdx::Group> YieldGroup::getIcon(const std::string& statName) const {
    auto icon = fetchStatIcon(statName);
    auto circled = extensions::surroundWithCircle(
        std::move(icon), 12.0f, true, gdx::Color::WHITE, "StatIcons/Circle");
    tintCircleChild(*circled, extensions::charcoalColor(), 0.5f);
    return circled;
}

std::shared_ptr<gdx::Table> YieldGroup::getStatIconsTable(const std::string& statName,
                                                          int number) const {
    auto table = std::make_shared<gdx::Table>();
    switch (number) {
        case 1:
            table->add(getIcon(statName));
            break;
        case 2:
            table->add(getIcon(statName)).row();
            table->add(getIcon(statName));
            break;
        case 3:
            table->add(getIcon(statName)).colspan(2).row();
            table->add(getIcon(statName));
            table->add(getIcon(statName));
            break;
        case 4:
            table->add(getIcon(statName));
            table->add(getIcon(statName)).row();
            table->add(getIcon(statName));
            table->add(getIcon(statName));
            break;
        default: {
            auto group = std::make_shared<gdx::Group>();
            group->setSize(22.0f, 22.0f);
            auto largeImage = extensions::surroundWithCircle(fetchStatIcon(statName), 22.0f);
            tintCircleChild(*largeImage, extensions::charcoalColor(), 0.5f);
            extensions::addToCenter(*group, std::move(largeImage));

            if (number > 5) {
                const std::string text = (number < 10) ? models::translations::tr(number) : "*";
                auto label = extensions::toLabel(text, gdx::Color::WHITE, 8, gdx::Align::center);
                gdx::Label* rawLabel = label.get();
                auto amountGroup = extensions::surroundWithCircle(
                    std::move(label), 10.0f, true, extensions::charcoalColor());
                rawLabel->setY(rawLabel->getY() - 0.5f);
                amountGroup->setX(group->getWidth() - amountGroup->getWidth() * 3.0f / 4.0f);
                amountGroup->setY(-amountGroup->getHeight() / 4.0f);
                group->addActor(std::move(amountGroup));
            }

            table->add(std::move(group));
            break;
        }
    }
    table->pack();
    return table;
}

float YieldGroup::getPrefWidth() const {
    float totalW = 0.0f;
    for (const auto& child : children_) {
        if (child) {
            totalW += child->getPrefWidth();
        }
    }
    return totalW;
}

float YieldGroup::getPrefHeight() const {
    float maxH = 0.0f;
    for (const auto& child : children_) {
        if (child) {
            maxH = std::max(maxH, child->getPrefHeight());
        }
    }
    return maxH;
}

void YieldGroup::layout() {
    const float prefH = std::max(height_, getPrefHeight());
    float xCursor = 0.0f;
    for (const auto& child : children_) {
        if (!child) continue;
        const float cw = child->getPrefWidth();
        const float ch = child->getPrefHeight();
        child->setBounds(xCursor, (prefH - ch) * 0.5f, cw, ch);
        child->validate();
        xCursor += cw;
    }
}

void YieldGroup::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    WidgetGroup::draw(batch, parentAlpha);
}

void YieldGroup::act(float delta) {
    WidgetGroup::act(delta);
}

} // namespace unciv::ui::components::tilegroups
