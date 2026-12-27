#include "unciv/ui/components/widgets/IconCircleGroup.hpp"

#include <mutex>
#include <utility>

namespace unciv::ui::components::widgets {

namespace {

std::mutex& iconCircleGroupHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

IconCircleGroupHooks& iconCircleGroupHooksSlot() {
    static IconCircleGroupHooks hooks;
    return hooks;
}

} // namespace

void setIconCircleGroupHooks(IconCircleGroupHooks hooks) {
    std::lock_guard<std::mutex> lock(iconCircleGroupHooksMutex());
    iconCircleGroupHooksSlot() = std::move(hooks);
}

IconCircleGroupHooks getIconCircleGroupHooks() {
    std::lock_guard<std::mutex> lock(iconCircleGroupHooksMutex());
    return iconCircleGroupHooksSlot();
}

void resetIconCircleGroupHooks() {
    std::lock_guard<std::mutex> lock(iconCircleGroupHooksMutex());
    iconCircleGroupHooksSlot() = IconCircleGroupHooks{};
}

namespace detail {

std::shared_ptr<gdx::Image> resolveIconCircleImage(const std::string& circleImage) {
    IconCircleGroupHooks hooks = getIconCircleGroupHooks();
    if (hooks.getImage) {
        if (auto image = hooks.getImage(circleImage)) {
            return image;
        }
    }
    auto fallback = std::make_shared<gdx::Image>();
    fallback->setName(circleImage);
    return fallback;
}

} // namespace detail

} // namespace unciv::ui::components::widgets
