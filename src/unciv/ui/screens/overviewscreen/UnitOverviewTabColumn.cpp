#include "unciv/ui/screens/overviewscreen/UnitOverviewTabColumn.hpp"

#include "gdx/Graphics.hpp"
#include "unciv/Constants.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/fonts/Fonts.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/widgets/UnitIconGroup.hpp"
#include "unciv/ui/images/IconTextButton.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/screens/overviewscreen/UnitOverviewTab.hpp"
#include "unciv/view/ForeignCityView.hpp"

#include <cstdint>
#include <utility>

namespace unciv::ui::screens::overviewscreen {

namespace {

// UTF-8 encoding of U+1F600 (grinning face) + "zzz", mirroring upstream empty-cell sort sentinel
constexpr const char* kEmptyCellSortSentinel = "\xF0\x9F\x98\x80" "zzz";

const std::array<UnitOverviewTabColumnProvider, UNIT_OVERVIEW_TAB_COLUMN_COUNT>& allProviders() {
    static const std::array<UnitOverviewTabColumnProvider, UNIT_OVERVIEW_TAB_COLUMN_COUNT> kProviders = {
        UnitOverviewTabColumnProvider(UnitOverviewTabColumn::Name, "Name"),
        UnitOverviewTabColumnProvider(UnitOverviewTabColumn::EditName, "EditName", std::string("")),
        UnitOverviewTabColumnProvider(UnitOverviewTabColumn::Action, "Action"),
        UnitOverviewTabColumnProvider(
            UnitOverviewTabColumn::Strength,
            "Strength",
            std::string(components::fonts::Fonts::strengthStr),
            "Strength",
            /*isNumeric=*/true),
        UnitOverviewTabColumnProvider(
            UnitOverviewTabColumn::RangedStrength,
            "RangedStrength",
            std::string(components::fonts::Fonts::rangedStrengthStr),
            "Ranged strength",
            /*isNumeric=*/true),
        UnitOverviewTabColumnProvider(
            UnitOverviewTabColumn::Movement,
            "Movement",
            std::string(components::fonts::Fonts::movementStr),
            "Movement",
            /*isNumeric=*/true),
        UnitOverviewTabColumnProvider(
            UnitOverviewTabColumn::ClosestCity,
            "ClosestCity",
            std::string("Closest city")),
        UnitOverviewTabColumnProvider(
            UnitOverviewTabColumn::Promotions,
            "Promotions",
            std::nullopt,
            "",
            /*isNumeric=*/true),
        UnitOverviewTabColumnProvider(UnitOverviewTabColumn::Upgrade, "Upgrade"),
        UnitOverviewTabColumnProvider(
            UnitOverviewTabColumn::Health,
            "Health",
            std::nullopt,
            "",
            /*isNumeric=*/true),
        UnitOverviewTabColumnProvider(UnitOverviewTabColumn::XP, "XP"),
    };
    return kProviders;
}

std::shared_ptr<components::widgets::UnitIconGroup> createUnitIconGroup(
    const view::MapUnitView& item,
    float iconSize) {
    const auto hooks = components::widgets::UnitIconGroup::getRuntimeHooks();
    if (hooks.extractUnitViewData) {
        return std::make_shared<components::widgets::UnitIconGroup>(&item, iconSize);
    }
    return std::make_shared<components::widgets::UnitIconGroup>(item.getUnit(), iconSize, true);
}

} // namespace

UnitOverviewTabColumnProvider::UnitOverviewTabColumnProvider(
    UnitOverviewTabColumn columnValue,
    std::string nameValue,
    std::optional<std::string> headerLabelValue,
    std::string headerTipValue,
    bool isNumericValue)
    : column_(columnValue),
      name_(std::move(nameValue)),
      headerLabel_(std::move(headerLabelValue)),
      headerTip_(std::move(headerTipValue)),
      isNumeric_(isNumericValue) {}

const std::array<UnitOverviewTabColumn, UNIT_OVERVIEW_TAB_COLUMN_COUNT>&
UnitOverviewTabColumnProvider::entries() {
    static constexpr std::array<UnitOverviewTabColumn, UNIT_OVERVIEW_TAB_COLUMN_COUNT> kEntries = {
        UnitOverviewTabColumn::Name,
        UnitOverviewTabColumn::EditName,
        UnitOverviewTabColumn::Action,
        UnitOverviewTabColumn::Strength,
        UnitOverviewTabColumn::RangedStrength,
        UnitOverviewTabColumn::Movement,
        UnitOverviewTabColumn::ClosestCity,
        UnitOverviewTabColumn::Promotions,
        UnitOverviewTabColumn::Upgrade,
        UnitOverviewTabColumn::Health,
        UnitOverviewTabColumn::XP,
    };
    return kEntries;
}

std::vector<UnitOverviewTabColumn> UnitOverviewTabColumnProvider::entriesVector() {
    const auto& arr = entries();
    return std::vector<UnitOverviewTabColumn>(arr.begin(), arr.end());
}

const UnitOverviewTabColumnProvider& UnitOverviewTabColumnProvider::forColumn(
    UnitOverviewTabColumn col) {
    const auto idx = static_cast<std::size_t>(col);
    return allProviders()[idx < UNIT_OVERVIEW_TAB_COLUMN_COUNT ? idx : 0u];
}

const std::string& UnitOverviewTabColumnProvider::columnName(UnitOverviewTabColumn col) {
    return forColumn(col).name();
}

std::optional<UnitOverviewTabColumn> UnitOverviewTabColumnProvider::safeValueOf(
    std::string_view name) {
    for (const auto& provider : allProviders()) {
        if (provider.name() == name) {
            return provider.column();
        }
    }
    return std::nullopt;
}

UnitOverviewTabColumnProvider::SortDirection UnitOverviewTabColumnProvider::defaultSort() const {
    switch (column_) {
        case UnitOverviewTabColumn::EditName:
            return SortDirection::None;
        case UnitOverviewTabColumn::Strength:
        case UnitOverviewTabColumn::RangedStrength:
        case UnitOverviewTabColumn::Movement:
        case UnitOverviewTabColumn::Promotions:
            return SortDirection::Descending;
        default:
            return SortDirection::Ascending;
    }
}

UnitOverviewTabColumnProvider::WidgetSortDirection
UnitOverviewTabColumnProvider::getDefaultSort() const {
    switch (defaultSort()) {
        case SortDirection::None: return WidgetSortDirection::None;
        case SortDirection::Ascending: return WidgetSortDirection::Ascending;
        case SortDirection::Descending: return WidgetSortDirection::Descending;
    }
    return WidgetSortDirection::Ascending;
}

bool UnitOverviewTabColumnProvider::isVisible(const view::CivView& viewingPlayer) const {
    if (column_ == UnitOverviewTabColumn::EditName) {
        // Use the actual viewer, not gameInfo.currentPlayerCiv (e.g. when spectating an AI turn)
        return !viewingPlayer.isSpectator();
    }
    return true;
}

std::optional<view::TileView> UnitOverviewTabColumnProvider::getClosestCityTile(
    const view::MapUnitView& item) {
    const auto tile = item.getTile();
    if (!tile) {
        return std::nullopt;
    }
    for (const view::TileView& candidate : tile->getExploredTilesInDistance(3)) {
        if (candidate.isCityCenter()) {
            return candidate;
        }
    }
    return std::nullopt;
}

std::optional<std::string> UnitOverviewTabColumnProvider::getEntryString(
    const view::MapUnitView& item) const {
    switch (column_) {
        case UnitOverviewTabColumn::Name:
            return models::translations::tr(item.displayName(), /*hideIcons=*/true);
        case UnitOverviewTabColumn::Action: {
            const auto actionText = getActionText(item);
            if (!actionText.has_value()) {
                return std::nullopt;
            }
            // Translate retaining icons (e.g. unit action glyph)
            return models::translations::tr(*actionText);
        }
        case UnitOverviewTabColumn::Movement:
            return item.getMovementString();
        case UnitOverviewTabColumn::ClosestCity: {
            const auto tile = getClosestCityTile(item);
            if (!tile.has_value()) {
                return std::nullopt;
            }
            const auto owning = tile->owningCity();
            if (!owning.has_value()) {
                return std::nullopt;
            }
            return models::translations::tr(owning->name(), /*hideIcons=*/true);
        }
        case UnitOverviewTabColumn::Upgrade:
            return getUpgradeSortString(item);
        case UnitOverviewTabColumn::Health: {
            const int hp = item.unitHealth();
            if (hp == 100) {
                return std::nullopt;
            }
            return models::translations::tr(hp);
        }
        case UnitOverviewTabColumn::XP:
            if (item.isCivilian()) {
                return std::string("");
            }
            return "{" + std::to_string(item.xp()) + "}/{" +
                   std::to_string(item.xpForNextPromotion()) + "}";
        default: {
            const int value = getEntryValue(item);
            if (value <= 0) {
                return std::nullopt;
            }
            return models::translations::tr(value);
        }
    }
}

std::shared_ptr<gdx::Actor> UnitOverviewTabColumnProvider::getHeaderActor(
    float /*iconSize*/) const {
    return components::extensions::toLabel(headerLabel_.has_value() ? *headerLabel_ : name_);
}

int UnitOverviewTabColumnProvider::getEntryValue(const view::MapUnitView& item) const {
    switch (column_) {
        case UnitOverviewTabColumn::Strength:
            return item.getBaseUnit().strength;
        case UnitOverviewTabColumn::RangedStrength:
            return item.getBaseUnit().rangedStrength;
        case UnitOverviewTabColumn::Promotions:
            return (item.canBePromoted() ? 10000 : 0) +
                   static_cast<int>(item.getPromotionNames().size());
        case UnitOverviewTabColumn::Health:
            return item.unitHealth();
        case UnitOverviewTabColumn::XP:
            return item.xp();
        default:
            return 0;
    }
}

std::shared_ptr<gdx::Actor> UnitOverviewTabColumnProvider::getEntryActor(
    const view::MapUnitView& item,
    float /*iconSize*/,
    UnitOverviewTab* const& actionContext) const {
    switch (column_) {
        case UnitOverviewTabColumn::Name: {
            // Unit button column - name, health, fortified, sleeping, embarked are visible here
            auto unitIcon = createUnitIconGroup(item, 20.0f);
            if (!item.isIdle()) {
                unitIcon->getColor().a = 0.5f;
            }
            auto button = std::make_shared<images::IconTextButton>(
                item.displayName(),
                std::move(unitIcon),
                Constants::defaultFontSize,
                item.isIdle() ? gdx::Color::WHITE : gdx::Color::LIGHT_GRAY);
            button->setName("unit-" + std::to_string(item.id())); // Marker for select()
            components::input::onClick(*button, [item]() { showWorldScreenAt(item); });
            return button;
        }
        case UnitOverviewTabColumn::EditName: {
            const std::string selectKey = std::to_string(item.id());
            auto pencil = images::ImageGetter::getImage("OtherIcons/Pencil");
            pencil->setColor(gdx::Color::WHITE);
            auto editIcon = components::extensions::surroundWithCircle(
                std::move(pencil), 30.0f, true, gdx::Color(static_cast<std::uint32_t>(0x000c31u)));
            UnitOverviewTab* contextPtr = actionContext;
            components::input::onClick(*editIcon, [contextPtr, item, selectKey]() {
                if (contextPtr == nullptr || contextPtr->overviewScreen == nullptr) {
                    return;
                }
                const RuntimeHooks hooks = UnitOverviewTabHelpers::getRuntimeHooks();
                if (hooks.openUnitRenamePopup) {
                    hooks.openUnitRenamePopup(
                        *contextPtr->overviewScreen,
                        item,
                        [contextPtr, selectKey]() {
                            contextPtr->update();
                            const RuntimeHooks currentHooks =
                                UnitOverviewTabHelpers::getRuntimeHooks();
                            if (currentHooks.selectOverviewEntry &&
                                contextPtr->overviewScreen != nullptr) {
                                currentHooks.selectOverviewEntry(
                                    *contextPtr->overviewScreen,
                                    models::metadata::OverviewCategory::Units,
                                    selectKey);
                            }
                        });
                }
            });
            return editIcon;
        }
        case UnitOverviewTabColumn::ClosestCity: {
            const auto closestCityTile = getClosestCityTile(item);
            if (!closestCityTile.has_value()) {
                return nullptr;
            }
            const auto owning = closestCityTile->owningCity();
            if (!owning.has_value()) {
                return nullptr;
            }
            const auto unitTile = item.getTile();
            const gdx::Color cityColor =
                (unitTile && *unitTile == *closestCityTile)
                    ? components::extensions::brighten(gdx::Color::FOREST, 0.5f)
                    : gdx::Color::WHITE;
            auto label = components::extensions::toLabel(
                owning->name(), cityColor, Constants::defaultFontSize, gdx::Align::center);
            const view::TileView tileCopy = *closestCityTile;
            components::input::onClick(*label, [tileCopy]() { showWorldScreenAt(tileCopy); });
            return label;
        }
        case UnitOverviewTabColumn::Promotions:
            if (actionContext == nullptr) {
                return nullptr;
            }
            return getPromotionsTable(item, *actionContext);
        case UnitOverviewTabColumn::Upgrade:
            if (actionContext == nullptr) {
                return nullptr;
            }
            return getUpgradeTable(item, *actionContext);
        default: {
            const auto str = getEntryString(item);
            if (!str.has_value()) {
                return nullptr;
            }
            return components::extensions::toLabel(
                *str, gdx::Color::WHITE, Constants::defaultFontSize, gdx::Align::center,
                /*hideIcons=*/true);
        }
    }
}

UnitOverviewTabColumnProvider::Comparator UnitOverviewTabColumnProvider::getComparator() const {
    if (column_ == UnitOverviewTabColumn::Movement) {
        return [](const view::MapUnitView& lhs, const view::MapUnitView& rhs) -> int {
            const int lhsMax = lhs.getMaxMovement();
            const int rhsMax = rhs.getMaxMovement();
            if (lhsMax != rhsMax) {
                return (lhsMax > rhsMax) - (lhsMax < rhsMax);
            }
            const float lhsCur = lhs.currentMovement();
            const float rhsCur = rhs.currentMovement();
            return (lhsCur > rhsCur) - (lhsCur < rhsCur);
        };
    }
    if (column_ == UnitOverviewTabColumn::XP) {
        return [](const view::MapUnitView& lhs, const view::MapUnitView& rhs) -> int {
            const int lhsNext = lhs.xpForNextPromotion();
            const int rhsNext = rhs.xpForNextPromotion();
            if (lhsNext != rhsNext) {
                return (lhsNext > rhsNext) - (lhsNext < rhsNext);
            }
            const int lhsXp = lhs.xp();
            const int rhsXp = rhs.xp();
            return (lhsXp > rhsXp) - (lhsXp < rhsXp);
        };
    }
    if (isNumeric_) {
        return BaseProvider::getComparator();
    }

    const UnitOverviewTabColumnProvider* self = this;
    return [self](const view::MapUnitView& lhs, const view::MapUnitView& rhs) -> int {
        // Sort empty cells to the end using the upstream sentinel string
        const auto lhsStr = self->getEntryString(lhs);
        const auto rhsStr = self->getEntryString(rhs);
        const std::string lhsKey =
            lhsStr.has_value() ? models::translations::tr(*lhsStr, /*hideIcons=*/true)
                               : std::string(kEmptyCellSortSentinel);
        const std::string rhsKey =
            rhsStr.has_value() ? models::translations::tr(*rhsStr, /*hideIcons=*/true)
                               : std::string(kEmptyCellSortSentinel);
        return BaseProvider::collator().compare(lhsKey, rhsKey);
    };
}

std::shared_ptr<gdx::Actor> UnitOverviewTabColumnProvider::getTotalsActor(
    const std::vector<view::MapUnitView>& items) const {
    switch (column_) {
        case UnitOverviewTabColumn::Name:
            return toCenteredLabel(static_cast<int>(items.size()));
        case UnitOverviewTabColumn::Upgrade: {
            int count = 0;
            for (const auto& item : items) {
                if (getUpgradeSortString(item).has_value()) {
                    ++count;
                }
            }
            return toCenteredLabel(count);
        }
        case UnitOverviewTabColumn::Health: {
            int woundedCount = 0;
            for (const auto& item : items) {
                if (item.unitHealth() < 100) {
                    ++woundedCount;
                }
            }
            return toCenteredLabel(woundedCount);
        }
        case UnitOverviewTabColumn::XP: {
            int totalXp = 0;
            for (const auto& item : items) {
                totalXp += item.xp();
            }
            return components::extensions::toLabel(totalXp);
        }
        default:
            return nullptr;
    }
}

} // namespace unciv::ui::screens::overviewscreen
