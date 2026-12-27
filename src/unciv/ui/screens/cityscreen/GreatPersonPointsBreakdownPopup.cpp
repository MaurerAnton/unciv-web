#include "unciv/ui/screens/cityscreen/GreatPersonPointsBreakdownPopup.hpp"

#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/Constants.hpp"
#include "unciv/GUI.hpp"
#include "unciv/ui/components/extensions/FormattingExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/widgets/ColorMarkupLabel.hpp"
#include "unciv/view/CityView.hpp"

#include <array>
#include <cstddef>
#include <mutex>
#include <utility>

namespace unciv::ui::screens::cityscreen {

namespace {

std::mutex& gppPopupHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

GreatPersonPointsBreakdownPopup::RuntimeHooks& gppPopupHooksSlot() {
    static GreatPersonPointsBreakdownPopup::RuntimeHooks hooks;
    return hooks;
}

gdx::Stage& fallbackGppPopupStage() {
    static gdx::Stage stage;
    return stage;
}

// Mirrors FormattedLine.Companion.headerSizes
constexpr std::array<int, 9> kHeaderSizes = {
    Constants::defaultFontSize, 36, 32, 27, 24, 21, 15, 12, 9};

constexpr float kDefaultLinePadding = 2.5f;
constexpr float kSeparatorTopPadding = 10.0f;
constexpr float kSeparatorBottomPadding = 10.0f;
constexpr float kEmptyLineHeight = 10.0f;
constexpr const char* kGuillemetOpen = "\xC2\xAB";
constexpr const char* kGuillemetClose = "\xC2\xBB";

bool hasExternalProtocol(const std::string& link) {
    return gdx::str::startsWith(link, "https://") ||
           gdx::str::startsWith(link, "http://") ||
           gdx::str::startsWith(link, "mailto:");
}

bool isInternalLink(const std::string& link) {
    return !link.empty() && !hasExternalProtocol(link);
}

} // namespace

void GreatPersonPointsBreakdownPopup::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(gppPopupHooksMutex());
    gppPopupHooksSlot() = std::move(hooks);
}

GreatPersonPointsBreakdownPopup::RuntimeHooks
GreatPersonPointsBreakdownPopup::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(gppPopupHooksMutex());
    return gppPopupHooksSlot();
}

void GreatPersonPointsBreakdownPopup::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(gppPopupHooksMutex());
    gppPopupHooksSlot() = RuntimeHooks{};
}

gdx::Stage& GreatPersonPointsBreakdownPopup::resolveStage(CityScreen& cityScreen) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getStage) {
        if (gdx::Stage* st = hooks.getStage(cityScreen)) {
            return *st;
        }
    }
    return fallbackGppPopupStage();
}

std::string GreatPersonPointsBreakdownPopup::formatEntry(
    const logic::city::GreatPersonPointsBreakdown::Entry& entry,
    bool isPercentage) {
    std::string result = "{" + entry.source + "}: ";
    if (entry.isAllGP) {
        const auto vals = entry.counter.values();
        const int firstVal = vals.empty() ? 0 : vals.front();
        result += components::extensions::toStringSigned(firstVal);
        if (isPercentage) {
            result += "%";
        }
        return result;
    }

    std::vector<std::string> parts;
    parts.reserve(entry.counter.size());
    for (const auto& [gpName, amount] : entry.counter.entries()) {
        std::string part = components::extensions::toStringSigned(amount);
        if (isPercentage) {
            part += "%";
        }
        part += " {";
        part += gpName;
        part += "}";
        parts.push_back(std::move(part));
    }
    result += gdx::str::join(parts, ", ");
    return result;
}

std::string GreatPersonPointsBreakdownPopup::formatEntry(
    const logic::city::GreatPersonPointsBreakdown::Entry& entry,
    bool isPercentage,
    int amount) {
    std::string result = "{" + entry.source + "}: ";
    result += components::extensions::toStringSigned(amount);
    if (isPercentage) {
        result += "%";
    }
    return result;
}

std::shared_ptr<gdx::Table> GreatPersonPointsBreakdownPopup::renderLinesFallback(
    const std::vector<MarkupLine>& lines,
    const std::function<void(const std::string&)>& linkAction) {
    auto table = std::make_shared<gdx::Table>();
    table->defaults().pad(kDefaultLinePadding).align(gdx::Align::left);

    for (const auto& line : lines) {
        if (line.separator) {
            components::extensions::addSeparator(*table, gdx::Color::WHITE, 1, 2.0f)
                .pad(kSeparatorTopPadding, 0.0f, kSeparatorBottomPadding, 0.0f);
            continue;
        }
        if (line.text.empty() && line.link.empty()) {
            table->add().padTop(kEmptyLineHeight).row();
            continue;
        }

        const int fontSize =
            (line.header >= 1 && static_cast<std::size_t>(line.header) < kHeaderSizes.size())
                ? kHeaderSizes[static_cast<std::size_t>(line.header)]
                : Constants::defaultFontSize;

        std::shared_ptr<gdx::Label> label;
        if (line.text.find(kGuillemetOpen) != std::string::npos) {
            label = std::make_shared<components::widgets::ColorMarkupLabel>(
                line.text, fontSize, gdx::Color::WHITE, false);
        } else {
            label = components::extensions::toLabel(
                line.text, gdx::Color::WHITE, fontSize, gdx::Align::left);
        }
        if (line.centered) {
            label->setAlignment(gdx::Align::center);
        }

        if (isInternalLink(line.link) && linkAction) {
            const std::string linkCopy = line.link;
            components::input::onClick(*label, [linkAction, linkCopy]() {
                linkAction(linkCopy);
            });
        }

        table->add(label).align(line.centered ? gdx::Align::center : gdx::Align::left).row();
    }

    return table;
}

GreatPersonPointsBreakdownPopup::GreatPersonPointsBreakdownPopup(
    CityScreen& cityScreen,
    const logic::city::GreatPersonPointsBreakdown& gppBreakdown,
    const std::optional<std::string>& greatPerson,
    bool autoOpen)
    : Popup(resolveStage(cityScreen)) {
    const RuntimeHooks hooks = getRuntimeHooks();
    const view::CityView* cityView =
        hooks.getCityView ? hooks.getCityView(cityScreen) : nullptr;
    const std::string cityName = cityView != nullptr ? cityView->name() : std::string{};

    std::vector<MarkupLine> lines;
    const std::string headerTitle =
        greatPerson.has_value() ? *greatPerson : std::string("Great person points");
    const std::string headerText =
        std::string(kGuillemetOpen) + "GOLD" + kGuillemetClose + "{" + headerTitle + "}" +
        kGuillemetOpen + kGuillemetClose + " ({" + cityName + "})";

    MarkupLine headerLine;
    headerLine.text = headerText;
    headerLine.header = 2;
    headerLine.centered = true;
    lines.push_back(std::move(headerLine));

    MarkupLine sepLine;
    sepLine.separator = true;
    lines.push_back(std::move(sepLine));

    auto addFormattedEntry =
        [&lines, &greatPerson](const logic::city::GreatPersonPointsBreakdown::Entry& entry,
                               bool isPercentage) {
            std::string text;
            if (!greatPerson.has_value()) {
                // Popup shows all GP for a city - resolves counters and shows GP names from keys
                text = formatEntry(entry, isPercentage);
            } else {
                // Popup shows only a specific GP - check counters directly
                const int amount = entry.counter.get(*greatPerson);
                if (amount == 0) {
                    return;
                }
                // Formatter does not need the GP name since the header already identifies it
                text = formatEntry(entry, isPercentage, amount);
            }
            MarkupLine entryLine;
            entryLine.text = std::move(text);
            entryLine.link = entry.pediaLink.value_or("");
            lines.push_back(std::move(entryLine));
        };

    for (const auto& entry : gppBreakdown.basePoints) {
        addFormattedEntry(entry, false);
    }
    for (const auto& entry : gppBreakdown.percentBonuses) {
        addFormattedEntry(entry, true);
    }

    CityScreen* screenPtr = &cityScreen;
    auto linkAction = [screenPtr](const std::string& link) {
        const RuntimeHooks currentHooks = getRuntimeHooks();
        if (currentHooks.openCivilopedia && screenPtr != nullptr) {
            currentHooks.openCivilopedia(*screenPtr, link);
        } else {
            GUI::openCivilopedia(link);
        }
    };

    std::shared_ptr<gdx::Table> rendered =
        hooks.renderMarkupLines ? hooks.renderMarkupLines(lines, linkAction)
                                : renderLinesFallback(lines, linkAction);
    add(std::move(rendered));
    addCloseButton();

    if (autoOpen) {
        open(true);
    }
}

std::shared_ptr<GreatPersonPointsBreakdownPopup> GreatPersonPointsBreakdownPopup::createAndOpen(
    CityScreen& cityScreen,
    const logic::city::GreatPersonPointsBreakdown& gppBreakdown,
    const std::optional<std::string>& greatPerson) {
    auto popup = std::make_shared<GreatPersonPointsBreakdownPopup>(
        cityScreen, gppBreakdown, greatPerson, /*autoOpen=*/false);
    popup->open(true);
    return popup;
}

} // namespace unciv::ui::screens::cityscreen
