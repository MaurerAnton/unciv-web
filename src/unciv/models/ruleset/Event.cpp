#include "unciv/models/ruleset/Event.hpp"

#include <mutex>
#include <ostream>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace unciv::models::ruleset {

namespace {

std::mutex& eventChoiceHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

EventChoice::RuntimeHooks& eventChoiceHooksSlot() {
    static EventChoice::RuntimeHooks hooks;
    return hooks;
}

EventChoice::RuntimeHooks currentEventChoiceHooks() {
    std::lock_guard<std::mutex> lock(eventChoiceHooksMutex());
    return eventChoiceHooksSlot();
}

std::size_t presentationIndex(Event::Presentation value) {
    const int raw = static_cast<int>(value);
    if (raw < 0 || raw >= static_cast<int>(Event::PRESENTATION_COUNT)) {
        throw std::invalid_argument("Invalid Event::Presentation enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<std::string, Event::PRESENTATION_COUNT>& presentationNamesTable() {
    static const std::array<std::string, Event::PRESENTATION_COUNT> kNames = {
        "None",
        "Alert",
        "Floating"
    };
    return kNames;
}

const std::unordered_map<std::string, Event::Presentation>& presentationNameMap() {
    static const std::unordered_map<std::string, Event::Presentation> kMap = {
        {"None", Event::Presentation::None},
        {"Alert", Event::Presentation::Alert},
        {"Floating", Event::Presentation::Floating}
    };
    return kMap;
}

} // namespace

// ============================================================================
// EventChoice
// ============================================================================

EventChoice::EventChoice(std::string nameValue) : RulesetObject(std::move(nameValue)) {}

unique::UniqueTarget EventChoice::getUniqueTarget() const {
    return unique::UniqueTarget::EventChoice;
}

std::string EventChoice::makeLink() const {
    return "";
}

bool EventChoice::triggerChoice(logic::civilization::Civilization& civ,
                                logic::map::mapunit::MapUnit* unit) const {
    bool success = false;
    unique::GameContext::Params params;
    params.civInfo = &civ;
    params.unit = unit;
    const unique::GameContext gameContext(params);

    const auto hooks = currentEventChoiceHooks();
    for (const unique::Unique& unique : uniqueObjects()) {
        if (!unique.isTriggerable || !unique.conditionalsApply(gameContext)) {
            continue;
        }
        const int multiplier = unique.getUniqueMultiplier(gameContext);
        for (int i = 0; i < multiplier; ++i) {
            if (hooks.triggerUnique && hooks.triggerUnique(unique, civ, unit)) {
                success = true;
            }
        }
    }
    return success;
}

EventChoice EventChoice::clone() const {
    return EventChoice(*this);
}

bool EventChoice::equals(const EventChoice& other) const {
    return equalsRulesetObject(other) &&
           text == other.text &&
           keyShortcut == other.keyShortcut;
}

nlohmann::json EventChoice::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    writeToJson(j);
    return j;
}

void EventChoice::writeToJson(nlohmann::json& j) const {
    RulesetObject::writeToJson(j);
    if (!text.empty()) {
        j["text"] = text;
    }
    if (!keyShortcut.empty()) {
        j["keyShortcut"] = keyShortcut;
    }
}

void EventChoice::loadFromJson(const nlohmann::json& j) {
    RulesetObject::loadFromJson(j);
    text.clear();
    keyShortcut.clear();

    if (!j.is_object()) {
        return;
    }

    if (const auto it = j.find("text"); it != j.end() && it->is_string()) {
        text = it->get<std::string>();
    }
    if (const auto it = j.find("keyShortcut"); it != j.end() && it->is_string()) {
        keyShortcut = it->get<std::string>();
    }
}

EventChoice EventChoice::fromJson(const nlohmann::json& j) {
    EventChoice result;
    result.loadFromJson(j);
    return result;
}

void EventChoice::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(eventChoiceHooksMutex());
    eventChoiceHooksSlot() = std::move(hooks);
}

EventChoice::RuntimeHooks EventChoice::getRuntimeHooks() {
    return currentEventChoiceHooks();
}

void EventChoice::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(eventChoiceHooksMutex());
    eventChoiceHooksSlot() = RuntimeHooks{};
}

void to_json(nlohmann::json& j, const EventChoice& choice) {
    j = choice.toJson();
}

void from_json(const nlohmann::json& j, EventChoice& choice) {
    choice.loadFromJson(j);
}

// ============================================================================
// Event
// ============================================================================

Event::Event(std::string nameValue) : RulesetObject(std::move(nameValue)) {}

unique::UniqueTarget Event::getUniqueTarget() const {
    return unique::UniqueTarget::Event;
}

std::string Event::makeLink() const {
    return "Event/" + name;
}

std::optional<std::vector<const EventChoice*>> Event::getMatchingChoices(
    const unique::GameContext& gameContext) const {
    if (!isAvailable(gameContext)) {
        return std::nullopt;
    }
    if (choices.empty()) {
        return std::vector<const EventChoice*>{};
    }

    std::vector<const EventChoice*> matchingChoices;
    matchingChoices.reserve(choices.size());
    for (const EventChoice& choice : choices) {
        if (choice.isAvailable(gameContext)) {
            matchingChoices.push_back(&choice);
        }
    }
    if (matchingChoices.empty()) {
        return std::nullopt;
    }

    if (hasUnique(unique::UniqueType::OnlyFirstAvailableChoiceIsChosen, gameContext)) {
        return std::vector<const EventChoice*>{matchingChoices.front()};
    }
    return matchingChoices;
}

const std::array<Event::Presentation, Event::PRESENTATION_COUNT>& Event::presentationEntries() {
    static const std::array<Presentation, PRESENTATION_COUNT> kEntries = {
        Presentation::None,
        Presentation::Alert,
        Presentation::Floating
    };
    return kEntries;
}

const std::string& Event::presentationName(Presentation value) {
    return presentationNamesTable()[presentationIndex(value)];
}

Event::Presentation Event::presentationValueOf(std::string_view presentationNameValue) {
    const auto parsed = presentationSafeValueOf(presentationNameValue);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant unciv::models::ruleset::Event::Presentation." +
            std::string(presentationNameValue));
    }
    return *parsed;
}

std::optional<Event::Presentation> Event::presentationSafeValueOf(
    std::string_view presentationNameValue) {
    const auto& map = presentationNameMap();
    const auto it = map.find(std::string(presentationNameValue));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool Event::isValidPresentation(std::string_view presentationNameValue) {
    return presentationSafeValueOf(presentationNameValue).has_value();
}

const gdx::OrderedSet<std::string>& Event::presentationNames() {
    static const gdx::OrderedSet<std::string> kNames = {
        "None",
        "Alert",
        "Floating"
    };
    return kNames;
}

Event Event::clone() const {
    return Event(*this);
}

bool Event::equals(const Event& other) const {
    return equalsRulesetObject(other) &&
           presentation == other.presentation &&
           text == other.text &&
           choices == other.choices;
}

nlohmann::json Event::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    writeToJson(j);
    return j;
}

void Event::writeToJson(nlohmann::json& j) const {
    RulesetObject::writeToJson(j);
    if (presentation != Presentation::Alert) {
        j["presentation"] = presentationName(presentation);
    }
    if (!text.empty()) {
        j["text"] = text;
    }
    if (!choices.empty()) {
        nlohmann::json arr = nlohmann::json::array();
        for (const EventChoice& choice : choices) {
            arr.push_back(choice.toJson());
        }
        j["choices"] = std::move(arr);
    }
}

void Event::loadFromJson(const nlohmann::json& j) {
    RulesetObject::loadFromJson(j);
    presentation = Presentation::Alert;
    text.clear();
    choices.clear();

    if (!j.is_object()) {
        return;
    }

    if (const auto it = j.find("presentation"); it != j.end() && it->is_string()) {
        presentation = presentationValueOf(it->get<std::string>());
    }
    if (const auto it = j.find("text"); it != j.end() && it->is_string()) {
        text = it->get<std::string>();
    }
    if (const auto it = j.find("choices"); it != j.end() && it->is_array()) {
        choices.reserve(it->size());
        for (const auto& elem : *it) {
            choices.push_back(EventChoice::fromJson(elem));
        }
    }
}

Event Event::fromJson(const nlohmann::json& j) {
    Event result;
    result.loadFromJson(j);
    return result;
}

std::ostream& operator<<(std::ostream& os, Event::Presentation presentation) {
    return os << Event::presentationName(presentation);
}

void to_json(nlohmann::json& j, Event::Presentation presentation) {
    j = Event::presentationName(presentation);
}

void from_json(const nlohmann::json& j, Event::Presentation& presentation) {
    if (!j.is_string()) {
        throw std::invalid_argument("Expected JSON string for Event::Presentation");
    }
    presentation = Event::presentationValueOf(j.get<std::string>());
}

void to_json(nlohmann::json& j, const Event& event) {
    j = event.toJson();
}

void from_json(const nlohmann::json& j, Event& event) {
    event.loadFromJson(j);
}

} // namespace unciv::models::ruleset
