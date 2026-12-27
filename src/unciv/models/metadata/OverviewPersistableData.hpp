#pragma once

#include <array>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "gdx/KotlinCompat.hpp"

namespace unciv::models::metadata {

// Mirrors com.unciv.ui.screens.overviewscreen.EmpireOverviewCategories in exact order.
enum class OverviewCategory {
    Cities,
    Stats,
    Trades,
    Units,
    Politics,
    Resources,
    Religion,
    Wonders,
    Projects,
    Notifications
};

const std::string& overviewCategoryName(OverviewCategory category);
std::optional<OverviewCategory> overviewCategoryFromName(std::string_view name);
const std::array<OverviewCategory, 10>& allOverviewCategories();

// Returns true for categories whose tab state is persisted in GameSettings.json
// (Cities, Units, Politics, Resources -- matching EmpireOverviewCategories.getPersistDataClass()).
bool overviewCategoryHasPersistedData(OverviewCategory category);

// Abstract base class mirroring EmpireOverviewTab.EmpireOverviewTabPersistableData.
class OverviewTabPersistableData {
public:
    virtual ~OverviewTabPersistableData() = default;

    // Used by serialization to detect when a default state can be omitted.
    virtual bool isEmpty() const { return true; }

    virtual nlohmann::json toJson() const { return nlohmann::json::object(); }
    virtual void readFromJson(const nlohmann::json& j) { (void)j; }
    virtual std::shared_ptr<OverviewTabPersistableData> clone() const {
        return std::make_shared<OverviewTabPersistableData>();
    }
    virtual bool equals(const OverviewTabPersistableData& other) const {
        return isEmpty() == other.isEmpty() && toJson() == other.toJson();
    }
};

// Generic JSON-backed persistable data container preserving arbitrary tab state fields
// (e.g., Cities/Units `sortedBy`/`direction`, Politics `showDiagram`/`includeCityStates`,
// Resources `vertical`) with accurate per-category `isEmpty()` semantics.
class JsonOverviewTabPersistableData : public OverviewTabPersistableData {
public:
    OverviewCategory category = OverviewCategory::Cities;
    nlohmann::json data = nlohmann::json::object();

    JsonOverviewTabPersistableData() = default;
    explicit JsonOverviewTabPersistableData(OverviewCategory cat,
                                            nlohmann::json payload = nlohmann::json::object());

    bool isEmpty() const override;
    nlohmann::json toJson() const override;
    void readFromJson(const nlohmann::json& j) override;
    std::shared_ptr<OverviewTabPersistableData> clone() const override;
};

// Mirrors com.unciv.models.metadata.OverviewPersistableData.
class OverviewPersistableData {
public:
    using MapType = gdx::OrderedMap<OverviewCategory, std::shared_ptr<OverviewTabPersistableData>>;
    using CategoryDeserializer =
        std::function<std::shared_ptr<OverviewTabPersistableData>(const nlohmann::json&)>;

    OverviewCategory last = OverviewCategory::Cities;

    OverviewPersistableData() = default;
    explicit OverviewPersistableData(MapType initialMap);

    OverviewPersistableData(const OverviewPersistableData& other);
    OverviewPersistableData& operator=(const OverviewPersistableData& other);
    OverviewPersistableData(OverviewPersistableData&&) noexcept = default;
    OverviewPersistableData& operator=(OverviewPersistableData&&) noexcept = default;

    // Updates entries directly from category -> persistable data.
    void update(const MapType& pageData);

    // Template overload mirroring Kotlin's `fun update(pageObjects: Map<EmpireOverviewCategories, EmpireOverviewTab>)`
    // where each mapped page exposes `.persistableData` (or `->persistableData`).
    template <typename PageMapT>
    void updateFromPages(const PageMapT& pageObjects) {
        for (const auto& [category, page] : pageObjects) {
            if constexpr (requires { page->persistableData; }) {
                if (page) {
                    map_.insertOrAssign(category, page->persistableData);
                }
            } else {
                map_.insertOrAssign(category, page.persistableData);
            }
        }
    }

    // Delegated read-only and mutating map accessors.
    std::shared_ptr<OverviewTabPersistableData> get(OverviewCategory category) const;
    void put(OverviewCategory category, std::shared_ptr<OverviewTabPersistableData> data);
    bool contains(OverviewCategory category) const { return map_.contains(category); }
    bool erase(OverviewCategory category) { return map_.erase(category); }
    void clear() { map_.clear(); }
    bool empty() const { return map_.empty(); }
    std::size_t size() const { return map_.size(); }
    auto begin() { return map_.begin(); }
    auto end() { return map_.end(); }
    auto begin() const { return map_.begin(); }
    auto end() const { return map_.end(); }
    auto cbegin() const { return map_.cbegin(); }
    auto cend() const { return map_.cend(); }
    std::vector<OverviewCategory> keys() const { return map_.keys(); }
    std::vector<std::shared_ptr<OverviewTabPersistableData>> values() const {
        return map_.values();
    }

    OverviewPersistableData clone() const;

    // Custom JSON serialization matching OverviewPersistableData.write / read / readEntry.
    nlohmann::json toJson() const;
    void readFromJson(const nlohmann::json& jsonData);
    static OverviewPersistableData fromJson(const nlohmann::json& jsonData);

    // Optional registry allowing UI tab classes to plug in typed persistable-data deserializers.
    static void registerCategoryDeserializer(OverviewCategory category,
                                             CategoryDeserializer deserializer);
    static void unregisterCategoryDeserializer(OverviewCategory category);

    bool operator==(const OverviewPersistableData& other) const;
    bool operator!=(const OverviewPersistableData& other) const { return !(*this == other); }

private:
    void readEntry(const std::string& name, const nlohmann::json& element);

    MapType map_;
};

void to_json(nlohmann::json& j, const OverviewPersistableData& data);
void from_json(const nlohmann::json& j, OverviewPersistableData& data);

} // namespace unciv::models::metadata
