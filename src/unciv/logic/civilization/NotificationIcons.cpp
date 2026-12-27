#include "unciv/logic/civilization/NotificationIcons.hpp"

#include "unciv/models/ruleset/Ruleset.hpp"

#include <mutex>
#include <utility>

namespace unciv::logic::civilization {

namespace {

std::mutex& notificationIconHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

NotificationIcon::RuntimeHooks& notificationIconHooksSlot() {
    static NotificationIcon::RuntimeHooks hooks;
    return hooks;
}

NotificationIcon::RuntimeHooks currentNotificationIconHooks() {
    std::lock_guard<std::mutex> lock(notificationIconHooksMutex());
    return notificationIconHooksSlot();
}

std::shared_ptr<gdx::Actor> makeFallbackIconActor(const std::string& actorName, float iconSize) {
    auto image = std::make_shared<gdx::Image>();
    image->setName(actorName);
    image->setSize(iconSize, iconSize);
    return image;
}

} // namespace

NotificationIcon::IconKind NotificationIcon::resolveIconKind(
    const std::string& icon,
    const models::ruleset::Ruleset& ruleset) {
    if (ruleset.technologies.contains(icon)) {
        return IconKind::Technology;
    }
    if (ruleset.nations.contains(icon)) {
        return IconKind::Nation;
    }
    if (ruleset.units.contains(icon)) {
        return IconKind::Unit;
    }
    if (ruleset.unitPromotions.contains(icon)) {
        return IconKind::Promotion;
    }
    if (ruleset.tileResources.contains(icon)) {
        return IconKind::Resource;
    }
    return IconKind::DirectTexture;
}

std::shared_ptr<gdx::Actor> NotificationIcon::getImage(
    const std::string& icon,
    const models::ruleset::Ruleset& ruleset,
    float iconSize) {
    const RuntimeHooks hooks = currentNotificationIconHooks();

    if (ruleset.technologies.contains(icon)) {
        if (hooks.getTechIconPortrait) {
            return hooks.getTechIconPortrait(icon, iconSize);
        }
        return makeFallbackIconActor("TechPortrait:" + icon, iconSize);
    }
    if (ruleset.nations.contains(icon)) {
        if (hooks.getNationPortrait) {
            return hooks.getNationPortrait(ruleset.nations.at(icon), iconSize);
        }
        return makeFallbackIconActor("NationPortrait:" + icon, iconSize);
    }
    if (ruleset.units.contains(icon)) {
        if (hooks.getUnitIcon) {
            return hooks.getUnitIcon(ruleset.units.at(icon));
        }
        return makeFallbackIconActor("UnitIcon:" + icon, iconSize);
    }
    if (ruleset.unitPromotions.contains(icon)) {
        if (hooks.getPromotionPortrait) {
            return hooks.getPromotionPortrait(icon, iconSize);
        }
        return makeFallbackIconActor("PromotionPortrait:" + icon, iconSize);
    }
    if (ruleset.tileResources.contains(icon)) {
        if (hooks.getResourcePortrait) {
            return hooks.getResourcePortrait(icon, iconSize);
        }
        return makeFallbackIconActor("ResourcePortrait:" + icon, iconSize);
    }

    if (hooks.getImage) {
        return hooks.getImage(icon);
    }
    return makeFallbackIconActor(icon, iconSize);
}

void NotificationIcon::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(notificationIconHooksMutex());
    notificationIconHooksSlot() = std::move(hooks);
}

NotificationIcon::RuntimeHooks NotificationIcon::getRuntimeHooks() {
    return currentNotificationIconHooks();
}

void NotificationIcon::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(notificationIconHooksMutex());
    notificationIconHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::logic::civilization
