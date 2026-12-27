#pragma once

#include "unciv/ForwardDecls.hpp"

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset::tech {

/**
 * Column of technologies in the tech tree loaded from `Techs.json`.
 *
 * Mirrors `com.unciv.models.ruleset.tech.TechColumn`.
 * Holds shared references to `Technology` instances so `Ruleset::technologies` and
 * `TechColumn::techs` share object identity, matching upstream JVM semantics.
 */
class TechColumn {
public:
    /** Optional JSON serialization hooks registered once `Technology` is linked. */
    struct TechnologyJsonHooks {
        std::function<nlohmann::json(const Technology&)> toJson;
        std::function<std::shared_ptr<Technology>(const nlohmann::json&)> fromJson;
    };

    using TechSerializer = std::function<nlohmann::json(const Technology&)>;
    using TechDeserializer = std::function<std::shared_ptr<Technology>(const nlohmann::json&)>;

    int columnNumber = 0;
    /** Era name (mirrors `lateinit var era: String`). */
    std::string era;
    /** Technologies belonging to this column (mirrors `var techs = ArrayList<Technology>()`). */
    std::vector<std::shared_ptr<Technology>> techs;
    int techCost = 0;
    int buildingCost = -1;
    int wonderCost = -1;

    /**
     * Raw JSON entries for `"techs"` retained when deserialized before `TechnologyJsonHooks`
     * are registered, enabling lossless JSON round-trips in standalone/leaf builds.
     */
    std::vector<nlohmann::json> rawTechsJson;

    TechColumn();
    TechColumn(int columnNumberValue,
               std::string eraValue,
               int techCostValue = 0,
               int buildingCostValue = -1,
               int wonderCostValue = -1);
    TechColumn(const TechColumn& other);
    TechColumn& operator=(const TechColumn& other);
    TechColumn(TechColumn&& other) noexcept;
    TechColumn& operator=(TechColumn&& other) noexcept;
    ~TechColumn();

    bool hasEra() const { return !era.empty(); }
    bool hasBuildingCost() const { return buildingCost >= 0; }
    bool hasWonderCost() const { return wonderCost >= 0; }

    /**
     * Returns a copy of this column's scalar metadata (`columnNumber`, `era`, `techCost`,
     * `buildingCost`, `wonderCost`) with an empty `techs` list.
     */
    TechColumn cloneMetadata() const;

    static void setTechnologyJsonHooks(TechnologyJsonHooks hooks);
    static void clearTechnologyJsonHooks();

    nlohmann::json toJson() const;
    nlohmann::json toJson(const TechSerializer& techSerializer) const;

    void loadFromJson(const nlohmann::json& j);
    void loadFromJson(const nlohmann::json& j, const TechDeserializer& techDeserializer);

    static TechColumn fromJson(const nlohmann::json& j);
    static TechColumn fromJson(const nlohmann::json& j, const TechDeserializer& techDeserializer);

    bool operator==(const TechColumn& other) const;
    bool operator!=(const TechColumn& other) const { return !(*this == other); }
};

// nlohmann::json ADL serialization hooks for TechColumn.
void to_json(nlohmann::json& j, const TechColumn& column);
void from_json(const nlohmann::json& j, TechColumn& column);

} // namespace unciv::models::ruleset::tech
