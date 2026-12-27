#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/models/metadata/OverviewPersistableData.hpp"

#include <concepts>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::logic::civilization {

/** Alias mirroring `com.unciv.ui.screens.overviewscreen.EmpireOverviewCategories` without UI header coupling. */
using EmpireOverviewCategories = models::metadata::OverviewCategory;

/**
 * Defines what to do when the user clicks on a [Notification].
 *
 * Not realized as lambdas so saved games only serialize plain data payloads without
 * capturing live object references. Every concrete subclass provides a default no-arg
 * constructor for JSON deserialization and defines its own `actionTypeName()` matching
 * the exact Kotlin class `simpleName` used on disk.
 *
 * Mirrors `com.unciv.logic.civilization.NotificationAction : IsPartOfGameInfoSerialization` 1:1.
 */
class NotificationAction {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    /** Sentinel invalid unit ID mirroring `Constants.NO_ID`. */
    static constexpr int NO_ID = -1;

    /**
     * Optional runtime callbacks decoupling [NotificationAction] execution from higher-layer
     * UI screens (`WorldScreen`, `TechPickerScreen`, `CityScreen`, `DiplomacyScreen`,
     * `MayaCalendar`, `PromotionPickerScreen`, `PolicyPickerScreen`, `EspionageScreen`) and
     * incomplete logic types (`Civilization`, `City`).
     */
    struct RuntimeHooks {
        // --- LocationAction / MapUnitAction ---
        /** Mirrors `worldScreen.mapHolder.setCenterPosition(location, selectUnit = selectUnit)`. */
        std::function<void(ui::screens::worldscreen::WorldScreen& worldScreen,
                           const map::HexCoord& location,
                           bool selectUnit)>
            setCenterPosition;

        /**
         * Mirrors `worldScreen.mapHolder.setCenterPosition(unitLocation,
         * forceSelectUnit = worldScreen.selectedGameView.getForeignMapUnitView(unit).tryGetMapUnitView())`.
         */
        std::function<void(ui::screens::worldscreen::WorldScreen& worldScreen,
                           const map::HexCoord& unitLocation,
                           map::mapunit::MapUnit& forceSelectUnit)>
            setCenterPositionForceSelectUnit;

        // --- TechAction ---
        /**
         * Mirrors:
         * `val tech = worldScreen.gameInfo.ruleset.technologies[techName]`
         * `worldScreen.game.pushScreen { TechPickerScreen(worldScreen.selectedGameView.civView.getCiv(), tech) }`
         */
        std::function<void(ui::screens::worldscreen::WorldScreen& worldScreen,
                           const std::string& techName)>
            openTechPicker;

        // --- CityAction ---
        /** Mirrors `city.location`. Falls back to `Tile::RuntimeHooks::getCityLocation`. */
        std::function<map::HexCoord(const city::City& city)> getCityLocation;

        /**
         * Mirrors:
         * `val cityObject = worldScreen.mapHolder.tileMap[city].getCity() ?: return`
         * `val cityView = worldScreen.selectedGameView.getCityView(cityObject)`
         * `if (cityView.isOwnedByViewer()) worldScreen.game.pushScreen { CityScreen(cityView) }`
         */
        std::function<void(ui::screens::worldscreen::WorldScreen& worldScreen,
                           const map::HexCoord& cityLocation)>
            openCityScreen;

        // --- DiplomacyAction ---
        /** Mirrors `civ.civID`. Falls back to `Tile::RuntimeHooks::getCivId`. */
        std::function<std::string(const Civilization& civ)> getCivId;

        /** Mirrors `worldScreen.selectedCiv`. */
        std::function<Civilization*(ui::screens::worldscreen::WorldScreen& worldScreen)>
            getWorldScreenSelectedCiv;

        /** Mirrors `worldScreen.gameInfo.getCivilization(civName)`. */
        std::function<Civilization*(ui::screens::worldscreen::WorldScreen& worldScreen,
                                    const std::string& civName)>
            getWorldScreenCivByName;

        /** Mirrors `civ.isCityState`. */
        std::function<bool(const Civilization& civ)> isCivCityState;

        /** Mirrors `currentCiv.isAtWarWith(otherCiv)`. */
        std::function<bool(const Civilization& civ, const Civilization& otherCiv)> isCivAtWarWith;

        /**
         * Mirrors:
         * `worldScreen.game.pushScreen { DiplomacyScreen(civView, getForeignCivView(otherCiv), showTrade) }`
         */
        std::function<void(ui::screens::worldscreen::WorldScreen& worldScreen,
                           Civilization& otherCiv,
                           bool showTrade)>
            openDiplomacyScreen;

        // --- MayaLongCountAction ---
        /** Mirrors `MayaCalendar.openPopup(worldScreen, worldScreen.selectedCiv, worldScreen.gameInfo.getYear())`. */
        std::function<void(ui::screens::worldscreen::WorldScreen& worldScreen)>
            openMayaLongCountPopup;

        // --- MapUnitAction / PromoteUnitAction ---
        /** Mirrors `worldScreen.selectedCiv.units.getUnitById(id)`. */
        std::function<map::mapunit::MapUnit*(ui::screens::worldscreen::WorldScreen& worldScreen,
                                             int unitId)>
            getWorldScreenSelectedCivUnitById;

        /** Mirrors `&worldScreen.gameInfo.tileMap`. */
        std::function<map::TileMap*(ui::screens::worldscreen::WorldScreen& worldScreen)>
            getWorldScreenTileMap;

        /** Mirrors `worldScreen.game.pushScreen { PromotionPickerScreen(selectedGameView.getMapUnitView(unit)) }`. */
        std::function<void(ui::screens::worldscreen::WorldScreen& worldScreen,
                           map::mapunit::MapUnit& unit)>
            openPromotionPicker;

        // --- CivilopediaAction ---
        /** Mirrors `worldScreen.openCivilopedia(link)`. */
        std::function<void(ui::screens::worldscreen::WorldScreen& worldScreen,
                           const std::string& link)>
            openCivilopedia;

        // --- OverviewAction / ReligionAction ---
        /** Mirrors `worldScreen.openEmpireOverview(page, select)`. */
        std::function<void(ui::screens::worldscreen::WorldScreen& worldScreen,
                           EmpireOverviewCategories page,
                           const std::string& select)>
            openEmpireOverview;

        // --- PolicyAction ---
        /** Mirrors `worldScreen.game.pushScreen { PolicyPickerScreen(selectedCiv, canChangeState, select) }`. */
        std::function<void(ui::screens::worldscreen::WorldScreen& worldScreen,
                           const std::optional<std::string>& select)>
            openPolicyPicker;

        // --- EspionageAction ---
        /** Mirrors `worldScreen.game.pushScreen { EspionageScreen(selectedCiv, worldScreen) }`. */
        std::function<void(ui::screens::worldscreen::WorldScreen& worldScreen)>
            openEspionageScreen;

        // --- LinkAction ---
        /** Optional override for `Gdx::net().openURI(url)` (falls back directly to `Gdx::net().openURI`). */
        std::function<bool(const std::string& url)> openURI;
    };

    NotificationAction() = default;
    NotificationAction(const NotificationAction&) = default;
    NotificationAction& operator=(const NotificationAction&) = default;
    NotificationAction(NotificationAction&&) noexcept = default;
    NotificationAction& operator=(NotificationAction&&) noexcept = default;
    virtual ~NotificationAction() = default;

    /** Executes this notification click action against [worldScreen]. */
    virtual void execute(ui::screens::worldscreen::WorldScreen& worldScreen) = 0;

    /** Returns the canonical Kotlin simple class name used as JSON wrapper key. */
    virtual std::string actionTypeName() const = 0;

    /** Creates a polymorphic deep copy of this action. */
    virtual std::shared_ptr<NotificationAction> clone() const = 0;

    /** Serializes non-default subclass fields (mirroring LibGDX `json.writeFields(action)`). */
    virtual nlohmann::json writeFieldsToJson() const = 0;

    /** Populates subclass fields from a JSON field object. */
    virtual void readFieldsFromJson(const nlohmann::json& fieldsJson) = 0;

    /** Serializes as `{ "<ActionSimpleName>": { ...fields... } }`. */
    virtual nlohmann::json toJson() const;

    /** Value equality across polymorphic action instances. */
    virtual bool equals(const NotificationAction& other) const = 0;

    bool operator==(const NotificationAction& other) const { return equals(other); }
    bool operator!=(const NotificationAction& other) const { return !equals(other); }

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();
};

// ============================================================================
// Concrete NotificationAction subclasses (all defined after NotificationAction)
// ============================================================================

/** A notification action that shows map places. */
class LocationAction : public NotificationAction {
public:
    static constexpr const char* TYPE_NAME = "LocationAction";

    LocationAction() = default;
    explicit LocationAction(map::HexCoord locationVal) noexcept : location_(locationVal) {}

    const map::HexCoord& getLocation() const noexcept { return location_; }
    const map::HexCoord& location() const noexcept { return location_; }

    void execute(ui::screens::worldscreen::WorldScreen& worldScreen) override;
    std::string actionTypeName() const override { return TYPE_NAME; }
    std::shared_ptr<NotificationAction> clone() const override;
    nlohmann::json writeFieldsToJson() const override;
    void readFieldsFromJson(const nlohmann::json& fieldsJson) override;
    bool equals(const NotificationAction& other) const override;

    // Companion factories mirroring Kotlin's `LocationAction.invoke(...)` overloads.
    static std::vector<std::shared_ptr<LocationAction>> of(
        const std::vector<map::HexCoord>& locations);
    static std::vector<std::shared_ptr<LocationAction>> of(
        const std::vector<std::optional<map::HexCoord>>& locations);
    static std::vector<std::shared_ptr<LocationAction>> ofNullable(
        std::initializer_list<std::optional<map::HexCoord>> locations);

    static std::vector<std::shared_ptr<NotificationAction>> toActions(
        const std::vector<map::HexCoord>& locations);
    static std::vector<std::shared_ptr<NotificationAction>> toActions(
        const std::vector<std::optional<map::HexCoord>>& locations);
    static std::vector<std::shared_ptr<NotificationAction>> toActionsNullable(
        std::initializer_list<std::optional<map::HexCoord>> locations);

    /** Variadic factory accepting any mix of `HexCoord`, `std::optional<HexCoord>`, and `std::nullopt`. */
    template <typename... Args>
        requires (sizeof...(Args) >= 1 &&
                  ((std::same_as<std::remove_cvref_t<Args>, map::HexCoord> ||
                    std::same_as<std::remove_cvref_t<Args>, std::optional<map::HexCoord>> ||
                    std::same_as<std::remove_cvref_t<Args>, std::nullopt_t>) && ...))
    static std::vector<std::shared_ptr<LocationAction>> fromCoords(Args&&... coords) {
        std::vector<std::shared_ptr<LocationAction>> result;
        result.reserve(sizeof...(Args));
        auto append = [&result](const auto& item) {
            using ItemT = std::remove_cvref_t<decltype(item)>;
            if constexpr (std::same_as<ItemT, map::HexCoord>) {
                result.push_back(std::make_shared<LocationAction>(item));
            } else if constexpr (std::same_as<ItemT, std::optional<map::HexCoord>>) {
                if (item.has_value()) {
                    result.push_back(std::make_shared<LocationAction>(*item));
                }
            } else {
                (void)item;
            }
        };
        (append(coords), ...);
        return result;
    }

private:
    map::HexCoord location_ = map::HexCoord::Zero;
};

/** Shows the technology screen, optionally focused on [techName]. */
class TechAction : public NotificationAction {
public:
    static constexpr const char* TYPE_NAME = "TechAction";

    TechAction() = default;
    explicit TechAction(std::string techNameVal) : techName_(std::move(techNameVal)) {}

    const std::string& getTechName() const noexcept { return techName_; }
    const std::string& techName() const noexcept { return techName_; }

    void execute(ui::screens::worldscreen::WorldScreen& worldScreen) override;
    std::string actionTypeName() const override { return TYPE_NAME; }
    std::shared_ptr<NotificationAction> clone() const override;
    nlohmann::json writeFieldsToJson() const override;
    void readFieldsFromJson(const nlohmann::json& fieldsJson) override;
    bool equals(const NotificationAction& other) const override;

private:
    std::string techName_;
};

/** Enters a city screen at [city] if owned by the viewer. */
class CityAction : public NotificationAction {
public:
    static constexpr const char* TYPE_NAME = "CityAction";

    CityAction() = default;
    explicit CityAction(map::HexCoord cityVal) noexcept : city_(cityVal) {}

    const map::HexCoord& getCity() const noexcept { return city_; }
    const map::HexCoord& city() const noexcept { return city_; }

    void execute(ui::screens::worldscreen::WorldScreen& worldScreen) override;
    std::string actionTypeName() const override { return TYPE_NAME; }
    std::shared_ptr<NotificationAction> clone() const override;
    nlohmann::json writeFieldsToJson() const override;
    void readFieldsFromJson(const nlohmann::json& fieldsJson) override;
    bool equals(const NotificationAction& other) const override;

    /** Mirrors `CityAction.withLocation(city: City) = listOf(LocationAction(city.location), CityAction(city.location))`. */
    static std::vector<std::shared_ptr<NotificationAction>> withLocation(const city::City& cityObj);
    static std::vector<std::shared_ptr<NotificationAction>> withLocation(
        map::HexCoord cityLocation);

private:
    map::HexCoord city_ = map::HexCoord::Zero;
};

/** Enters the diplomacy screen with [otherCivName], optionally opening the trade view. */
class DiplomacyAction : public NotificationAction {
public:
    static constexpr const char* TYPE_NAME = "DiplomacyAction";

    DiplomacyAction() = default;
    explicit DiplomacyAction(std::string otherCivNameVal, bool showTradeVal = false)
        : otherCivName_(std::move(otherCivNameVal)), showTrade_(showTradeVal) {}
    explicit DiplomacyAction(const Civilization& otherCiv, bool showTradeVal = false);

    const std::string& getOtherCivName() const noexcept { return otherCivName_; }
    const std::string& otherCivName() const noexcept { return otherCivName_; }
    bool getShowTrade() const noexcept { return showTrade_; }
    bool showTrade() const noexcept { return showTrade_; }

    void execute(ui::screens::worldscreen::WorldScreen& worldScreen) override;
    std::string actionTypeName() const override { return TYPE_NAME; }
    std::shared_ptr<NotificationAction> clone() const override;
    nlohmann::json writeFieldsToJson() const override;
    void readFieldsFromJson(const nlohmann::json& fieldsJson) override;
    bool equals(const NotificationAction& other) const override;

private:
    std::string otherCivName_;
    bool showTrade_ = false;
};

/** Opens the Maya Long Count calendar popup. */
class MayaLongCountAction : public NotificationAction {
public:
    static constexpr const char* TYPE_NAME = "MayaLongCountAction";

    MayaLongCountAction() = default;

    void execute(ui::screens::worldscreen::WorldScreen& worldScreen) override;
    std::string actionTypeName() const override { return TYPE_NAME; }
    std::shared_ptr<NotificationAction> clone() const override;
    nlohmann::json writeFieldsToJson() const override;
    void readFieldsFromJson(const nlohmann::json& fieldsJson) override;
    bool equals(const NotificationAction& other) const override;
};

/**
 * A notification action that shows and selects things on the map.
 *
 * Saves and serializes only the location and optionally a MapUnit id.
 * When an id is present, activation selects that unit if it is still available;
 * otherwise it centers on [location] (selecting a tile unit only when id == NO_ID).
 */
class MapUnitAction : public NotificationAction {
public:
    static constexpr const char* TYPE_NAME = "MapUnitAction";

    MapUnitAction() = default;
    explicit MapUnitAction(map::HexCoord locationVal, int unitId = NO_ID) noexcept
        : location_(locationVal), id_(unitId) {}
    explicit MapUnitAction(const map::mapunit::MapUnit& unit);

    const map::HexCoord& getLocation() const noexcept { return location_; }
    const map::HexCoord& location() const noexcept { return location_; }
    int getId() const noexcept { return id_; }
    int id() const noexcept { return id_; }

    void execute(ui::screens::worldscreen::WorldScreen& worldScreen) override;
    std::string actionTypeName() const override { return TYPE_NAME; }
    std::shared_ptr<NotificationAction> clone() const override;
    nlohmann::json writeFieldsToJson() const override;
    void readFieldsFromJson(const nlohmann::json& fieldsJson) override;
    bool equals(const NotificationAction& other) const override;

    // Companion shortcuts mirroring `MapUnitAction.invoke(units: Iterable<MapUnit>)`.
    static std::vector<std::shared_ptr<MapUnitAction>> of(
        const std::vector<const map::mapunit::MapUnit*>& units);
    static std::vector<std::shared_ptr<MapUnitAction>> of(
        const std::vector<map::mapunit::MapUnit*>& units);
    static std::vector<std::shared_ptr<MapUnitAction>> of(
        const std::vector<std::shared_ptr<map::mapunit::MapUnit>>& units);

private:
    map::HexCoord location_ = map::HexCoord::Zero;
    int id_ = NO_ID;
};

/** A notification action that opens a Civilopedia entry, e.g. for a Wonder. */
class CivilopediaAction : public NotificationAction {
public:
    static constexpr const char* TYPE_NAME = "CivilopediaAction";

    CivilopediaAction() = default;
    explicit CivilopediaAction(std::string linkVal) : link_(std::move(linkVal)) {}

    const std::string& getLink() const noexcept { return link_; }
    const std::string& link() const noexcept { return link_; }

    void execute(ui::screens::worldscreen::WorldScreen& worldScreen) override;
    std::string actionTypeName() const override { return TYPE_NAME; }
    std::shared_ptr<NotificationAction> clone() const override;
    nlohmann::json writeFieldsToJson() const override;
    void readFieldsFromJson(const nlohmann::json& fieldsJson) override;
    bool equals(const NotificationAction& other) const override;

private:
    std::string link_;
};

/**
 * Opens the Promotion picker for a MapUnit, locating it by [id] when available
 * or falling back to matching [name] and [location] for backward compatibility.
 */
class PromoteUnitAction : public NotificationAction {
public:
    static constexpr const char* TYPE_NAME = "PromoteUnitAction";

    /** Public unit ID mirroring Kotlin's `val id: Int`. */
    int id = NO_ID;

    PromoteUnitAction() = default;
    PromoteUnitAction(std::string unitName, map::HexCoord locationVal, int unitId)
        : id(unitId), name_(std::move(unitName)), location_(locationVal) {}
    explicit PromoteUnitAction(const map::mapunit::MapUnit& unit);

    const std::string& getName() const noexcept { return name_; }
    const std::string& name() const noexcept { return name_; }
    const map::HexCoord& getLocation() const noexcept { return location_; }
    const map::HexCoord& location() const noexcept { return location_; }
    int getId() const noexcept { return id; }

    void execute(ui::screens::worldscreen::WorldScreen& worldScreen) override;
    std::string actionTypeName() const override { return TYPE_NAME; }
    std::shared_ptr<NotificationAction> clone() const override;
    nlohmann::json writeFieldsToJson() const override;
    void readFieldsFromJson(const nlohmann::json& fieldsJson) override;
    bool equals(const NotificationAction& other) const override;

private:
    std::string name_;
    map::HexCoord location_ = map::HexCoord::Zero;
};

/** Opens the Empire Overview to a specific [page], optionally preselecting [select]. */
class OverviewAction : public NotificationAction {
public:
    static constexpr const char* TYPE_NAME = "OverviewAction";

    OverviewAction() = default;
    explicit OverviewAction(EmpireOverviewCategories pageVal, std::string selectVal = "")
        : page_(pageVal), select_(std::move(selectVal)) {}

    EmpireOverviewCategories getPage() const noexcept { return page_; }
    EmpireOverviewCategories page() const noexcept { return page_; }
    const std::string& getSelect() const noexcept { return select_; }
    const std::string& select() const noexcept { return select_; }

    void execute(ui::screens::worldscreen::WorldScreen& worldScreen) override;
    std::string actionTypeName() const override { return TYPE_NAME; }
    std::shared_ptr<NotificationAction> clone() const override;
    nlohmann::json writeFieldsToJson() const override;
    void readFieldsFromJson(const nlohmann::json& fieldsJson) override;
    bool equals(const NotificationAction& other) const override;

private:
    EmpireOverviewCategories page_ = EmpireOverviewCategories::Resources;
    std::string select_;
};

/** Opens the policy picker, optionally preselecting [select]. */
class PolicyAction : public NotificationAction {
public:
    static constexpr const char* TYPE_NAME = "PolicyAction";

    PolicyAction() = default;
    explicit PolicyAction(std::optional<std::string> selectVal)
        : select_(std::move(selectVal)) {}

    const std::optional<std::string>& getSelect() const noexcept { return select_; }
    const std::optional<std::string>& select() const noexcept { return select_; }

    void execute(ui::screens::worldscreen::WorldScreen& worldScreen) override;
    std::string actionTypeName() const override { return TYPE_NAME; }
    std::shared_ptr<NotificationAction> clone() const override;
    nlohmann::json writeFieldsToJson() const override;
    void readFieldsFromJson(const nlohmann::json& fieldsJson) override;
    bool equals(const NotificationAction& other) const override;

private:
    std::optional<std::string> select_ = std::nullopt;
};

/** Opens the Espionage screen. */
class EspionageAction : public NotificationAction {
public:
    static constexpr const char* TYPE_NAME = "EspionageAction";

    EspionageAction() = default;

    void execute(ui::screens::worldscreen::WorldScreen& worldScreen) override;
    std::string actionTypeName() const override { return TYPE_NAME; }
    std::shared_ptr<NotificationAction> clone() const override;
    nlohmann::json writeFieldsToJson() const override;
    void readFieldsFromJson(const nlohmann::json& fieldsJson) override;
    bool equals(const NotificationAction& other) const override;

    /** Mirrors `EspionageAction.withLocation(location: HexCoord?) = LocationAction(location) + EspionageAction()`. */
    static std::vector<std::shared_ptr<NotificationAction>> withLocation(
        const std::optional<map::HexCoord>& location);
};

/** Opens [url] externally in the system browser. */
class LinkAction : public NotificationAction {
public:
    static constexpr const char* TYPE_NAME = "LinkAction";

    LinkAction() = default;
    explicit LinkAction(std::string urlVal) : url_(std::move(urlVal)) {}

    const std::string& getUrl() const noexcept { return url_; }
    const std::string& url() const noexcept { return url_; }

    void execute(ui::screens::worldscreen::WorldScreen& worldScreen) override;
    std::string actionTypeName() const override { return TYPE_NAME; }
    std::shared_ptr<NotificationAction> clone() const override;
    nlohmann::json writeFieldsToJson() const override;
    void readFieldsFromJson(const nlohmann::json& fieldsJson) override;
    bool equals(const NotificationAction& other) const override;

private:
    std::string url_;
};

/** Opens the Empire Overview on the Religion tab, optionally preselecting [religionName]. */
class ReligionAction : public NotificationAction {
public:
    static constexpr const char* TYPE_NAME = "ReligionAction";

    ReligionAction() = default;
    explicit ReligionAction(std::optional<std::string> religionNameVal)
        : religionName_(std::move(religionNameVal)) {}

    const std::optional<std::string>& getReligionName() const noexcept { return religionName_; }
    const std::optional<std::string>& religionName() const noexcept { return religionName_; }

    void execute(ui::screens::worldscreen::WorldScreen& worldScreen) override;
    std::string actionTypeName() const override { return TYPE_NAME; }
    std::shared_ptr<NotificationAction> clone() const override;
    nlohmann::json writeFieldsToJson() const override;
    void readFieldsFromJson(const nlohmann::json& fieldsJson) override;
    bool equals(const NotificationAction& other) const override;

    /** Mirrors `ReligionAction.withLocation(location, religionName) = LocationAction(location) + ReligionAction(religionName)`. */
    static std::vector<std::shared_ptr<NotificationAction>> withLocation(
        const std::optional<map::HexCoord>& location,
        const std::optional<std::string>& religionName);

private:
    std::optional<std::string> religionName_ = std::nullopt;
};

/**
 * Deserializes wrapped `{ "<ActionClassName>": { ... } }` entries from `Notification.actions`
 * without relying on runtime reflection.
 *
 * Mirrors `internal class NotificationActionsDeserializer` in `NotificationActions.kt` 1:1.
 */
class NotificationActionsDeserializer {
public:
    std::vector<std::shared_ptr<NotificationAction>> read(
        const json::UncivJson& json,
        const nlohmann::json& jsonData) const;

    std::vector<std::shared_ptr<NotificationAction>> read(
        const nlohmann::json& jsonData) const;

    /** Convenience helper deserializing a single action object or returning `nullptr`. */
    static std::shared_ptr<NotificationAction> fromJson(const nlohmann::json& jsonData);
};

// nlohmann::json ADL serialization hooks.
void to_json(nlohmann::json& j, const NotificationAction& action);
void to_json(nlohmann::json& j, const std::shared_ptr<NotificationAction>& action);

} // namespace unciv::logic::civilization
