#include "unciv/ui/popups/options/MultiplayerSelectBoxHelpers.hpp"

#include <chrono>
#include <functional>
#include <utility>

namespace unciv::ui::popups::options {

MultiplayerSelectBoxHelpers::UncivSoundLabeled::UncivSoundLabeled(std::string itemLabel,
                                                                  models::UncivSound itemValue)
    : SelectItem<models::UncivSound>(std::move(itemLabel), std::move(itemValue)) {}

MultiplayerSelectBoxHelpers::UncivSoundLabeled::UncivSoundLabeled(
    const std::pair<std::string, std::string>& entry)
    : SelectItem<models::UncivSound>(entry.second, models::UncivSound(entry.first)) {}

std::size_t MultiplayerSelectBoxHelpers::UncivSoundLabeled::hashCode() const noexcept {
    return std::hash<models::UncivSound>{}(value);
}

MultiplayerSelectBoxHelpers::UncivSoundProxy::UncivSoundProxy(
    MutableProperty<models::UncivSound> property)
    : property_(std::move(property)) {}

MultiplayerSelectBoxHelpers::UncivSoundProxy::UncivSoundProxy(models::UncivSound& soundField)
    : property_(soundField) {}

MultiplayerSelectBoxHelpers::UncivSoundProxy::UncivSoundProxy(
    models::metadata::GameSettings::GameSettingsMultiplayer::SoundSetting& settingField)
    : property_(
          [&settingField]() -> models::UncivSound {
              return models::UncivSound(settingField.fileName);
          },
          [&settingField](const models::UncivSound& sound) {
              settingField.fileName = sound.fileName;
          }) {}

MultiplayerSelectBoxHelpers::UncivSoundLabeled
MultiplayerSelectBoxHelpers::UncivSoundProxy::getValue() const {
    // Pretty label is unnecessary here since equality compares by sound value only.
    return UncivSoundLabeled("", property_.get());
}

void MultiplayerSelectBoxHelpers::UncivSoundProxy::setValue(const UncivSoundLabeled& newValue) {
    property_.set(newValue.value);
}

MutableProperty<MultiplayerSelectBoxHelpers::UncivSoundLabeled>
MultiplayerSelectBoxHelpers::UncivSoundProxy::asProperty() {
    auto prop = property_;
    return MutableProperty<UncivSoundLabeled>(
        [prop]() -> UncivSoundLabeled { return UncivSoundLabeled("", prop.get()); },
        [prop](const UncivSoundLabeled& newValue) { prop.set(newValue.value); });
}

MultiplayerSelectBoxHelpers::DurationItem::DurationItem(std::string itemLabel,
                                                        gdx::Duration itemValue)
    : SelectItem<gdx::Duration>(std::move(itemLabel), itemValue) {}

MultiplayerSelectBoxHelpers::DurationItem::DurationItem(gdx::Duration duration)
    : SelectItem<gdx::Duration>(components::extensions::formatDuration(duration), duration) {}

std::size_t MultiplayerSelectBoxHelpers::DurationItem::hashCode() const noexcept {
    return std::hash<std::int64_t>{}(static_cast<std::int64_t>(value.count()));
}

gdx::Duration MultiplayerSelectBoxHelpers::durationOf(std::int64_t amount,
                                                      components::extensions::ChronoUnit unit) {
    using components::extensions::ChronoUnit;
    switch (unit) {
        case ChronoUnit::Seconds:
            return std::chrono::duration_cast<gdx::Duration>(std::chrono::seconds(amount));
        case ChronoUnit::Minutes:
            return std::chrono::duration_cast<gdx::Duration>(std::chrono::minutes(amount));
        case ChronoUnit::Hours:
            return std::chrono::duration_cast<gdx::Duration>(std::chrono::hours(amount));
        case ChronoUnit::Days:
            return std::chrono::duration_cast<gdx::Duration>(std::chrono::hours(amount * 24));
    }
    return std::chrono::duration_cast<gdx::Duration>(std::chrono::seconds(amount));
}

std::vector<MultiplayerSelectBoxHelpers::DurationItem>
MultiplayerSelectBoxHelpers::createRefreshOptions(
    components::extensions::ChronoUnit unit,
    std::initializer_list<std::int64_t> options) const {
    std::vector<DurationItem> result;
    result.reserve(options.size());
    for (const std::int64_t opt : options) {
        result.emplace_back(durationOf(opt, unit));
    }
    return result;
}

std::vector<MultiplayerSelectBoxHelpers::DurationItem>
MultiplayerSelectBoxHelpers::createRefreshOptions(
    components::extensions::ChronoUnit unit,
    const std::vector<std::int64_t>& options) const {
    std::vector<DurationItem> result;
    result.reserve(options.size());
    for (const std::int64_t opt : options) {
        result.emplace_back(durationOf(opt, unit));
    }
    return result;
}

MultiplayerSelectBoxHelpers::RefreshSelectOptions::RefreshSelectOptions(
    MutableProperty<gdx::Duration> property,
    const std::vector<DurationItem>& extraCustomServerOptions,
    const std::vector<DurationItem>& dropboxOptions)
    : property_(std::move(property)), dropboxItems_(dropboxOptions) {
    customServerItems_.reserve(extraCustomServerOptions.size() + dropboxOptions.size());
    customServerItems_.insert(customServerItems_.end(),
                              extraCustomServerOptions.begin(),
                              extraCustomServerOptions.end());
    customServerItems_.insert(customServerItems_.end(),
                              dropboxOptions.begin(),
                              dropboxOptions.end());
}

MultiplayerSelectBoxHelpers::RefreshSelectOptions::RefreshSelectOptions(
    gdx::Duration& durationField,
    const std::vector<DurationItem>& extraCustomServerOptions,
    const std::vector<DurationItem>& dropboxOptions)
    : RefreshSelectOptions(MutableProperty<gdx::Duration>(durationField),
                           extraCustomServerOptions,
                           dropboxOptions) {}

MultiplayerSelectBoxHelpers::DurationItem
MultiplayerSelectBoxHelpers::RefreshSelectOptions::getValue() const {
    return DurationItem(property_.get());
}

void MultiplayerSelectBoxHelpers::RefreshSelectOptions::setValue(const DurationItem& newValue) {
    property_.set(newValue.value);
}

MutableProperty<MultiplayerSelectBoxHelpers::DurationItem>
MultiplayerSelectBoxHelpers::RefreshSelectOptions::asProperty() {
    auto prop = property_;
    return MutableProperty<DurationItem>(
        [prop]() -> DurationItem { return DurationItem(prop.get()); },
        [prop](const DurationItem& newValue) { prop.set(newValue.value); });
}

const std::vector<MultiplayerSelectBoxHelpers::DurationItem>&
MultiplayerSelectBoxHelpers::RefreshSelectOptions::getItems(bool isCustomServer) const {
    return isCustomServer ? customServerItems_ : dropboxItems_;
}

void MultiplayerSelectBoxHelpers::RefreshSelectOptions::update(bool isCustomServer) {
    if (!selectBox) {
        return;
    }
    const auto& newItems = getItems(isCustomServer);
    if (selectBox->getItems().size() == newItems.size()) {
        return;
    }
    const auto prev = selectBox->getSelected();
    selectBox->setItems(newItems);
    if (prev.has_value()) {
        selectBox->setSelected(*prev);
    }
}

} // namespace unciv::ui::popups::options
