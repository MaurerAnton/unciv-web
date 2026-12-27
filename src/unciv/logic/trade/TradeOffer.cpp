#include "unciv/logic/trade/TradeOffer.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"

#include <cstdint>
#include <mutex>
#include <ostream>
#include <utility>

namespace unciv::logic::trade {

namespace {

// Canonical string constants mirroring com.unciv.Constants.
constexpr std::string_view kConstPeaceTreaty = "Peace Treaty";
constexpr std::string_view kConstResearchAgreement = "Research Agreement";

// UTF-8 font icon glyphs mirroring com.unciv.ui.components.fonts.Fonts:
//   Fonts.gold = U+00A4 (currency sign), Fonts.turn = U+23F3 (hourglass).
constexpr const char* kFontsGoldGlyph = "\xC2\xA4";
constexpr const char* kFontsTurnGlyph = "\xE2\x8F\xB3";

std::mutex& tradeOfferHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

TradeOffer::RuntimeHooks& tradeOfferHooksSlot() {
    static TradeOffer::RuntimeHooks hooks;
    return hooks;
}

TradeOffer::RuntimeHooks currentTradeOfferHooks() {
    std::lock_guard<std::mutex> lock(tradeOfferHooksMutex());
    return tradeOfferHooksSlot();
}

int parseJsonInt(const nlohmann::json& elem, int fallback) {
    const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(elem);
    if (unwrapped.is_number_integer()) {
        return unwrapped.get<int>();
    }
    if (unwrapped.is_number_unsigned()) {
        return static_cast<int>(unwrapped.get<std::uint64_t>());
    }
    if (unwrapped.is_number_float()) {
        return static_cast<int>(unwrapped.get<double>());
    }
    if (unwrapped.is_string()) {
        if (const auto parsed = gdx::str::toIntOrNull(unwrapped.get_ref<const std::string&>())) {
            return *parsed;
        }
    }
    return fallback;
}

std::string parseJsonString(const nlohmann::json& elem) {
    const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(elem);
    if (unwrapped.is_string()) {
        return unwrapped.get<std::string>();
    }
    if (unwrapped.is_null()) {
        return {};
    }
    return unwrapped.dump();
}

} // namespace

TradeOffer::TradeOffer(std::string nameValue,
                       TradeOfferType typeValue,
                       int amountValue,
                       int durationValue)
    : name(std::move(nameValue)),
      type(typeValue),
      amount(amountValue),
      duration(durationValue) {}

TradeOffer::TradeOffer(std::string nameValue,
                       TradeOfferType typeValue,
                       int amountValue,
                       const models::ruleset::Speed& speed)
    : name(std::move(nameValue)),
      type(typeValue),
      amount(amountValue),
      duration(-1) {
    duration = computeDuration(name, type, speed);
}

TradeOffer::TradeOffer(std::string nameValue,
                       TradeOfferType typeValue,
                       const models::ruleset::Speed& speed)
    : TradeOffer(std::move(nameValue), typeValue, 1, speed) {}

int TradeOffer::computeDuration(std::string_view nameValue,
                                TradeOfferType typeValue,
                                const models::ruleset::Speed& speed) noexcept {
    if (TradeOfferTypeUtil::isImmediate(typeValue)) {
        return -1; // -1 for offers that are immediate (e.g. gold transfer)
    }
    if (nameValue == kConstPeaceTreaty || typeValue == TradeOfferType::PeaceProposal) {
        return speed.peaceDealDuration;
    }
    return speed.dealDuration;
}

bool TradeOffer::equals(const TradeOffer& offer) const noexcept {
    return offer.name == name &&
           offer.type == type &&
           offer.amount == amount;
}

bool TradeOffer::operator==(const TradeOffer& other) const noexcept {
    return name == other.name &&
           type == other.type &&
           amount == other.amount &&
           duration == other.duration;
}

std::int32_t TradeOffer::hashCode() const noexcept {
    std::uint32_t result = static_cast<std::uint32_t>(
        models::ruleset::unique::GameContext::javaStringHashCode(name));
    result = result * 31u + static_cast<std::uint32_t>(TradeOfferTypeUtil::ordinal(type));
    result = result * 31u + static_cast<std::uint32_t>(amount);
    result = result * 31u + static_cast<std::uint32_t>(duration);
    return static_cast<std::int32_t>(result);
}

std::string TradeOffer::getOfferText(int untradable) const {
    std::string rawText;
    switch (type) {
        case TradeOfferType::WarDeclaration:
            rawText = "Declare war on [" + name + "]";
            break;
        case TradeOfferType::PeaceProposal:
            rawText = "Make peace with [" + name + "]";
            break;
        case TradeOfferType::Introduction:
            rawText = "Introduction to [" + name + "]";
            break;
        case TradeOfferType::City: {
            std::optional<CityDisplayInfo> city;
            if (const auto hooks = currentTradeOfferHooks(); hooks.findCityById) {
                city = hooks.findCityById(name);
            }
            if (city.has_value()) {
                rawText = "{" + city->name + "} (" + std::to_string(city->population) + ")";
            } else {
                rawText = "Non-existent city";
            }
            break;
        }
        default:
            rawText = name;
            break;
    }

    std::string offerText = models::translations::tr(rawText, /*hideIcons=*/true);

    const TradeTypeNumberType numType = TradeOfferTypeUtil::numberType(type);
    if (numType == TradeTypeNumberType::Simple || numType == TradeTypeNumberType::Gold) {
        offerText += " (" + std::to_string(amount) + ")";
    } else if (name == kConstResearchAgreement) {
        offerText += " (-" + std::to_string(amount) + kFontsGoldGlyph + ")";
    }

    if (duration > 0) {
        offerText += "\n" + std::to_string(duration) + kFontsTurnGlyph;
    }

    if (untradable == 1) {
        offerText += "\n" + models::translations::tr(
                                "+[" + std::to_string(untradable) + "] untradable copy");
    } else if (untradable > 1) {
        offerText += "\n" + models::translations::tr(
                                "+[" + std::to_string(untradable) + "] untradable copies");
    }

    return offerText;
}

TradeOffer TradeOffer::copy() const {
    return TradeOffer(*this);
}

TradeOffer TradeOffer::copy(std::optional<std::string> newName,
                            std::optional<TradeOfferType> newType,
                            std::optional<int> newAmount,
                            std::optional<int> newDuration) const {
    return TradeOffer(newName.has_value() ? std::move(*newName) : name,
                      newType.value_or(type),
                      newAmount.value_or(amount),
                      newDuration.value_or(duration));
}

TradeOffer TradeOffer::copyWithAmount(int newAmount) const {
    return TradeOffer(name, type, newAmount, duration);
}

TradeOffer TradeOffer::copyWithDuration(int newDuration) const {
    return TradeOffer(name, type, amount, newDuration);
}

std::string TradeOffer::toString() const {
    return "TradeOffer(name=" + name +
           ", type=" + TradeOfferTypeUtil::name(type) +
           ", amount=" + std::to_string(amount) +
           ", duration=" + std::to_string(duration) + ")";
}

nlohmann::json TradeOffer::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    if (!name.empty()) {
        j["name"] = name;
    }
    if (type != TradeOfferType::Gold) {
        j["type"] = TradeOfferTypeUtil::name(type);
    }
    if (amount != 1) {
        j["amount"] = amount;
    }
    if (duration != -1) {
        j["duration"] = duration;
    }
    return j;
}

void TradeOffer::loadFromJson(const nlohmann::json& j) {
    name.clear();
    type = TradeOfferType::Gold;
    amount = 1;
    duration = -1;

    const nlohmann::json& obj = unciv::json::detail::unwrapGdxValue(j);
    if (!obj.is_object()) {
        return;
    }

    if (const auto it = obj.find("name"); it != obj.end() && !it->is_null()) {
        name = parseJsonString(*it);
    }
    if (const auto it = obj.find("type"); it != obj.end() && !it->is_null()) {
        const std::string rawType = parseJsonString(*it);
        if (const auto parsed = TradeOfferTypeUtil::safeValueOf(rawType)) {
            type = *parsed;
        }
    }
    if (const auto it = obj.find("amount"); it != obj.end() && !it->is_null()) {
        amount = parseJsonInt(*it, 1);
    }
    if (const auto it = obj.find("duration"); it != obj.end() && !it->is_null()) {
        duration = parseJsonInt(*it, -1);
    }
}

TradeOffer TradeOffer::fromJson(const nlohmann::json& j) {
    TradeOffer offer;
    offer.loadFromJson(j);
    return offer;
}

void TradeOffer::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(tradeOfferHooksMutex());
    tradeOfferHooksSlot() = std::move(hooks);
}

TradeOffer::RuntimeHooks TradeOffer::getRuntimeHooks() {
    return currentTradeOfferHooks();
}

void TradeOffer::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(tradeOfferHooksMutex());
    tradeOfferHooksSlot() = RuntimeHooks{};
}

std::ostream& operator<<(std::ostream& os, const TradeOffer& offer) {
    return os << offer.toString();
}

void to_json(nlohmann::json& j, const TradeOffer& offer) {
    j = offer.toJson();
}

void from_json(const nlohmann::json& j, TradeOffer& offer) {
    offer.loadFromJson(j);
}

} // namespace unciv::logic::trade
