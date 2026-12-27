#include "unciv/ui/objectdescriptions/BaseUnitDescriptions.hpp"

#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/Constants.hpp"
#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/Promotion.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/objectdescriptions/DescriptionHelpers.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <mutex>
#include <regex>
#include <utility>

namespace unciv::ui::objectdescriptions {

namespace {

std::mutex& baseUnitDescriptionsHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

BaseUnitDescriptions::RuntimeHooks& baseUnitDescriptionsHooksSlot() {
    static BaseUnitDescriptions::RuntimeHooks hooks;
    return hooks;
}

BaseUnitDescriptions::RuntimeHooks currentBaseUnitDescriptionsHooks() {
    std::lock_guard<std::mutex> lock(baseUnitDescriptionsHooksMutex());
    return baseUnitDescriptionsHooksSlot();
}

const models::metadata::GameSettings* resolveSettings(
    const BaseUnitDescriptions::RuntimeHooks& hooks) {
    if (hooks.getGameSettings) {
        return hooks.getGameSettings();
    }
    const auto baseUnitHooks = models::ruleset::unit::BaseUnit::getRuntimeHooks();
    if (baseUnitHooks.getGameSettings) {
        return baseUnitHooks.getGameSettings();
    }
    if (UncivGame::isCurrentInitialized() && UncivGame::current().isSettingsInitialized()) {
        return &GUI::getSettings();
    }
    return nullptr;
}

bool resolveImageExists(const BaseUnitDescriptions::RuntimeHooks& hooks,
                        std::string_view imageName) {
    if (hooks.imageExists) {
        return hooks.imageExists(imageName);
    }
    const auto baseUnitHooks = models::ruleset::unit::BaseUnit::getRuntimeHooks();
    if (baseUnitHooks.imageExists) {
        return baseUnitHooks.imageExists(imageName);
    }
    return false;
}

bool isHexSegment(const std::string& str, std::size_t start, std::size_t length) {
    if (length == 0 || start + length > str.size()) {
        return false;
    }
    for (std::size_t i = start; i < start + length; ++i) {
        const unsigned char c = static_cast<unsigned char>(str[i]);
        if (!std::isxdigit(c)) {
            return false;
        }
    }
    return true;
}

gdx::Color parseFormattedLineColor(const std::string& colorStr) {
    if (colorStr.empty()) {
        return gdx::Color::WHITE;
    }
    if (colorStr[0] == '#' && isHexSegment(colorStr, 1, 3)) {
        if (isHexSegment(colorStr, 1, 6)) {
            return gdx::Color::valueOf(colorStr);
        }
        std::string hex6;
        hex6.reserve(6);
        hex6.push_back(colorStr[1]);
        hex6.push_back(colorStr[1]);
        hex6.push_back(colorStr[2]);
        hex6.push_back(colorStr[2]);
        hex6.push_back(colorStr[3]);
        hex6.push_back(colorStr[3]);
        return gdx::Color::valueOf(hex6);
    }
    std::string upper = colorStr;
    for (char& c : upper) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    if (upper == "WHITE") return gdx::Color::WHITE;
    if (upper == "LIGHT_GRAY") return gdx::Color::LIGHT_GRAY;
    if (upper == "GRAY") return gdx::Color::GRAY;
    if (upper == "DARK_GRAY") return gdx::Color::DARK_GRAY;
    if (upper == "BLACK") return gdx::Color::BLACK;
    if (upper == "RED") return gdx::Color::RED;
    if (upper == "GREEN") return gdx::Color::GREEN;
    if (upper == "BLUE") return gdx::Color::BLUE;
    if (upper == "YELLOW") return gdx::Color::YELLOW;
    if (upper == "GOLD") return gdx::Color::GOLD;
    if (upper == "ORANGE") return gdx::Color::ORANGE;
    if (upper == "CYAN") return gdx::Color::CYAN;
    if (upper == "MAGENTA") return gdx::Color::MAGENTA;
    if (upper == "PURPLE") return gdx::Color::PURPLE;
    return gdx::Color::WHITE;
}

std::shared_ptr<gdx::Table> renderFallbackMarkupTable(
    const std::vector<FormattedLineData>& lines,
    float labelWidth) {
    static constexpr std::array<int, 9> kHeaderSizes = {
        Constants::defaultFontSize, 36, 32, 27, 24, 21, 15, 12, 9
    };

    auto table = std::make_shared<gdx::Table>();
    table->defaults().left();

    for (const auto& line : lines) {
        if (line.isEmpty()) {
            table->add().height(10.0f).row();
            continue;
        }
        if (line.separator) {
            const float thickness =
                line.size == FormattedLineData::kDefaultSize ? 2.0f : static_cast<float>(line.size);
            auto sepImage = std::make_shared<gdx::Image>(
                std::make_shared<gdx::ColorDrawable>(parseFormattedLineColor(line.color)));
            auto& cell = table->add(sepImage).height(thickness).padTop(5.0f).padBottom(5.0f);
            if (labelWidth > 0.0f) {
                cell.width(labelWidth);
            } else {
                cell.fillX();
            }
            cell.row();
            continue;
        }
        if (line.extraImage.empty()) {
            int fontSize = Constants::defaultFontSize;
            if (line.header >= 1 && static_cast<std::size_t>(line.header) < kHeaderSizes.size()) {
                fontSize = kHeaderSizes[static_cast<std::size_t>(line.header)];
            } else if (line.size != FormattedLineData::kDefaultSize) {
                fontSize = line.size;
            }

            const bool hideIcons = !line.icon.empty() || !line.link.empty() || line.starred;
            const std::string displayText =
                line.text.empty() ? line.link : models::translations::tr(line.text, hideIcons);

            gdx::Label::LabelStyle style;
            style.font = std::make_shared<gdx::BitmapFont>(static_cast<float>(fontSize));
            style.fontColor =
                line.starred ? gdx::Color::WHITE : parseFormattedLineColor(line.color);

            auto label = std::make_shared<gdx::Label>(displayText, style);
            label->setWrap(labelWidth > 0.0f);
            label->setAlignment(line.centered ? gdx::Align::center : gdx::Align::left);

            const float padLeft =
                line.centered ? 0.0f : static_cast<float>((std::max)(0, line.indent)) * 30.0f;
            const float rowPad = std::isnan(line.padding) ? 5.0f : line.padding;

            auto& cell = table->add(label).padLeft(padLeft).padBottom(rowPad);
            if (line.centered) {
                cell.center();
            } else {
                cell.left();
            }
            if (labelWidth > 0.0f) {
                cell.width((std::max)(labelWidth - padLeft, labelWidth * 0.5f));
            }
            cell.row();
        }
    }

    table->pack();
    return table;
}

} // namespace

// ============================================================================
// BaseUnitDescriptions
// ============================================================================

std::string BaseUnitDescriptions::getShortDescription(
    const models::ruleset::unit::BaseUnit& baseUnit,
    const std::function<bool(const models::ruleset::unique::Unique&)>& uniqueExclusionFilter) {
    std::vector<std::string> infoList;
    if (baseUnit.strength != 0) {
        infoList.push_back(models::translations::tr(baseUnit.strength) + fonts::kStrength);
    }
    if (baseUnit.rangedStrength != 0) {
        infoList.push_back(models::translations::tr(baseUnit.rangedStrength) +
                           fonts::kRangedStrength);
    }
    if (baseUnit.movement != 2) {
        infoList.push_back(models::translations::tr(baseUnit.movement) + fonts::kMovement);
    }
    for (const std::string& promotion : baseUnit.promotions) {
        infoList.push_back(models::translations::tr(promotion));
    }
    if (!baseUnit.replacementTextForUniques.empty()) {
        infoList.push_back(models::translations::tr(baseUnit.replacementTextForUniques));
    } else {
        uniquesToDescription(baseUnit, infoList, uniqueExclusionFilter);
    }
    return gdx::str::join(infoList, ", ");
}

std::string BaseUnitDescriptions::getDescription(const models::ruleset::unit::BaseUnit& baseUnit,
                                                 const logic::city::City& city) {
    std::vector<std::string> lines;
    const models::ruleset::Ruleset* ruleset =
        baseUnit.getRulesetPtr() != nullptr ? baseUnit.getRulesetPtr() : city.getRulesetOrNull();
    const gdx::OrderedMap<std::string, int> availableResources =
        city.civ != nullptr ? city.civ->getCivResourcesByName()
                            : gdx::OrderedMap<std::string, int>{};
    const models::ruleset::unique::GameContext& civState =
        city.civ != nullptr ? city.civ->state : models::ruleset::unique::GameContext::emptyState();

    // Consumes
    for (const auto& [resourceName, amount] : baseUnit.getResourceRequirementsPerTurn(&civState)) {
        const int available = availableResources.getOrDefault(resourceName, 0);
        const models::ruleset::tile::TileResource* resource =
            ruleset != nullptr ? ruleset->tileResources.getPtr(resourceName) : nullptr;
        if (resource == nullptr) {
            continue;
        }
        lines.push_back(models::translations::tr(
            getConsumesAmountString(resourceName, amount, resource->isStockpiled(), available)));
    }

    // Costs
    for (const auto& [resourceName, amount] : baseUnit.getStockpiledResourceRequirements(civState)) {
        const int available = city.getAvailableResourceAmount(resourceName);
        if (ruleset == nullptr || ruleset->tileResources.getPtr(resourceName) == nullptr) {
            continue;
        }
        lines.push_back(
            models::translations::tr(getCostsAmountString(resourceName, amount, available)));
    }

    std::string strengthLine;
    if (baseUnit.strength != 0) {
        strengthLine += std::to_string(baseUnit.strength) + fonts::kStrength + ", ";
        if (baseUnit.rangedStrength != 0) {
            strengthLine += std::to_string(baseUnit.rangedStrength) + fonts::kRangedStrength +
                            ", " + std::to_string(baseUnit.range) + fonts::kRange + ", ";
        }
    }
    lines.push_back(strengthLine + std::to_string(baseUnit.movement) + fonts::kMovement);

    if (!baseUnit.replacementTextForUniques.empty()) {
        lines.push_back(baseUnit.replacementTextForUniques);
    } else {
        uniquesToDescription(baseUnit, lines, [](const models::ruleset::unique::Unique& unique) {
            return unique.type == models::ruleset::unique::UniqueType::Unbuildable ||
                   // Already displayed in the resource requirements
                   unique.type == models::ruleset::unique::UniqueType::ConsumesResources ||
                   unique.type == models::ruleset::unique::UniqueType::CostsResources;
        });
    }

    if (!baseUnit.promotions.empty()) {
        const std::string prefix =
            models::translations::tr(std::string("Free promotion") +
                                     (baseUnit.promotions.size() == 1 ? "" : "s") + ":") +
            " ";
        std::vector<std::string> translatedPromotions;
        translatedPromotions.reserve(baseUnit.promotions.size());
        for (const std::string& promotion : baseUnit.promotions) {
            translatedPromotions.push_back(models::translations::tr(promotion));
        }
        lines.push_back(gdx::str::join(translatedPromotions, ", ", prefix));
    }

    return gdx::str::join(lines, "\n");
}

std::vector<FormattedLineData> BaseUnitDescriptions::getBaseUnitCivilopediaTextLines(
    const models::ruleset::unit::BaseUnit& baseUnit,
    const models::ruleset::Ruleset& ruleset) {
    return FormattedLineListBuilder::buildCivilopediaText(
        ruleset, [&](FormattedLineListBuilder& builder) {
            // Potentially show pixel unit on top (other civilopediaText is handled by the caller)
            addPixelUnitImage(builder, baseUnit);

            // Don't call baseUnit.getType() here - coming from the main menu baseUnit isn't fully
            // initialized
            const models::ruleset::unit::UnitType* unitTypeObj =
                ruleset.unitTypes.getPtr(baseUnit.unitType);
            const std::string unitTypeLink =
                unitTypeObj != nullptr ? unitTypeObj->makeLink() : std::string{};
            builder.addText("{Unit type}: {" + baseUnit.unitType + "}", unitTypeLink);

            std::vector<std::string> stats;
            if (baseUnit.strength != 0) {
                stats.push_back(std::to_string(baseUnit.strength) + fonts::kStrength);
            }
            if (baseUnit.rangedStrength != 0) {
                stats.push_back(std::to_string(baseUnit.rangedStrength) + fonts::kRangedStrength);
                stats.push_back(std::to_string(baseUnit.range) + fonts::kRange);
            }
            if (baseUnit.movement != 0 &&
                !(unitTypeObj != nullptr && unitTypeObj->isAirUnit())) {
                stats.push_back(std::to_string(baseUnit.movement) + fonts::kMovement);
            }
            if (!stats.empty()) {
                builder.addText(gdx::str::join(stats, ", "));
            }

            if (baseUnit.cost > 0) {
                stats.clear();
                stats.push_back(std::to_string(baseUnit.cost) + fonts::kProduction);
                if (baseUnit.canBePurchasedWithStat(nullptr, models::stats::Stat::Gold)) {
                    stats.push_back(std::to_string(baseUnit.getCivilopediaGoldCost()) +
                                    fonts::kGold);
                }
                builder.addText(gdx::str::join(stats, "/", "{Cost}: "));
            }

            if (baseUnit.interceptRange > 0) {
                builder.addText("Air Intercept Range: [" +
                                std::to_string(baseUnit.interceptRange) + "]");
            }

            if (!baseUnit.replacementTextForUniques.empty()) {
                builder.space();
                builder.addText(baseUnit.replacementTextForUniques);
            } else {
                builder.addUniques(baseUnit, FormattedLineListBuilder::SeparatorType::Space, true);
            }

            if (baseUnit.requiredResource.has_value()) {
                builder.space();
                const models::ruleset::tile::TileResource* resource =
                    ruleset.tileResources.getPtr(*baseUnit.requiredResource);
                const bool isStockpiled = resource != nullptr && resource->isStockpiled();
                FormattedLineListBuilder::LineOverrides overrides;
                overrides.text =
                    getConsumesAmountString(*baseUnit.requiredResource, 1, isStockpiled);
                overrides.link = "Resources/" + *baseUnit.requiredResource;
                overrides.color = "#F42";
                builder.add(overrides);
            }

            if (baseUnit.uniqueTo.has_value()) {
                builder.space();
                builder.addText("Unique to [" + *baseUnit.uniqueTo + "]",
                                "Nation/" + *baseUnit.uniqueTo);
                if (baseUnit.replaces.has_value()) {
                    FormattedLineListBuilder::LineOverrides overrides;
                    overrides.text = "Replaces [" + *baseUnit.replaces + "]";
                    overrides.link = "Unit/" + *baseUnit.replaces;
                    overrides.indent = 1;
                    builder.add(overrides);
                }
            }

            if (baseUnit.requiredTech.has_value() || baseUnit.upgradesTo.has_value() ||
                baseUnit.obsoleteTech.has_value()) {
                builder.space();
            }
            if (baseUnit.requiredTech.has_value()) {
                builder.addText("Required tech: [" + *baseUnit.requiredTech + "]",
                                "Technology/" + *baseUnit.requiredTech);
            }

            std::vector<std::string> canUpgradeFrom;
            for (const auto& [unitKey, otherUnit] : ruleset.units) {
                const bool upgradesToThis =
                    otherUnit.upgradesTo == baseUnit.name ||
                    (otherUnit.upgradesTo.has_value() && otherUnit.upgradesTo == baseUnit.replaces);
                const bool matchesUniqueScope =
                    !otherUnit.uniqueTo.has_value() || otherUnit.uniqueTo == baseUnit.uniqueTo;
                if (upgradesToThis && matchesUniqueScope) {
                    canUpgradeFrom.push_back(unitKey);
                }
            }
            if (!canUpgradeFrom.empty()) {
                if (canUpgradeFrom.size() == 1) {
                    const std::string& first = canUpgradeFrom.front();
                    builder.addText("Can upgrade from [" + first + "]", "Unit/" + first);
                } else {
                    builder.space();
                    builder.addText("Can upgrade from:");
                    std::sort(canUpgradeFrom.begin(), canUpgradeFrom.end());
                    for (const std::string& unitName : canUpgradeFrom) {
                        FormattedLineListBuilder::LineOverrides overrides;
                        overrides.text = unitName;
                        overrides.link = "Unit/" + unitName;
                        overrides.indent = 2;
                        builder.add(overrides);
                    }
                    builder.space();
                }
            }

            if (baseUnit.upgradesTo.has_value()) {
                builder.addText("Upgrades to [" + *baseUnit.upgradesTo + "]",
                                "Unit/" + *baseUnit.upgradesTo);
            }
            if (baseUnit.obsoleteTech.has_value()) {
                builder.addText("Obsolete with [" + *baseUnit.obsoleteTech + "]",
                                "Technology/" + *baseUnit.obsoleteTech);
            }

            if (!baseUnit.promotions.empty()) {
                builder.space();
                std::size_t index = 0;
                const std::size_t total = baseUnit.promotions.size();
                for (const std::string& promo : baseUnit.promotions) {
                    std::string prefix;
                    if (total == 1) {
                        prefix = "{Free promotion:} ";
                    } else if (index == 0) {
                        prefix = "{Free promotions:} ";
                    }
                    // tr() not redundant as promotion names now can use []
                    std::string lineText = prefix + "{" + models::translations::tr(promo) + "}";
                    if (total > 1 && index != total - 1) {
                        lineText += ",";
                    }
                    FormattedLineListBuilder::LineOverrides overrides;
                    overrides.text = std::move(lineText);
                    overrides.link = "Promotions/" + promo;
                    overrides.indent = index == 0 ? 0 : 1;
                    builder.add(overrides);
                    ++index;
                }
            }

            std::vector<const models::ruleset::IRulesetObject*> seeAlso;
            for (const auto& [unitKey, otherUnit] : ruleset.units) {
                (void)unitKey;
                if (otherUnit.replaces == baseUnit.name ||
                    otherUnit.hasUniquesMentioning(baseUnit.name)) {
                    seeAlso.push_back(&otherUnit);
                }
            }
            builder.addSeeAlso(seeAlso);
        });
}

void BaseUnitDescriptions::addPixelUnitImage(FormattedLineListBuilder& builder,
                                             const models::ruleset::unit::BaseUnit& baseUnit) {
    const std::regex pixelUnitTexturePattern("TileSets/[^/]+/Units/" +
                                             escapeRegex(baseUnit.name));
    for (const auto& jsonLine : baseUnit.civilopediaText) {
        const FormattedLineData line = FormattedLineData::fromJson(jsonLine);
        if (!line.extraImage.empty() &&
            std::regex_match(line.extraImage, pixelUnitTexturePattern)) {
            return;
        }
    }

    const RuntimeHooks hooks = currentBaseUnitDescriptionsHooks();
    const models::metadata::GameSettings* settings = resolveSettings(hooks);
    if (settings == nullptr || !settings->unitSet.has_value() || settings->unitSet->empty() ||
        settings->pediaUnitArtSize < 1.0f) {
        return;
    }

    const std::string imageName = "TileSets/" + *settings->unitSet + "/Units/" + baseUnit.name;
    // Some units don't have Unit art (e.g. nukes)
    if (!resolveImageExists(hooks, imageName)) {
        return;
    }

    FormattedLineListBuilder::LineOverrides overrides;
    overrides.extraImage = imageName;
    overrides.imageSize = settings->pediaUnitArtSize;
    overrides.centered = true;
    builder.add(overrides);
    builder.separatorWithColor("GRAY");
}

std::vector<FormattedLineData> BaseUnitDescriptions::getUnitTypeCivilopediaTextLines(
    const models::ruleset::unit::UnitType& unitType,
    const models::ruleset::Ruleset& ruleset) {
    return FormattedLineListBuilder::buildCivilopediaText(
        ruleset, [&](FormattedLineListBuilder& builder) {
            auto getDomainLines = [&]() {
                FormattedLineListBuilder::LineOverrides headerOverrides;
                headerOverrides.text = "{Unit types}:";
                headerOverrides.header = 4;
                builder.add(headerOverrides);

                const auto myMovementType = unitType.getMovementType();
                for (const auto& [typeKey, otherType] : ruleset.unitTypes) {
                    (void)typeKey;
                    if (otherType.getMovementType() != myMovementType) {
                        continue;
                    }
                    if (!otherType.isUsedIn(ruleset)) {
                        continue;
                    }
                    builder.addText(otherType.name, otherType.makeLink());
                }
            };

            auto getUnitTypeLines = [&]() {
                if (const auto movementType = unitType.getMovementType();
                    movementType.has_value()) {
                    std::string color;
                    switch (*movementType) {
                        case models::ruleset::unit::UnitMovementType::Land:
                            color = "#ffc080";
                            break;
                        case models::ruleset::unit::UnitMovementType::Water:
                            color = "#80d0ff";
                            break;
                        case models::ruleset::unit::UnitMovementType::Air:
                            color = "#e0e0ff";
                            break;
                    }
                    const std::string& mtName =
                        models::ruleset::unit::UnitMovementTypeUtil::name(*movementType);
                    FormattedLineListBuilder::LineOverrides overrides;
                    overrides.text = "Domain: [" + mtName + "]";
                    overrides.link = "UnitType/Domain: [" + mtName + "]";
                    overrides.color = color;
                    builder.add(overrides);
                    builder.separator();
                }

                {
                    FormattedLineListBuilder::LineOverrides headerOverrides;
                    headerOverrides.text = "Units:";
                    headerOverrides.header = 4;
                    builder.add(headerOverrides);
                }
                for (const auto& [unitKey, unit] : ruleset.units) {
                    (void)unitKey;
                    if (unit.unitType != unitType.name) {
                        continue;
                    }
                    builder.addText(unit.name, unit.makeLink());
                }

                std::vector<const models::ruleset::unit::Promotion*> relevantPromotions;
                for (const auto& [promoKey, promotion] : ruleset.unitPromotions) {
                    (void)promoKey;
                    if (std::find(promotion.unitTypes.begin(), promotion.unitTypes.end(),
                                  unitType.name) != promotion.unitTypes.end()) {
                        relevantPromotions.push_back(&promotion);
                    }
                }
                if (!relevantPromotions.empty()) {
                    FormattedLineListBuilder::LineOverrides headerOverrides;
                    headerOverrides.text = "Promotions";
                    headerOverrides.header = 4;
                    builder.add(headerOverrides);
                    for (const auto* promotion : relevantPromotions) {
                        builder.addText(promotion->name, promotion->makeLink());
                    }
                }

                std::vector<models::ruleset::unique::Unique> unitTypeUniques;
                unitTypeUniques.reserve(unitType.uniques.size());
                for (const std::string& rawUnique : unitType.uniques) {
                    unitTypeUniques.emplace_back(
                        rawUnique, models::ruleset::unique::UniqueTarget::UnitType, unitType.name);
                }
                builder.addUniques(unitTypeUniques, FormattedLineListBuilder::SeparatorType::Line);
            };

            if (gdx::str::startsWith(unitType.name, "Domain: ")) {
                getDomainLines();
            } else {
                getUnitTypeLines();
            }
        });
}

void BaseUnitDescriptions::addUnitDifferences(FormattedLineListBuilder& builder,
                                              const models::ruleset::Ruleset& ruleset,
                                              const models::ruleset::unit::BaseUnit& originalUnit,
                                              const models::ruleset::unit::BaseUnit& betterUnit,
                                              bool linked,
                                              int indent) {
    for (const auto& [text, link] : getDifferences(ruleset, originalUnit, betterUnit)) {
        FormattedLineListBuilder::LineOverrides overrides;
        overrides.text = text;
        overrides.indent = indent;
        if (link.has_value()) {
            if (linked) {
                overrides.link = *link;
            } else {
                overrides.icon = *link;
            }
        }
        builder.add(overrides);
    }
}

std::vector<std::pair<std::string, std::optional<std::string>>>
BaseUnitDescriptions::getDifferences(const models::ruleset::Ruleset& ruleset,
                                     const models::ruleset::unit::BaseUnit& originalUnit,
                                     const models::ruleset::unit::BaseUnit& betterUnit) {
    std::vector<std::pair<std::string, std::optional<std::string>>> result;

    if (betterUnit.strength != originalUnit.strength) {
        result.emplace_back(std::string(fonts::kStrength) + " {[" +
                                std::to_string(betterUnit.strength) + "] vs [" +
                                std::to_string(originalUnit.strength) + "]}",
                            std::nullopt);
    }

    if (betterUnit.rangedStrength > 0 && originalUnit.rangedStrength == 0) {
        result.emplace_back(std::string("[Gained] ") + fonts::kRangedStrength + " [" +
                                std::to_string(betterUnit.rangedStrength) + "] " + fonts::kRange +
                                " [" + std::to_string(betterUnit.range) + "]",
                            std::nullopt);
    } else if (betterUnit.rangedStrength == 0 && originalUnit.rangedStrength > 0) {
        result.emplace_back(std::string("[Lost] ") + fonts::kRangedStrength + " [" +
                                std::to_string(originalUnit.rangedStrength) + "] " + fonts::kRange +
                                " [" + std::to_string(originalUnit.range) + "]",
                            std::nullopt);
    } else {
        if (betterUnit.rangedStrength != originalUnit.rangedStrength) {
            result.emplace_back(std::string(fonts::kRangedStrength) + " {[" +
                                    std::to_string(betterUnit.rangedStrength) + "] vs [" +
                                    std::to_string(originalUnit.rangedStrength) + "]}",
                                std::nullopt);
        }
        if (betterUnit.range != originalUnit.range) {
            result.emplace_back(std::string(fonts::kRange) + " {[" +
                                    std::to_string(betterUnit.range) + "] vs [" +
                                    std::to_string(originalUnit.range) + "]}",
                                std::nullopt);
        }
    }

    if (betterUnit.movement != originalUnit.movement) {
        result.emplace_back(std::string(fonts::kMovement) + " {[" +
                                std::to_string(betterUnit.movement) + "] vs [" +
                                std::to_string(originalUnit.movement) + "]}",
                            std::nullopt);
    }

    const auto& ignoreConditionals =
        models::ruleset::unique::GameContext::ignoreConditionalsContext();
    const auto originalResources = originalUnit.getResourceRequirementsPerTurn(&ignoreConditionals);
    const auto betterResources = betterUnit.getResourceRequirementsPerTurn(&ignoreConditionals);
    for (const auto& [resource, amount] : originalResources) {
        (void)amount;
        if (!betterResources.containsKey(resource)) {
            result.emplace_back("[" + resource + "] not required", "Resource/" + resource);
        }
    }

    // We return the unique text directly, so Nation.getUniqueUnitsText will not use the
    // auto-linking FormattedLine(Unique).
    if (!betterUnit.replacementTextForUniques.empty()) {
        result.emplace_back(betterUnit.replacementTextForUniques, std::nullopt);
    } else {
        for (const auto& unique : betterUnit.uniqueObjects()) {
            const bool inOriginal =
                std::find(originalUnit.uniques.begin(), originalUnit.uniques.end(), unique.text) !=
                originalUnit.uniques.end();
            if (inOriginal || unique.isHiddenToUsers()) {
                continue;
            }
            result.emplace_back(unique.text, std::nullopt);
        }
    }

    for (const auto& unique : originalUnit.uniqueObjects()) {
        const bool inBetter =
            std::find(betterUnit.uniques.begin(), betterUnit.uniques.end(), unique.text) !=
            betterUnit.uniques.end();
        if (inBetter || unique.isHiddenToUsers()) {
            continue;
        }
        // Need double translation of the "ability" here - unique texts may contain square brackets
        result.emplace_back("Lost ability (vs [" + originalUnit.name + "]): [" +
                                models::translations::tr(unique.getDisplayText()) + "]",
                            std::nullopt);
    }

    for (const std::string& promotionName : betterUnit.promotions) {
        if (originalUnit.promotions.contains(promotionName)) {
            continue;
        }
        const models::ruleset::unit::Promotion* promotion =
            ruleset.unitPromotions.getPtr(promotionName);
        if (promotion == nullptr) {
            result.emplace_back("{" + promotionName + "} ()", "Promotion/" + promotionName);
            continue;
        }
        const std::string effects = gdx::str::join(uniquesToDescription(*promotion), ", ");
        result.emplace_back("{" + promotionName + "} (" + effects + ")", promotion->makeLink());
    }

    return result;
}

std::shared_ptr<gdx::Table> BaseUnitDescriptions::getUpgradeInfoTable(
    const std::string& title,
    const models::ruleset::unit::BaseUnit& unitUpgrading,
    const models::ruleset::unit::BaseUnit& unitToUpgradeTo) {
    models::ruleset::Ruleset emptyRuleset;
    const models::ruleset::Ruleset* activeRuleset = unitToUpgradeTo.getRulesetPtr();
    if (activeRuleset == nullptr) {
        activeRuleset = unitUpgrading.getRulesetPtr();
    }
    if (activeRuleset == nullptr) {
        activeRuleset = &emptyRuleset;
    }

    const std::vector<FormattedLineData> info = FormattedLineListBuilder::buildCivilopediaText(
        *activeRuleset, [&](FormattedLineListBuilder& builder) {
            FormattedLineListBuilder::LineOverrides titleOverrides;
            titleOverrides.text = title;
            titleOverrides.color = "#FDA";
            titleOverrides.icon = unitToUpgradeTo.makeLink();
            titleOverrides.header = 5;
            builder.add(titleOverrides);
            addUnitDifferences(builder, *activeRuleset, unitUpgrading, unitToUpgradeTo);
        });

    const RuntimeHooks hooks = currentBaseUnitDescriptionsHooks();
    if (hooks.renderMarkup) {
        return hooks.renderMarkup(info, 400.0f);
    }
    return renderFallbackMarkupTable(info, 400.0f);
}

void BaseUnitDescriptions::registerModelHooks() {
    auto baseUnitHooks = models::ruleset::unit::BaseUnit::getRuntimeHooks();
    baseUnitHooks.getShortDescription =
        [](const models::ruleset::unit::BaseUnit& unit,
           const std::function<bool(const models::ruleset::unique::Unique&)>& excludeFilter) {
            return getShortDescription(unit, excludeFilter);
        };
    baseUnitHooks.getDescription = [](const models::ruleset::unit::BaseUnit& unit,
                                      const logic::city::City& city) {
        return getDescription(unit, city);
    };
    baseUnitHooks.getCivilopediaTextLines = [](const models::ruleset::unit::BaseUnit& unit,
                                               const models::ruleset::Ruleset& ruleset) {
        return FormattedLineData::toJsonList(getBaseUnitCivilopediaTextLines(unit, ruleset));
    };
    models::ruleset::unit::BaseUnit::setRuntimeHooks(std::move(baseUnitHooks));

    models::ruleset::unit::UnitType::Hooks unitTypeHooks;
    unitTypeHooks.isUsed = [](const models::ruleset::Ruleset& ruleset,
                              const std::string& unitTypeName) {
        for (const auto& [unitKey, unit] : ruleset.units) {
            (void)unitKey;
            if (unit.unitType == unitTypeName) {
                return true;
            }
        }
        return false;
    };
    unitTypeHooks.getRulesetUnitTypes = [](const models::ruleset::Ruleset& ruleset) {
        std::vector<models::ruleset::unit::UnitType> result;
        result.reserve(ruleset.unitTypes.size());
        for (const auto& [typeKey, unitType] : ruleset.unitTypes) {
            (void)typeKey;
            result.push_back(unitType);
        }
        return result;
    };
    unitTypeHooks.getCivilopediaTextLines = [](const models::ruleset::unit::UnitType& unitType,
                                               const models::ruleset::Ruleset& ruleset) {
        return FormattedLineData::toJsonList(getUnitTypeCivilopediaTextLines(unitType, ruleset));
    };
    models::ruleset::unit::UnitType::setHooks(std::move(unitTypeHooks));
}

void BaseUnitDescriptions::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(baseUnitDescriptionsHooksMutex());
    baseUnitDescriptionsHooksSlot() = std::move(hooks);
}

BaseUnitDescriptions::RuntimeHooks BaseUnitDescriptions::getRuntimeHooks() {
    return currentBaseUnitDescriptionsHooks();
}

void BaseUnitDescriptions::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(baseUnitDescriptionsHooksMutex());
    baseUnitDescriptionsHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::objectdescriptions
