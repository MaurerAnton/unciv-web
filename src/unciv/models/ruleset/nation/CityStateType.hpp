#pragma once

#include "gdx/Graphics.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/stats/INamed.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset::nation {

/**
 * City-State type definition loaded from `CityStateTypes.json`
 * (e.g. Cultured, Maritime, Mercantile, Militaristic, Religious).
 *
 * Mirrors `com.unciv.models.ruleset.nation.CityStateType : RulesetObject()`.
 */
class CityStateType : public virtual stats::INamed {
public:
    static constexpr const char* UNIQUE_TARGET_NAME = "CityState";

    /**
     * Factory hook building a `UniqueMap` from raw unique texts and source object name.
     * Mirrors `uniqueMapProvider(uniqueObjectsProvider(rawUniques))` with target `UniqueTarget.CityState`.
     */
    using UniqueMapBuilder = std::function<std::shared_ptr<unique::UniqueMap>(
        const std::vector<std::string>& rawUniques,
        const std::string& sourceObjectName)>;

    /** Originating ruleset/mod name (mirrors `RulesetObject.originRuleset`). */
    std::string originRuleset;

    /** Raw unique strings directly on the CityStateType (e.g. `"Start bias [Coast]"`). */
    std::vector<std::string> uniques;

    /** Raw Civilopedia formatted line entries loaded from JSON (`"civilopediaText"`). */
    std::vector<nlohmann::json> civilopediaText;

    /** Raw unique strings granted to Friends (`var friendBonusUniques = ArrayList<String>()`). */
    std::vector<std::string> friendBonusUniques;

    /** Raw unique strings granted to Allies (`var allyBonusUniques = ArrayList<String>()`). */
    std::vector<std::string> allyBonusUniques;

    /** RGB color triplet `[r, g, b]` in 0..255 (`var color: List<Int> = listOf(255, 255, 255)`). */
    std::vector<int> color = {255, 255, 255};

    CityStateType();
    explicit CityStateType(std::string nameValue);
    CityStateType(const CityStateType& other);
    CityStateType& operator=(const CityStateType& other);
    CityStateType(CityStateType&& other) noexcept;
    CityStateType& operator=(CityStateType&& other) noexcept;
    ~CityStateType() override;

    /** Canonical `UniqueTarget` name (`"CityState"`), mirroring `getUniqueTarget() = UniqueTarget.CityState`. */
    std::string getUniqueTargetName() const { return UNIQUE_TARGET_NAME; }

    /** Mirrors `override fun makeLink() = "CityStateType/$name"`. */
    std::string makeLink() const;

    /** Mirrors `override fun toString() = name`. */
    std::string toString() const { return name; }

    /**
     * Lazily computed `gdx::Color` from `color` via `colorFromRGB(color)`.
     * Mirrors `private val colorObject by lazy { colorFromRGB(color) }; fun getColor() = colorObject`.
     */
    const gdx::Color& getColor() const;

    /** Converts 0..255 RGB integers to a `gdx::Color` with alpha 1.0f. */
    static gdx::Color colorFromRGB(int r, int g, int b);

    /** Converts an RGB integer list (`[r, g, b]`) to a `gdx::Color` with alpha 1.0f. */
    static gdx::Color colorFromRGB(const std::vector<int>& rgb);

    /**
     * Lazily constructed `UniqueMap` for `friendBonusUniques` via the registered `UniqueMapBuilder`.
     * Mirrors `@delegate:Transient val friendBonusUniqueMap: UniqueMap by lazy { ... }`.
     */
    std::shared_ptr<unique::UniqueMap> getFriendBonusUniqueMap() const;

    /**
     * Lazily constructed `UniqueMap` for `allyBonusUniques` via the registered `UniqueMapBuilder`.
     * Mirrors `@delegate:Transient val allyBonusUniqueMap: UniqueMap by lazy { ... }`.
     */
    std::shared_ptr<unique::UniqueMap> getAllyBonusUniqueMap() const;

    /**
     * Lazily constructed `UniqueMap` for `uniques` via the registered `UniqueMapBuilder`.
     * Mirrors `RulesetObject.uniqueMap`.
     */
    std::shared_ptr<unique::UniqueMap> getUniqueMap() const;

    /** Invalidates cached color and transient `UniqueMap` instances. */
    void invalidateCaches() const;

    /** Checks whether `uniques` contains a unique whose placeholder text matches `tag`. */
    bool hasTagUnique(std::string_view tag) const;

    /** Checks whether `friendBonusUniques` contains a unique whose placeholder text matches `tag`. */
    bool hasFriendBonusTagUnique(std::string_view tag) const;

    /** Checks whether `allyBonusUniques` contains a unique whose placeholder text matches `tag`. */
    bool hasAllyBonusTagUnique(std::string_view tag) const;

    /**
     * Returns all raw unique texts across ally bonuses, friend bonuses, and direct uniques
     * (order matches `RulesetFile.CityStateTypes.getUniques`).
     */
    std::vector<std::string> getAllUniqueTexts() const;

    static void setUniqueMapBuilder(UniqueMapBuilder builder);
    static void clearUniqueMapBuilder();

    CityStateType clone() const;

    bool equals(const CityStateType& other) const;
    bool operator==(const CityStateType& other) const { return equals(other); }
    bool operator!=(const CityStateType& other) const { return !equals(other); }

    nlohmann::json toJson() const;
    void writeToJson(nlohmann::json& j) const;
    void loadFromJson(const nlohmann::json& j);
    static CityStateType fromJson(const nlohmann::json& j);

private:
    mutable std::optional<gdx::Color> colorObjectCache_;
    mutable std::vector<int> cachedColorSource_;

    mutable std::shared_ptr<unique::UniqueMap> friendBonusUniqueMapCache_;
    mutable std::vector<std::string> cachedFriendUniquesSource_;
    mutable std::string cachedFriendNameSource_;

    mutable std::shared_ptr<unique::UniqueMap> allyBonusUniqueMapCache_;
    mutable std::vector<std::string> cachedAllyUniquesSource_;
    mutable std::string cachedAllyNameSource_;

    mutable std::shared_ptr<unique::UniqueMap> uniqueMapCache_;
    mutable std::vector<std::string> cachedUniquesSource_;
    mutable std::string cachedUniqueNameSource_;
};

// nlohmann::json ADL serialization hooks for CityStateType.
void to_json(nlohmann::json& j, const CityStateType& cityStateType);
void from_json(const nlohmann::json& j, CityStateType& cityStateType);

} // namespace unciv::models::ruleset::nation
