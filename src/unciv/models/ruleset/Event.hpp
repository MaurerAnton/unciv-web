#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/RulesetObject.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset {

/**
 * A selectable option within an [Event], carrying display text, optional keyboard shortcut,
 * Civilopedia markup, and triggerable uniques.
 *
 * Mirrors `com.unciv.models.ruleset.EventChoice : ICivilopediaText, RulesetObject()` 1:1.
 */
class EventChoice : public RulesetObject {
public:
    /**
     * Optional runtime callbacks decoupling `EventChoice::triggerChoice` from
     * `UniqueTriggerActivation::triggerUnique`.
     */
    struct RuntimeHooks {
        /** Mirrors `UniqueTriggerActivation.triggerUnique(unique, civ, unit = unit)`. */
        std::function<bool(const unique::Unique& unique,
                           logic::civilization::Civilization& civ,
                           logic::map::mapunit::MapUnit* unit)>
            triggerUnique;
    };

    /** Button/choice text shown to the player (`var text = ""`). */
    std::string text;

    /**
     * Keyboard shortcut string - not user-rebindable, mod control only.
     * Parsed by `KeyCharAndCode.parse`, so Gdx key names are supported (`val keyShortcut = ""`).
     */
    std::string keyShortcut;

    EventChoice() = default;
    explicit EventChoice(std::string nameValue);
    EventChoice(const EventChoice&) = default;
    EventChoice& operator=(const EventChoice&) = default;
    EventChoice(EventChoice&&) noexcept = default;
    EventChoice& operator=(EventChoice&&) noexcept = default;
    ~EventChoice() override = default;

    /** Mirrors `override fun getUniqueTarget() = UniqueTarget.EventChoice`. */
    unique::UniqueTarget getUniqueTarget() const override;

    /** Mirrors `override fun makeLink() = ""`. */
    std::string makeLink() const override;

    /**
     * Executes all triggerable uniques on this choice whose conditionals apply in
     * `GameContext(civ, unit = unit)`, repeating each by `unique.getUniqueMultiplier(gameContext)`.
     * Mirrors `fun triggerChoice(civ: Civilization, unit: MapUnit? = null): Boolean`.
     */
    bool triggerChoice(logic::civilization::Civilization& civ,
                       logic::map::mapunit::MapUnit* unit = nullptr) const;

    EventChoice clone() const;

    bool equals(const EventChoice& other) const;
    bool operator==(const EventChoice& other) const { return equals(other); }
    bool operator!=(const EventChoice& other) const { return !equals(other); }

    nlohmann::json toJson() const override;
    void writeToJson(nlohmann::json& j) const override;
    void loadFromJson(const nlohmann::json& j) override;
    static EventChoice fromJson(const nlohmann::json& j);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();
};

void to_json(nlohmann::json& j, const EventChoice& choice);
void from_json(const nlohmann::json& j, EventChoice& choice);

/**
 * Ruleset event definition loaded from `Events.json`, containing presentation mode,
 * flavor text, availability uniques, and selectable [EventChoice] entries.
 *
 * Mirrors `com.unciv.models.ruleset.Event : RulesetObject()` 1:1.
 */
class Event : public RulesetObject {
public:
    /**
     * Controls how an Event is shown to the player when triggered.
     * Note: AI civs always behave as `None` (weighted random) for `Alert`/`Floating`.
     * Mirrors `Event.Presentation`.
     */
    enum class Presentation {
        /** No popup. A choice is picked immediately via weighted random and triggered right away. */
        None,
        /** Queues a blocking modal alert popup the player must resolve before continuing. */
        Alert,
        /** Parks the event non-blockingly instead of forcing an immediate modal popup. */
        Floating
    };

    static constexpr std::size_t PRESENTATION_COUNT = 3;

    /** How this event is presented to human players (`val presentation = Presentation.Alert`). */
    Presentation presentation = Presentation::Alert;

    /** Narrative text displayed in the event UI (`var text = ""`). */
    std::string text;

    /** Available choices for this event (`var choices = ArrayList<EventChoice>()`). */
    std::vector<EventChoice> choices;

    Event() = default;
    explicit Event(std::string nameValue);
    Event(const Event&) = default;
    Event& operator=(const Event&) = default;
    Event(Event&&) noexcept = default;
    Event& operator=(Event&&) noexcept = default;
    ~Event() override = default;

    /** Mirrors `override fun getUniqueTarget() = UniqueTarget.Event`. */
    unique::UniqueTarget getUniqueTarget() const override;

    /** Mirrors `override fun makeLink() = "Event/$name"`. */
    std::string makeLink() const override;

    /**
     * Evaluates event and choice availability in [gameContext].
     *
     * @return `std::nullopt` when the event itself is unavailable or when choices exist
     *         but none pass condition checks.
     *         An empty vector is returned when `choices` is empty and the event is available.
     *         If `UniqueType::OnlyFirstAvailableChoiceIsChosen` applies, returns only the
     *         first matching choice.
     *
     * Mirrors `fun getMatchingChoices(gameContext: GameContext): Collection<EventChoice>?`.
     */
    std::optional<std::vector<const EventChoice*>> getMatchingChoices(
        const unique::GameContext& gameContext) const;

    // Presentation enum utilities
    static const std::array<Presentation, PRESENTATION_COUNT>& presentationEntries();
    static const std::string& presentationName(Presentation value);
    static Presentation presentationValueOf(std::string_view presentationName);
    static std::optional<Presentation> presentationSafeValueOf(std::string_view presentationName);
    static bool isValidPresentation(std::string_view presentationName);
    static const gdx::OrderedSet<std::string>& presentationNames();

    Event clone() const;

    bool equals(const Event& other) const;
    bool operator==(const Event& other) const { return equals(other); }
    bool operator!=(const Event& other) const { return !equals(other); }

    nlohmann::json toJson() const override;
    void writeToJson(nlohmann::json& j) const override;
    void loadFromJson(const nlohmann::json& j) override;
    static Event fromJson(const nlohmann::json& j);
};

std::ostream& operator<<(std::ostream& os, Event::Presentation presentation);
void to_json(nlohmann::json& j, Event::Presentation presentation);
void from_json(const nlohmann::json& j, Event::Presentation& presentation);

void to_json(nlohmann::json& j, const Event& event);
void from_json(const nlohmann::json& j, Event& event);

} // namespace unciv::models::ruleset
