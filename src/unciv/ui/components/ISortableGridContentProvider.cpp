#include "unciv/ui/components/ISortableGridContentProvider.hpp"

#include "unciv/UncivGame.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/images/ImageGetter.hpp"

#include <mutex>
#include <optional>
#include <utility>

namespace unciv::ui::components {

namespace {

std::mutex& providerStateMutex() {
    static std::mutex mtx;
    return mtx;
}

ISortableGridContentProviderCompanion::RuntimeHooks& providerHooksSlot() {
    static ISortableGridContentProviderCompanion::RuntimeHooks hooks;
    return hooks;
}

std::optional<models::metadata::LocaleCollator>& collatorCacheSlot() {
    static std::optional<models::metadata::LocaleCollator> cached = std::nullopt;
    return cached;
}

} // namespace

const models::metadata::LocaleCollator& ISortableGridContentProviderCompanion::collator() {
    std::lock_guard<std::mutex> lock(providerStateMutex());
    auto& cached = collatorCacheSlot();
    if (!cached.has_value()) {
        if (UncivGame::isCurrentInitialized()) {
            cached.emplace(UncivGame::current().settings.getCollatorFromLocale());
        } else {
            cached.emplace(models::metadata::LocaleCollator());
        }
    }
    return *cached;
}

void ISortableGridContentProviderCompanion::resetCollatorCache() {
    std::lock_guard<std::mutex> lock(providerStateMutex());
    collatorCacheSlot().reset();
}

std::shared_ptr<gdx::Group> ISortableGridContentProviderCompanion::getCircledIcon(
    const std::string& path,
    float iconSize,
    const gdx::Color& circleColor) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getCircledIcon) {
        return hooks.getCircledIcon(path, iconSize, circleColor);
    }

    auto image = images::ImageGetter::getImage(path);
    if (image) {
        image->setColor(images::ImageGetter::charcoal());
    }
    return extensions::surroundWithCircle(image, iconSize, true, circleColor);
}

std::shared_ptr<gdx::Label> ISortableGridContentProviderCompanion::toCenteredLabel(int value) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.intToCenteredLabel) {
        return hooks.intToCenteredLabel(value);
    }

    auto label = extensions::toLabel(value);
    if (label) {
        label->setAlignment(gdx::Align::center);
    }
    return label;
}

void ISortableGridContentProviderCompanion::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(providerStateMutex());
    providerHooksSlot() = std::move(hooks);
}

ISortableGridContentProviderCompanion::RuntimeHooks
ISortableGridContentProviderCompanion::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(providerStateMutex());
    return providerHooksSlot();
}

void ISortableGridContentProviderCompanion::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(providerStateMutex());
    providerHooksSlot() = RuntimeHooks{};
}

std::shared_ptr<gdx::Label> toCenteredLabel(int value) {
    return ISortableGridContentProviderCompanion::toCenteredLabel(value);
}

} // namespace unciv::ui::components
