#include "unciv/ui/images/ImageAttempter.hpp"

#include <algorithm>
#include <mutex>
#include <utility>

namespace unciv::ui::images {

namespace {

std::mutex& imageAttempterHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

ImageAttempterHooks& imageAttempterHooksSlot() {
    static ImageAttempterHooks hooks;
    return hooks;
}

ImageAttempterHooks currentImageAttempterHooks() {
    std::lock_guard<std::mutex> lock(imageAttempterHooksMutex());
    return imageAttempterHooksSlot();
}

std::string defaultConcatStrings(const std::vector<std::string>& parts) {
    std::size_t totalLength = 0;
    for (const std::string& part : parts) {
        totalLength += part.size();
    }
    std::string out;
    out.reserve(totalLength);
    for (const std::string& part : parts) {
        out.append(part);
    }
    return out;
}

} // namespace

void ImageAttempterHookRegistry::setRuntimeHooks(ImageAttempterHooks hooks) {
    std::lock_guard<std::mutex> lock(imageAttempterHooksMutex());
    imageAttempterHooksSlot() = std::move(hooks);
}

ImageAttempterHooks ImageAttempterHookRegistry::getRuntimeHooks() {
    return currentImageAttempterHooks();
}

void ImageAttempterHookRegistry::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(imageAttempterHooksMutex());
    imageAttempterHooksSlot() = ImageAttempterHooks{};
}

std::vector<std::string> ImageAttempterHookRegistry::buildEraCandidatePaths(
    const view::ForeignCivView& civView,
    const std::string& locationToCheck,
    const std::optional<std::string>& style,
    const components::tilegroups::TileSetStrings& tileSetStrings) {
    const ImageAttempterHooks hooks = currentImageAttempterHooks();
    if (!hooks.getCivViewRuleset || !hooks.getCivViewEraNumber) {
        return {};
    }
    const models::ruleset::Ruleset* rulesetPtr = hooks.getCivViewRuleset(civView);
    if (rulesetPtr == nullptr) {
        return {};
    }
    const int currentEraNumber = hooks.getCivViewEraNumber(civView);
    const std::string tag =
        hooks.getTileSetStringsTag ? hooks.getTileSetStringsTag(tileSetStrings) : std::string("-");

    std::function<std::string(const std::vector<std::string>&)> concatFn;
    if (hooks.getTileSetStringsConcat) {
        concatFn = [&hooks, &tileSetStrings](const std::vector<std::string>& parts) {
            return hooks.getTileSetStringsConcat(tileSetStrings, parts);
        };
    }

    return buildEraCandidatePaths(*rulesetPtr, currentEraNumber, locationToCheck, style, tag,
                                  concatFn);
}

std::vector<std::string> ImageAttempterHookRegistry::buildEraCandidatePaths(
    const models::ruleset::Ruleset& ruleset,
    int currentEraNumber,
    const std::string& locationToCheck,
    const std::optional<std::string>& style,
    std::string_view tag,
    const std::function<std::string(const std::vector<std::string>&)>& concatFn) {
    // Eras in json order, so everything up to and including the civ's current one - newest first.
    std::vector<const models::ruleset::tech::Era*> erasToCheck;
    erasToCheck.reserve(ruleset.eras.size());
    for (const auto& [eraKey, eraObj] : ruleset.eras) {
        (void)eraKey;
        if (eraObj.eraNumber <= currentEraNumber) {
            erasToCheck.push_back(&eraObj);
        }
    }
    std::stable_sort(erasToCheck.begin(), erasToCheck.end(),
                     [](const models::ruleset::tech::Era* lhs,
                        const models::ruleset::tech::Era* rhs) {
                         return lhs->eraNumber > rhs->eraNumber;
                     });

    const std::string tagStr(tag);
    std::vector<std::string> candidates;
    candidates.reserve(erasToCheck.size());
    for (const models::ruleset::tech::Era* eraObj : erasToCheck) {
        std::vector<std::string> parts;
        if (style.has_value()) {
            parts = {locationToCheck, tagStr, *style, tagStr, eraObj->name};
        } else {
            parts = {locationToCheck, tagStr, eraObj->name};
        }
        if (concatFn) {
            candidates.push_back(concatFn(parts));
        } else {
            candidates.push_back(defaultConcatStrings(parts));
        }
    }
    return candidates;
}

} // namespace unciv::ui::images
