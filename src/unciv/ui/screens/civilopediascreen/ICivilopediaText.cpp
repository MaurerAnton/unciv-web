#include "unciv/ui/screens/civilopediascreen/ICivilopediaText.hpp"

#include "unciv/models/ruleset/Belief.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/Policy.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/RulesetObject.hpp"
#include "unciv/models/ruleset/Tutorial.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/ruleset/tech/Technology.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/ruleset/unit/Promotion.hpp"
#include "unciv/models/ruleset/unit/UnitNameGroup.hpp"
#include "unciv/models/ruleset/unit/UnitType.hpp"
#include "unciv/ui/screens/civilopediascreen/CivilopediaSubCategory.hpp"
#include "unciv/ui/screens/civilopediascreen/MarkupRenderer.hpp"
#include "unciv/ui/screens/civilopediascreen/SimpleCivilopediaText.hpp"

#include <cstddef>
#include <limits>
#include <utility>

namespace unciv::ui::screens::civilopediascreen {

namespace {

/**
 * Converts a model-layer `*SubCategory` struct (all of which expose `sortGroup` and `label`)
 * into the unified UI descriptor.
 */
template <typename SubCategoryT>
CivilopediaSubCategory fromModelSubCategory(const SubCategoryT& source) {
    CivilopediaSubCategory result;
    result.sortGroup = source.sortGroup;
    result.label = source.label;
    return result;
}

/**
 * Faithful port of the polymorphic `ICivilopediaText.getSubCategory` overrides in the model layer:
 * each ruleset object type maps its own sub-category struct into the unified descriptor.
 * Types without an override (Speed, Difficulty, Era, Victory, GlobalUniques, Personality) return
 * `std::nullopt`, exactly like the interface default.
 */
std::optional<CivilopediaSubCategory> subCategoryOfObject(
    const models::ruleset::IRulesetObject& object,
    const models::ruleset::Ruleset& ruleset) {
    if (const auto* building = dynamic_cast<const models::ruleset::Building*>(&object)) {
        return fromModelSubCategory(building->getSubCategory(ruleset));
    }
    if (const auto* unit = dynamic_cast<const models::ruleset::unit::BaseUnit*>(&object)) {
        return fromModelSubCategory(unit->getSubCategory(ruleset));
    }
    if (const auto* promotion = dynamic_cast<const models::ruleset::unit::Promotion*>(&object)) {
        return fromModelSubCategory(promotion->getSubCategory(ruleset));
    }
    if (const auto* nameGroup =
            dynamic_cast<const models::ruleset::unit::UnitNameGroup*>(&object)) {
        return fromModelSubCategory(nameGroup->getSubCategory(ruleset));
    }
    if (const auto* nation = dynamic_cast<const models::ruleset::nation::Nation*>(&object)) {
        return fromModelSubCategory(nation->getSubCategory(ruleset));
    }
    if (const auto* policy = dynamic_cast<const models::ruleset::Policy*>(&object)) {
        return fromModelSubCategory(policy->getSubCategory(ruleset));
    }
    if (const auto* belief = dynamic_cast<const models::ruleset::Belief*>(&object)) {
        return fromModelSubCategory(belief->getSubCategory(ruleset));
    }
    if (const auto* terrain = dynamic_cast<const models::ruleset::tile::Terrain*>(&object)) {
        return fromModelSubCategory(terrain->getSubCategory(ruleset));
    }
    if (const auto* resource = dynamic_cast<const models::ruleset::tile::TileResource*>(&object)) {
        return fromModelSubCategory(resource->getSubCategory(ruleset));
    }
    if (const auto* improvement =
            dynamic_cast<const models::ruleset::tile::TileImprovement*>(&object)) {
        return fromModelSubCategory(improvement->getSubCategory(ruleset));
    }
    if (const auto* technology = dynamic_cast<const models::ruleset::tech::Technology*>(&object)) {
        return fromModelSubCategory(technology->getSubCategory(ruleset));
    }
    if (const auto* tutorial = dynamic_cast<const models::ruleset::Tutorial*>(&object)) {
        return fromModelSubCategory(tutorial->getSubCategory(ruleset));
    }
    return std::nullopt;
}

} // namespace

// --- ICivilopediaText defaults ---

std::optional<FormattedLine> ICivilopediaText::getCivilopediaTextHeader() const {
    // if (this is INamed) FormattedLine(name, icon = makeLink(), header = 2) else null
    const models::stats::INamed* named = asINamed();
    if (named == nullptr) return std::nullopt;
    FormattedLine::Params params;
    params.text = named->name;
    params.icon = makeLink();
    params.header = 2;
    return FormattedLine(params);
}

std::vector<FormattedLine> ICivilopediaText::getCivilopediaTextLines(
    const models::ruleset::Ruleset& ruleset) const {
    (void)ruleset;
    return {};
}

std::shared_ptr<gdx::Table> ICivilopediaText::renderCivilopediaText(
    float labelWidth,
    const CivilopediaLinkAction& linkAction) const {
    return MarkupRenderer::render(getCivilopediaText(),
                                  labelWidth,
                                  MarkupRenderer::defaultPadding,
                                  FormattedLine::IconDisplay::All,
                                  linkAction);
}

std::shared_ptr<ICivilopediaText> ICivilopediaText::assembleCivilopediaText(
    const models::ruleset::Ruleset& ruleset) const {
    std::vector<FormattedLine> newLines;
    const std::vector<FormattedLine>& outerLines = getCivilopediaText();
    newLines.reserve(outerLines.size() + 4);

    bool middleDone = false;
    bool outerNotEmpty = false;

    if (const auto header = getCivilopediaTextHeader(); header.has_value()) {
        newLines.push_back(*header);
        FormattedLine::Params separatorParams;
        separatorParams.separator = true;
        newLines.emplace_back(separatorParams);
    }

    for (const FormattedLine& next : outerLines) {
        if (!middleDone && !next.isEmpty() && next.linkType() != FormattedLine::LinkType::None) {
            middleDone = true;
            if (outerNotEmpty) {
                newLines.emplace_back();
            }
            const auto generated = getCivilopediaTextLines(ruleset);
            newLines.insert(newLines.end(), generated.begin(), generated.end());
            newLines.emplace_back();
        }
        outerNotEmpty = true;
        newLines.push_back(next);
    }

    if (!middleDone) {
        if (outerNotEmpty) {
            newLines.emplace_back();
        }
        const auto generated = getCivilopediaTextLines(ruleset);
        newLines.insert(newLines.end(), generated.begin(), generated.end());
    }

    // if (this is IRulesetObject && ruleset.mods.size > 1 && originRuleset.isNotEmpty())
    if (const auto* rulesetObject = asRulesetObject();
        rulesetObject != nullptr && ruleset.mods.size() > 1 &&
        !rulesetObject->originRuleset.empty()) {
        newLines.emplace_back();
        FormattedLine::Params params;
        params.text = "Mod: [" + rulesetObject->originRuleset + "]";
        params.starred = true;
        params.color = "#daa520";
        newLines.emplace_back(params);
    }

    return std::make_shared<SimpleCivilopediaText>(std::move(newLines));
}

int ICivilopediaText::getSortGroup(const models::ruleset::Ruleset& ruleset) const {
    if (const auto subCategory = getSubCategory(ruleset); subCategory.has_value()) {
        return subCategory->sortGroup;
    }
    return 0;
}

std::optional<CivilopediaSubCategory> ICivilopediaText::getSubCategory(
    const models::ruleset::Ruleset& ruleset) const {
    (void)ruleset;
    return std::nullopt;
}

std::string ICivilopediaText::getIconName() const {
    // if (this is INamed) name else ""
    if (const models::stats::INamed* named = asINamed(); named != nullptr) {
        return named->name;
    }
    return "";
}

bool ICivilopediaText::isHiddenFromCivilopedia(const logic::GameInfo* gameInfo,
                                               const models::ruleset::Ruleset& ruleset) const {
    // `obj !is IHasUniques || !obj.isHiddenFromCivilopedia(gameInfo, ruleset)` - objects without
    // uniques are never hidden, which is the default for this interface.
    (void)gameInfo;
    (void)ruleset;
    return false;
}

// --- RulesetObjectCivilopediaText ---

RulesetObjectCivilopediaText::RulesetObjectCivilopediaText(
    const models::ruleset::IRulesetObject& object)
    : object_(&object), lines_(formattedLinesFromJson(object.civilopediaText)) {}

RulesetObjectCivilopediaText::RulesetObjectCivilopediaText(
    std::shared_ptr<const models::ruleset::IRulesetObject> ownedObject)
    : object_(ownedObject.get()),
      owned_(std::move(ownedObject)),
      lines_(formattedLinesFromJson(object_->civilopediaText)) {}

const std::vector<FormattedLine>& RulesetObjectCivilopediaText::getCivilopediaText() const {
    return lines_;
}

void RulesetObjectCivilopediaText::setCivilopediaText(std::vector<FormattedLine> lines) {
    lines_ = std::move(lines);
}

std::optional<FormattedLine> RulesetObjectCivilopediaText::getCivilopediaTextHeader() const {
    // Model override first (Belief, Speed, Personality, ...), else the interface default.
    if (const auto header = object_->getCivilopediaTextHeader(); header.has_value()) {
        return FormattedLine::fromJson(*header);
    }
    return ICivilopediaText::getCivilopediaTextHeader();
}

std::vector<FormattedLine> RulesetObjectCivilopediaText::getCivilopediaTextLines(
    const models::ruleset::Ruleset& ruleset) const {
    return formattedLinesFromJson(object_->getCivilopediaTextLines(ruleset));
}

std::shared_ptr<ICivilopediaText> RulesetObjectCivilopediaText::assembleCivilopediaText(
    const models::ruleset::Ruleset& ruleset) const {
    // The model layer already merges json lines, header lines, automatic lines and the origin
    // mod attribution (`IRulesetObject::assembleCivilopediaTextLines`).
    return std::make_shared<SimpleCivilopediaText>(
        formattedLinesFromJson(object_->assembleCivilopediaTextLines(ruleset)));
}

std::string RulesetObjectCivilopediaText::makeLink() const {
    return object_->makeLink();
}

int RulesetObjectCivilopediaText::getSortGroup(const models::ruleset::Ruleset& ruleset) const {
    return object_->getSortGroup(ruleset);
}

std::optional<CivilopediaSubCategory> RulesetObjectCivilopediaText::getSubCategory(
    const models::ruleset::Ruleset& ruleset) const {
    return subCategoryOfObject(*object_, ruleset);
}

std::string RulesetObjectCivilopediaText::getIconName() const {
    return object_->getIconName();
}

bool RulesetObjectCivilopediaText::isHiddenFromCivilopedia(
    const logic::GameInfo* gameInfo,
    const models::ruleset::Ruleset& ruleset) const {
    return object_->isHiddenFromCivilopedia(gameInfo, &ruleset);
}

const models::stats::INamed* RulesetObjectCivilopediaText::asINamed() const {
    return dynamic_cast<const models::stats::INamed*>(object_);
}

// --- UnitTypeCivilopediaText ---

UnitTypeCivilopediaText::UnitTypeCivilopediaText(
    std::shared_ptr<const models::ruleset::unit::UnitType> unitType)
    : unitType_(unitType.get()),
      owned_(std::move(unitType)),
      lines_(formattedLinesFromJson(unitType_->civilopediaText)) {}

UnitTypeCivilopediaText::UnitTypeCivilopediaText(
    const models::ruleset::unit::UnitType& unitType)
    : unitType_(&unitType), lines_(formattedLinesFromJson(unitType.civilopediaText)) {}

const std::vector<FormattedLine>& UnitTypeCivilopediaText::getCivilopediaText() const {
    return lines_;
}

void UnitTypeCivilopediaText::setCivilopediaText(std::vector<FormattedLine> lines) {
    lines_ = std::move(lines);
}

std::optional<FormattedLine> UnitTypeCivilopediaText::getCivilopediaTextHeader() const {
    // UnitType has no header override upstream, so the interface default applies
    // (`FormattedLine(name, icon = makeLink(), header = 2)`).
    return ICivilopediaText::getCivilopediaTextHeader();
}

std::vector<FormattedLine> UnitTypeCivilopediaText::getCivilopediaTextLines(
    const models::ruleset::Ruleset& ruleset) const {
    return formattedLinesFromJson(unitType_->getCivilopediaTextLines(ruleset));
}

std::string UnitTypeCivilopediaText::makeLink() const {
    return unitType_->makeLink();
}

int UnitTypeCivilopediaText::getSortGroup(const models::ruleset::Ruleset& ruleset) const {
    return unitType_->getSortGroup(ruleset);
}

std::optional<CivilopediaSubCategory> UnitTypeCivilopediaText::getSubCategory(
    const models::ruleset::Ruleset& ruleset) const {
    (void)ruleset;
    return fromModelSubCategory(unitType_->getSubCategory());
}

std::string UnitTypeCivilopediaText::getIconName() const {
    // UnitType is INamed, so the interface default returns its name.
    return unitType_->name;
}

const models::stats::INamed* UnitTypeCivilopediaText::asINamed() const {
    return unitType_;
}

bool UnitTypeCivilopediaText::isHiddenFromCivilopedia(
    const logic::GameInfo* gameInfo,
    const models::ruleset::Ruleset& ruleset) const {
    // `UnitType` does not expose `IHasUniques::isHiddenFromCivilopedia`, so the equivalent
    // check is reproduced: `HiddenFromCivilopedia` uniques, then the interface default.
    (void)gameInfo;
    for (const std::string& raw : unitType_->uniques) {
        const models::ruleset::unique::Unique unique(
            raw, models::ruleset::unique::UniqueTarget::UnitType, unitType_->name);
        if (unique.type.has_value() &&
            *unique.type == models::ruleset::unique::UniqueType::HiddenFromCivilopedia) {
            return true;
        }
    }
    return false;
}

// --- Raw JSON helpers ---

FormattedLine formattedLineFromJson(const nlohmann::json& entry) {
    return FormattedLine::fromJson(entry);
}

std::vector<FormattedLine> formattedLinesFromJson(const std::vector<nlohmann::json>& entries) {
    std::vector<FormattedLine> result;
    result.reserve(entries.size());
    for (const nlohmann::json& entry : entries) {
        result.push_back(FormattedLine::fromJson(entry));
    }
    return result;
}

} // namespace unciv::ui::screens::civilopediascreen
