#include "unciv/screenreader/ScreenReaderFallback.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/screenreader/SpokenText.hpp"

#include <cctype>
#include <cstddef>
#include <memory>
#include <mutex>
#include <sstream>
#include <string_view>
#include <typeinfo>
#include <utility>

namespace unciv::screenreader {

namespace {

std::mutex& fallbackMutex() {
    static std::mutex m;
    return m;
}

ScreenReaderFallback::RegionNameProvider& regionNameProviderStorage() {
    static ScreenReaderFallback::RegionNameProvider provider;
    return provider;
}

std::string stripImageExtension(const std::string& path) {
    static const char* const kExtensions[] = {".png", ".jpg", ".jpeg", ".webp", ".bmp"};
    for (const char* ext : kExtensions) {
        if (gdx::str::endsWith(path, ext, /*ignoreCase=*/true)) {
            return path.substr(0, path.size() - std::string_view(ext).size());
        }
    }
    return path;
}

std::string describeActorForLog(const gdx::Actor* actor) {
    if (!actor) return "<null>";
    std::ostringstream oss;
    oss << ScreenReaderFallback::extractSimpleClassName(typeid(*actor).name());
    if (!actor->getName().empty()) {
        oss << "(" << actor->getName() << ")";
    }
    return oss.str();
}

} // namespace

void ScreenReaderFallback::setRegionNameProvider(RegionNameProvider provider) {
    std::lock_guard<std::mutex> lock(fallbackMutex());
    regionNameProviderStorage() = std::move(provider);
}

void ScreenReaderFallback::clearRegionNameProvider() {
    std::lock_guard<std::mutex> lock(fallbackMutex());
    regionNameProviderStorage() = nullptr;
}

bool ScreenReaderFallback::isBackgroundImageName(const std::string& name) {
    return gdx::str::contains(name, "circle", /*ignoreCase=*/true) ||
           gdx::str::contains(name, "whiteDot", /*ignoreCase=*/true) ||
           gdx::str::contains(name, "background", /*ignoreCase=*/true) ||
           gdx::str::contains(name, "border", /*ignoreCase=*/true) ||
           gdx::str::contains(name, "frame", /*ignoreCase=*/true) ||
           gdx::str::contains(name, "shadow", /*ignoreCase=*/true);
}

std::string ScreenReaderFallback::splitWords(const std::string& name) {
    std::string out;
    out.reserve(name.size() + 8);
    for (std::size_t i = 0; i < name.size(); ++i) {
        if (i > 0 &&
            name[i - 1] >= 'a' && name[i - 1] <= 'z' &&
            name[i] >= 'A' && name[i] <= 'Z') {
            out.push_back(' ');
        }
        out.push_back(name[i]);
    }
    return out;
}

std::string ScreenReaderFallback::extractSimpleClassName(const std::string& rttiName) {
    if (rttiName.empty()) return {};

    // Handle MSVC names such as "class unciv::ui::screens::SaveGameScreen".
    std::string cleaned = rttiName;
    if (gdx::str::startsWith(cleaned, "class ")) cleaned = cleaned.substr(6);
    else if (gdx::str::startsWith(cleaned, "struct ")) cleaned = cleaned.substr(7);

    if (cleaned.find("::") != std::string::npos) {
        return gdx::str::substringAfterLast(cleaned, "::");
    }
    if (cleaned.find('.') != std::string::npos) {
        return gdx::str::substringAfterLast(cleaned, ".");
    }

    // Handle Itanium C++ ABI mangled names (e.g. "N5unciv2ui14SaveGameScreenE" or "14SaveGameScreen").
    std::size_t pos = 0;
    if (cleaned[0] == 'N') {
        pos = 1;
        std::string lastIdentifier;
        while (pos < cleaned.size() && cleaned[pos] != 'E') {
            if (!std::isdigit(static_cast<unsigned char>(cleaned[pos]))) {
                return cleaned;
            }
            std::size_t len = 0;
            while (pos < cleaned.size() && std::isdigit(static_cast<unsigned char>(cleaned[pos]))) {
                len = len * 10 + static_cast<std::size_t>(cleaned[pos] - '0');
                ++pos;
            }
            if (len == 0 || pos + len > cleaned.size()) {
                return cleaned;
            }
            lastIdentifier = cleaned.substr(pos, len);
            pos += len;
        }
        if (!lastIdentifier.empty()) return lastIdentifier;
    } else if (std::isdigit(static_cast<unsigned char>(cleaned[0]))) {
        std::size_t len = 0;
        while (pos < cleaned.size() && std::isdigit(static_cast<unsigned char>(cleaned[pos]))) {
            len = len * 10 + static_cast<std::size_t>(cleaned[pos] - '0');
            ++pos;
        }
        if (len > 0 && pos + len <= cleaned.size()) {
            return cleaned.substr(pos, len);
        }
    }

    return cleaned;
}

std::optional<std::string> ScreenReaderFallback::label(const gdx::Actor* actor) {
    auto guess = pictureName(actor);
    if (!guess.has_value()) return std::nullopt;
    gdx::Gdx::app().debug(
        "ScreenReaderFallback",
        "No screen reader label for " + describeActorForLog(actor) +
            ", guessed '" + *guess + "' from its picture"
    );
    return guess;
}

std::optional<std::string> ScreenReaderFallback::pictureName(const gdx::Actor* actor) {
    if (!actor) return std::nullopt;

    if (const auto* image = dynamic_cast<const gdx::Image*>(actor)) {
        std::optional<std::string> rawRegionName;
        {
            RegionNameProvider provider;
            {
                std::lock_guard<std::mutex> lock(fallbackMutex());
                provider = regionNameProviderStorage();
            }
            if (provider) {
                rawRegionName = provider(*image);
            }
        }

        if (!rawRegionName.has_value() || rawRegionName->empty()) {
            if (auto drawable = std::dynamic_pointer_cast<gdx::TextureRegionDrawable>(image->getDrawable())) {
                if (auto tex = drawable->getRegion().getTexture()) {
                    if (!tex->path().empty()) {
                        rawRegionName = stripImageExtension(tex->path());
                    }
                }
            }
        }

        if ((!rawRegionName.has_value() || rawRegionName->empty()) && !image->getName().empty()) {
            rawRegionName = stripImageExtension(image->getName());
        }

        if (!rawRegionName.has_value() || rawRegionName->empty()) {
            return std::nullopt;
        }

        std::string name = gdx::str::substringAfterLast(*rawRegionName, "/");
        name = gdx::str::substringAfterLast(name, "\\");
        if (name.empty() || isBackgroundImageName(name)) {
            return std::nullopt;
        }
        return SpokenText::translate(splitWords(name), /*hideIcons=*/true, /*hideStats=*/true);
    }

    if (const auto* group = dynamic_cast<const gdx::Group*>(actor)) {
        for (const auto& child : group->getChildren()) {
            if (auto found = pictureName(child.get())) {
                return found;
            }
        }
    }

    return std::nullopt;
}

std::optional<std::string> ScreenReaderFallback::captionBefore(const gdx::Actor* actor) {
    if (!actor) return std::nullopt;
    const gdx::Group* parent = actor->getParent();
    if (!parent) return std::nullopt;

    const auto& siblings = parent->getChildren();
    std::size_t index = siblings.size();
    for (std::size_t i = 0; i < siblings.size(); ++i) {
        if (siblings[i].get() == actor) {
            index = i;
            break;
        }
    }
    if (index == 0 || index >= siblings.size()) return std::nullopt;

    const auto* labelActor = dynamic_cast<const gdx::Label*>(siblings[index - 1].get());
    if (!labelActor) return std::nullopt;

    std::string caption = SpokenText::removeMarkup(labelActor->getText());
    while (!caption.empty() && caption.back() == ':') {
        caption.pop_back();
    }
    if (caption.empty()) return std::nullopt;

    gdx::Gdx::app().debug(
        "ScreenReaderFallback",
        "No screen reader label for " + describeActorForLog(actor) +
            ", guessed '" + caption + "' from the text before it"
    );
    return caption;
}

std::string ScreenReaderFallback::screenTitle(const std::string& screenClassName) {
    const std::string simple = extractSimpleClassName(screenClassName);
    const std::string trimmed = gdx::str::removeSuffix(simple, "Screen");
    const std::string words = splitWords(trimmed);
    if (words.empty()) {
        return SpokenText::translate("", /*hideIcons=*/true, /*hideStats=*/true);
    }
    const std::string normalized = words.substr(0, 1) + gdx::str::toLower(words.substr(1));
    return SpokenText::translate(normalized, /*hideIcons=*/true, /*hideStats=*/true);
}

std::string ScreenReaderFallback::screenTitle(const gdx::Screen& screen) {
    return screenTitle(extractSimpleClassName(typeid(screen).name()));
}

std::string ScreenReaderFallback::screenTitle(const gdx::Stage& stage) {
    if (auto root = stage.getRoot()) {
        if (!root->getName().empty()) {
            return screenTitle(root->getName());
        }
    }
    return screenTitle(std::string{});
}

} // namespace unciv::screenreader
