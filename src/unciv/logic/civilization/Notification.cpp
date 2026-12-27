#include "unciv/logic/civilization/Notification.hpp"

#include "unciv/logic/civilization/NotificationIcons.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"

#include <ostream>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace unciv::logic::civilization {

namespace {

std::size_t notificationCategoryIndex(NotificationCategory category) {
    const int raw = static_cast<int>(category);
    if (raw < 0 || raw >= static_cast<int>(NOTIFICATION_CATEGORY_COUNT)) {
        throw std::invalid_argument("Invalid NotificationCategory enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<std::string, NOTIFICATION_CATEGORY_COUNT>& categoryNameTable() {
    static const std::array<std::string, NOTIFICATION_CATEGORY_COUNT> kNames = {
        "General",
        "Trade",
        "Diplomacy",
        "Production",
        "Units",
        "War",
        "Religion",
        "Espionage",
        "Cities"
    };
    return kNames;
}

const std::unordered_map<std::string, NotificationCategory>& categoryValuesAsMap() {
    static const std::unordered_map<std::string, NotificationCategory> kMap = {
        {"General", NotificationCategory::General},
        {"Trade", NotificationCategory::Trade},
        {"Diplomacy", NotificationCategory::Diplomacy},
        {"Production", NotificationCategory::Production},
        {"Units", NotificationCategory::Units},
        {"War", NotificationCategory::War},
        {"Religion", NotificationCategory::Religion},
        {"Espionage", NotificationCategory::Espionage},
        {"Cities", NotificationCategory::Cities}
    };
    return kMap;
}

std::vector<std::shared_ptr<NotificationAction>> cloneActionList(
    const std::vector<std::shared_ptr<NotificationAction>>& src) {
    std::vector<std::shared_ptr<NotificationAction>> copy;
    copy.reserve(src.size());
    for (const auto& action : src) {
        if (action) {
            copy.push_back(action->clone());
        }
    }
    return copy;
}

} // namespace

// ============================================================================
// NotificationCategoryUtil
// ============================================================================

const std::array<NotificationCategory, NOTIFICATION_CATEGORY_COUNT>&
NotificationCategoryUtil::entries() {
    static const std::array<NotificationCategory, NOTIFICATION_CATEGORY_COUNT> kEntries = {
        NotificationCategory::General,
        NotificationCategory::Trade,
        NotificationCategory::Diplomacy,
        NotificationCategory::Production,
        NotificationCategory::Units,
        NotificationCategory::War,
        NotificationCategory::Religion,
        NotificationCategory::Espionage,
        NotificationCategory::Cities
    };
    return kEntries;
}

const std::array<NotificationCategory, NOTIFICATION_CATEGORY_COUNT>&
NotificationCategoryUtil::values() {
    return entries();
}

const std::string& NotificationCategoryUtil::name(NotificationCategory category) {
    return categoryNameTable()[notificationCategoryIndex(category)];
}

int NotificationCategoryUtil::ordinal(NotificationCategory category) {
    return static_cast<int>(notificationCategoryIndex(category));
}

NotificationCategory NotificationCategoryUtil::valueOf(std::string_view categoryName) {
    const auto parsed = safeValueOf(categoryName);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant unciv::logic::civilization::NotificationCategory." +
            std::string(categoryName));
    }
    return *parsed;
}

std::optional<NotificationCategory> NotificationCategoryUtil::safeValueOf(
    std::string_view categoryName) {
    const auto& map = categoryValuesAsMap();
    const auto it = map.find(std::string(categoryName));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool NotificationCategoryUtil::isValid(std::string_view categoryName) {
    return safeValueOf(categoryName).has_value();
}

const gdx::OrderedSet<std::string>& NotificationCategoryUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = [] {
        gdx::OrderedSet<std::string> out;
        for (const auto& entryName : categoryNameTable()) {
            out.insert(entryName);
        }
        return out;
    }();
    return kNames;
}

models::ruleset::unique::TriggerNotificationCategory
NotificationCategoryUtil::toTriggerCategory(NotificationCategory category) noexcept {
    using TriggerCat = models::ruleset::unique::TriggerNotificationCategory;
    switch (category) {
        case NotificationCategory::General: return TriggerCat::General;
        case NotificationCategory::Trade: return TriggerCat::Trade;
        case NotificationCategory::Diplomacy: return TriggerCat::Diplomacy;
        case NotificationCategory::Production: return TriggerCat::Production;
        case NotificationCategory::Units: return TriggerCat::Units;
        case NotificationCategory::War: return TriggerCat::War;
        case NotificationCategory::Religion: return TriggerCat::Religion;
        case NotificationCategory::Espionage: return TriggerCat::Espionage;
        case NotificationCategory::Cities: return TriggerCat::Cities;
    }
    return TriggerCat::General;
}

NotificationCategory NotificationCategoryUtil::fromTriggerCategory(
    models::ruleset::unique::TriggerNotificationCategory category) noexcept {
    using TriggerCat = models::ruleset::unique::TriggerNotificationCategory;
    switch (category) {
        case TriggerCat::General: return NotificationCategory::General;
        case TriggerCat::Trade: return NotificationCategory::Trade;
        case TriggerCat::Diplomacy: return NotificationCategory::Diplomacy;
        case TriggerCat::Production: return NotificationCategory::Production;
        case TriggerCat::Units: return NotificationCategory::Units;
        case TriggerCat::War: return NotificationCategory::War;
        case TriggerCat::Religion: return NotificationCategory::Religion;
        case TriggerCat::Espionage: return NotificationCategory::Espionage;
        case TriggerCat::Cities: return NotificationCategory::Cities;
    }
    return NotificationCategory::General;
}

nlohmann::json NotificationCategoryUtil::toJson(NotificationCategory category) {
    return nlohmann::json(name(category));
}

NotificationCategory NotificationCategoryUtil::fromJson(const nlohmann::json& j) {
    const nlohmann::json& unwrapped = json::detail::unwrapGdxValue(j);
    if (!unwrapped.is_string()) {
        throw std::invalid_argument("Expected JSON string for NotificationCategory");
    }
    return valueOf(unwrapped.get_ref<const std::string&>());
}

const std::string& notificationCategoryName(NotificationCategory category) {
    return NotificationCategoryUtil::name(category);
}

int notificationCategoryOrdinal(NotificationCategory category) {
    return NotificationCategoryUtil::ordinal(category);
}

NotificationCategory notificationCategoryValueOf(std::string_view categoryName) {
    return NotificationCategoryUtil::valueOf(categoryName);
}

std::optional<NotificationCategory> notificationCategorySafeValueOf(
    std::string_view categoryName) {
    return NotificationCategoryUtil::safeValueOf(categoryName);
}

std::ostream& operator<<(std::ostream& os, NotificationCategory category) {
    return os << NotificationCategoryUtil::name(category);
}

void to_json(nlohmann::json& j, NotificationCategory category) {
    j = NotificationCategoryUtil::name(category);
}

void from_json(const nlohmann::json& j, NotificationCategory& category) {
    category = NotificationCategoryUtil::fromJson(j);
}

// ============================================================================
// Notification
// ============================================================================

Notification::Notification(std::string textVal,
                           std::vector<std::string> notificationIcons,
                           std::vector<std::shared_ptr<NotificationAction>> actionsVal,
                           NotificationCategory categoryVal)
    : category_(categoryVal),
      text_(std::move(textVal)),
      icons_(std::move(notificationIcons)),
      actions_(std::move(actionsVal)),
      index_(0) {}

Notification::Notification(const Notification& other)
    : category_(other.category_),
      text_(other.text_),
      icons_(other.icons_),
      actions_(cloneActionList(other.actions_)),
      index_(other.index_) {}

Notification& Notification::operator=(const Notification& other) {
    if (this == &other) {
        return *this;
    }
    category_ = other.category_;
    text_ = other.text_;
    icons_ = other.icons_;
    actions_ = cloneActionList(other.actions_);
    index_ = other.index_;
    return *this;
}

Notification Notification::clone() const {
    return Notification(text_, icons_, cloneActionList(actions_), category_);
}

void Notification::addNotificationIconsTo(gdx::Table& table,
                                          const models::ruleset::Ruleset& ruleset,
                                          float iconSize) const {
    if (icons_.empty()) {
        return;
    }
    for (auto it = icons_.rbegin(); it != icons_.rend(); ++it) {
        table.add(NotificationIcon::getImage(*it, ruleset, iconSize))
            .size(iconSize)
            .padRight(5.0f);
    }
}

void Notification::execute(ui::screens::worldscreen::WorldScreen& worldScreen) {
    if (actions_.empty()) {
        return;
    }
    const std::size_t count = actions_.size();
    const std::size_t current =
        index_ >= 0 ? (static_cast<std::size_t>(index_) % count) : 0U;
    if (actions_[current]) {
        actions_[current]->execute(worldScreen);
    }
    index_ = static_cast<int>((current + 1U) % count); // cycle through actions
}

void Notification::write(json::UncivJson& jsonInstance) const {
    if (category_ != NotificationCategory::General) {
        jsonInstance.writeValue("category", NotificationCategoryUtil::name(category_));
    }
    if (!text_.empty()) {
        jsonInstance.writeValue("text", text_);
    }
    if (!icons_.empty()) {
        jsonInstance.writeValue("icons", icons_);
    }
    writeActions(jsonInstance);
}

void Notification::writeActions(json::UncivJson& jsonInstance) const {
    if (actions_.empty()) {
        return;
    }
    jsonInstance.writeArrayStart("actions");
    for (const auto& action : actions_) {
        if (!action) {
            continue;
        }
        jsonInstance.writeObjectStart();
        jsonInstance.writeValue(action->actionTypeName(), action->writeFieldsToJson());
        jsonInstance.writeObjectEnd();
    }
    jsonInstance.writeArrayEnd();
}

void Notification::read(const json::UncivJson& jsonInstance, const nlohmann::json& jsonData) {
    category_ = NotificationCategory::General;
    text_.clear();
    icons_.clear();
    actions_.clear();
    index_ = 0;

    if (!jsonData.is_object()) {
        return;
    }

    if (jsonData.contains("category")) {
        const nlohmann::json& unwrapped = json::detail::unwrapGdxValue(jsonData.at("category"));
        if (unwrapped.is_string()) {
            if (auto parsed =
                    NotificationCategoryUtil::safeValueOf(unwrapped.get_ref<const std::string&>())) {
                category_ = *parsed;
            }
        }
    }

    if (jsonData.contains("text")) {
        const nlohmann::json& unwrapped = json::detail::unwrapGdxValue(jsonData.at("text"));
        if (unwrapped.is_string()) {
            text_ = unwrapped.get<std::string>();
        }
    }

    readActions(jsonInstance, jsonData);

    if (jsonData.contains("icons")) {
        const nlohmann::json& unwrapped = json::detail::unwrapGdxValue(jsonData.at("icons"));
        if (unwrapped.is_array()) {
            icons_.reserve(unwrapped.size());
            for (const auto& item : unwrapped) {
                const nlohmann::json& elem = json::detail::unwrapGdxValue(item);
                if (elem.is_string()) {
                    icons_.push_back(elem.get<std::string>());
                }
            }
        }
    }
}

void Notification::readActions(const json::UncivJson& jsonInstance,
                               const nlohmann::json& jsonData) {
    if (!jsonData.is_object() || !jsonData.contains("actions")) {
        return;
    }
    const nlohmann::json& actionsNode = jsonData.at("actions");
    if (!actionsNode.is_array()) {
        return;
    }
    NotificationActionsDeserializer deserializer;
    for (const auto& entry : actionsNode) {
        auto parsed = deserializer.read(jsonInstance, entry);
        for (auto& act : parsed) {
            actions_.push_back(std::move(act));
        }
    }
}

nlohmann::json Notification::toJson() const {
    json::UncivJson writer = json::json();
    writer.writeObjectStart();
    write(writer);
    writer.writeObjectEnd();
    return writer.takeWrittenValue();
}

Notification Notification::fromJson(const nlohmann::json& jsonData) {
    Notification notification;
    const json::UncivJson reader = json::json();
    notification.read(reader, jsonData);
    return notification;
}

bool Notification::operator==(const Notification& other) const {
    if (category_ != other.category_ || text_ != other.text_ || icons_ != other.icons_ ||
        actions_.size() != other.actions_.size()) {
        return false;
    }
    for (std::size_t i = 0; i < actions_.size(); ++i) {
        const bool lhsNull = (actions_[i] == nullptr);
        const bool rhsNull = (other.actions_[i] == nullptr);
        if (lhsNull != rhsNull) {
            return false;
        }
        if (!lhsNull && !actions_[i]->equals(*other.actions_[i])) {
            return false;
        }
    }
    return true;
}

void to_json(nlohmann::json& j, const Notification& notification) {
    j = notification.toJson();
}

void from_json(const nlohmann::json& j, Notification& notification) {
    notification = Notification::fromJson(j);
}

} // namespace unciv::logic::civilization
