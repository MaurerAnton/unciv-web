#pragma once

#include "gdx/KotlinCompat.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerExecutors.hpp"

#include <array>
#include <cstddef>
#include <iosfwd>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::logic::civilization {

/**
 * UI grouping for [Notification] items; within a category the most recent
 * notification is shown on top.
 *
 * Mirrors `com.unciv.logic.civilization.Notification.NotificationCategory`
 * and top-level `typealias NotificationCategory = Notification.NotificationCategory` 1:1.
 */
enum class NotificationCategory {
    General,
    Trade,
    Diplomacy,
    Production,
    Units,
    War,
    Religion,
    Espionage,
    Cities
};

inline constexpr std::size_t NOTIFICATION_CATEGORY_COUNT = 9;

/**
 * Companion utilities, lookup helpers, trigger-category bridges, and JSON serialization
 * for [NotificationCategory].
 */
class NotificationCategoryUtil {
public:
    static const std::array<NotificationCategory, NOTIFICATION_CATEGORY_COUNT>& entries();
    static const std::array<NotificationCategory, NOTIFICATION_CATEGORY_COUNT>& values();

    static const std::string& name(NotificationCategory category);
    static int ordinal(NotificationCategory category);

    static NotificationCategory valueOf(std::string_view categoryName);
    static std::optional<NotificationCategory> safeValueOf(std::string_view categoryName);
    static bool isValid(std::string_view categoryName);
    static const gdx::OrderedSet<std::string>& names();

    /** Bridges to `models::ruleset::unique::TriggerNotificationCategory`. */
    static models::ruleset::unique::TriggerNotificationCategory toTriggerCategory(
        NotificationCategory category) noexcept;

    /** Bridges from `models::ruleset::unique::TriggerNotificationCategory`. */
    static NotificationCategory fromTriggerCategory(
        models::ruleset::unique::TriggerNotificationCategory category) noexcept;

    static nlohmann::json toJson(NotificationCategory category);
    static NotificationCategory fromJson(const nlohmann::json& j);
};

const std::string& notificationCategoryName(NotificationCategory category);
int notificationCategoryOrdinal(NotificationCategory category);
NotificationCategory notificationCategoryValueOf(std::string_view categoryName);
std::optional<NotificationCategory> notificationCategorySafeValueOf(std::string_view categoryName);

std::ostream& operator<<(std::ostream& os, NotificationCategory category);
void to_json(nlohmann::json& j, NotificationCategory category);
void from_json(const nlohmann::json& j, NotificationCategory& category);

/**
 * Represents an in-game notification displayed in the notification sidebar with icons
 * and round-robin clickable actions.
 *
 * Mirrors `com.unciv.logic.civilization.Notification : IsPartOfGameInfoSerialization, Json.Serializable` 1:1.
 */
class Notification : public json::JsonSerializable {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    /** Nested alias matching Kotlin's `Notification.NotificationCategory`. */
    using NotificationCategory = unciv::logic::civilization::NotificationCategory;

    Notification() = default;

    Notification(std::string text,
                 std::vector<std::string> notificationIcons,
                 std::vector<std::shared_ptr<NotificationAction>> actions = {},
                 NotificationCategory category = NotificationCategory::General);

    Notification(const Notification& other);
    Notification& operator=(const Notification& other);
    Notification(Notification&& other) noexcept = default;
    Notification& operator=(Notification&& other) noexcept = default;
    ~Notification() override = default;

    /** Deep-clones this notification (resetting the transient round-robin index). */
    Notification clone() const;

    // --- Accessors mirroring Kotlin's `var ... private set` properties ---

    /** Category - UI grouping, within a Category the most recent Notification is shown on top. */
    NotificationCategory category() const noexcept { return category_; }
    NotificationCategory getCategory() const noexcept { return category_; }

    /** The notification text, untranslated - will be translated on the fly. */
    const std::string& text() const noexcept { return text_; }
    const std::string& getText() const noexcept { return text_; }

    /** Icons to be shown. */
    const std::vector<std::string>& icons() const noexcept { return icons_; }
    std::vector<std::string>& icons() noexcept { return icons_; }
    const std::vector<std::string>& getIcons() const noexcept { return icons_; }

    /** Actions on clicking a Notification - activated round-robin style. */
    const std::vector<std::shared_ptr<NotificationAction>>& actions() const noexcept {
        return actions_;
    }
    std::vector<std::shared_ptr<NotificationAction>>& actions() noexcept { return actions_; }
    const std::vector<std::shared_ptr<NotificationAction>>& getActions() const noexcept {
        return actions_;
    }

    /** Current transient round-robin cursor index. */
    int getRoundRobinIndex() const noexcept { return index_; }

    // --- Behavior ---

    /** Adds all notification icons in reverse order to [table] with [iconSize] and 5f right padding. */
    void addNotificationIconsTo(gdx::Table& table,
                                const models::ruleset::Ruleset& ruleset,
                                float iconSize) const;

    /** Executes the current round-robin action and advances the round-robin index. */
    void execute(ui::screens::worldscreen::WorldScreen& worldScreen);

    /** Resets the round-robin activation cursor back to 0. */
    void resetExecuteRoundRobin() noexcept { index_ = 0; }

    // --- Custom Json.Serializable implementation ---

    /**
     * Serializes non-default fields in the exact Unciv format:
     * ```json
     * {
     *   "category": "Production",
     *   "text": "[Nobel Foundation] has been built in [Stockholm]",
     *   "icons": ["BuildingIcons/Nobel Foundation"],
     *   "actions": [
     *     {"LocationAction": {"location": {"x": 9, "y": 3}}},
     *     {"CivilopediaAction": {"link": "Wonder/Nobel Foundation"}},
     *     {"CityAction": {"city": {"x": 9, "y": 3}}}
     *   ]
     * }
     * ```
     */
    void write(json::UncivJson& json) const override;
    void read(const json::UncivJson& json, const nlohmann::json& jsonData) override;

    nlohmann::json toJson() const;
    static Notification fromJson(const nlohmann::json& jsonData);

    bool operator==(const Notification& other) const;
    bool operator!=(const Notification& other) const { return !(*this == other); }

private:
    void writeActions(json::UncivJson& json) const;
    void readActions(const json::UncivJson& json, const nlohmann::json& jsonData);

    NotificationCategory category_ = NotificationCategory::General;
    std::string text_;
    std::vector<std::string> icons_;
    std::vector<std::shared_ptr<NotificationAction>> actions_;

    /** Transient cursor for round-robin activation in [execute]. */
    int index_ = 0;
};

// nlohmann::json ADL serialization hooks.
void to_json(nlohmann::json& j, const Notification& notification);
void from_json(const nlohmann::json& j, Notification& notification);

} // namespace unciv::logic::civilization
