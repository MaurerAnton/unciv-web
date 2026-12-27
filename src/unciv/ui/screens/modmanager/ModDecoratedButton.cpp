#include "unciv/ui/screens/modmanager/ModDecoratedButton.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/models/metadata/ModCategories.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/images/ImageGetter.hpp"

#include <utility>
#include <vector>

namespace unciv::ui::screens::modmanager {

ModDecoratedButton::ModStateImages::ModStateImages()
    : visualImage_(images::ImageGetter::getImage("UnitPromotionIcons/Scouting")),
      hasUpdateImage_(images::ImageGetter::getImage("OtherIcons/ModUpdate")) {
    defaults().size(20.0f).align(gdx::Align::topLeft);
}

void ModDecoratedButton::ModStateImages::update(const ModUIData& modInfo) {
    clearChildren();
    if (modInfo.isVisual) {
        add(visualImage_).row();
    }
    if (modInfo.hasUpdate) {
        add(hasUpdateImage_).row();
    }
    pack();
}

ModDecoratedButton::ModDecoratedButton(ModUIData modInfo)
    : modInfo_(std::move(modInfo)) {
    setTouchable(gdx::Touchable::enabled);

    const std::vector<std::string> topics = modInfo_.topics();
    std::vector<models::metadata::ModCategories::Category> categories;
    const auto& defaultCat = models::metadata::ModCategories::defaultCategory();
    for (const auto& category : models::metadata::ModCategories::asSequence()) {
        if (category == defaultCat) {
            continue;
        }
        if (gdx::contains(topics, category.topic)) {
            categories.push_back(category);
        }
    }

    textButton_ = components::extensions::toTextButton(modInfo_.buttonText());
    if (!categories.empty()) {
        std::vector<std::string> translatedLabels;
        translatedLabels.reserve(categories.size());
        for (const auto& category : categories) {
            translatedLabels.push_back(models::translations::tr(category.label));
        }
        const std::string topicString = gdx::str::join(translatedLabels, ", ");
        textButton_->row();
        textButton_->add(components::extensions::toLabel(topicString, gdx::Color::WHITE, 14));
    }

    add(textButton_);

    if (modInfo_.ruleset == nullptr) {
        stateImages_ = nullptr;
    } else {
        stateImages_ = std::make_shared<ModStateImages>();
        add(stateImages_).align(gdx::Align::left);
        updateIndicators();
    }
}

void ModDecoratedButton::updateIndicators() {
    if (stateImages_ != nullptr) {
        stateImages_->update(modInfo_);
    }
}

void ModDecoratedButton::setText(const std::string& text) {
    if (textButton_ != nullptr) {
        textButton_->setText(text);
    }
}

void ModDecoratedButton::setColor(const gdx::Color& color) {
    if (textButton_ != nullptr) {
        textButton_->setColor(color);
    }
}

void ModDecoratedButton::setColor(float r, float g, float b, float a) {
    if (textButton_ != nullptr) {
        textButton_->setColor(r, g, b, a);
    }
}

gdx::Color& ModDecoratedButton::getColor() {
    return textButton_->getColor();
}

const gdx::Color& ModDecoratedButton::getColor() const {
    return textButton_->getColor();
}

void ModDecoratedButton::updateUIData(ModUIData newModUIData) {
    modInfo_ = std::move(newModUIData);
}

} // namespace unciv::ui::screens::modmanager
