#include "unciv/ui/screens/devconsole/ConsoleTriggerAction.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/RulesetObject.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/validation/RulesetErrorList.hpp"
#include "unciv/models/ruleset/validation/UniqueValidator.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/screens/devconsole/DevConsolePopup.hpp"

#include <algorithm>
#include <utility>

namespace unciv::ui::screens::devconsole {

namespace {

std::string capitalizeFirstAscii(const std::string& text) {
    if (text.empty()) {
        return text;
    }
    std::string out = text;
    if (out[0] >= 'a' && out[0] <= 'z') {
        out[0] = static_cast<char>(out[0] - ('a' - 'A'));
    }
    return out;
}

logic::civilization::Civilization* resolveTileOwner(const logic::map::tile::Tile* tile) {
    if (tile == nullptr) {
        return nullptr;
    }
    if (logic::civilization::Civilization* owner = tile->getOwner()) {
        return owner;
    }
    if (const logic::city::City* city = tile->getCity()) {
        return city->civ;
    }
    return nullptr;
}

} // namespace

// --- Nested ConsoleRulesetObject ---

class ConsoleTriggerAction::ConsoleRulesetObject : public models::ruleset::RulesetObject {
public:
    explicit ConsoleRulesetObject(models::ruleset::unique::UniqueTarget targetType)
        : targetType_(targetType) {
        name = "DevConsole";
    }

    ~ConsoleRulesetObject() override = default;

    models::ruleset::unique::UniqueTarget getUniqueTarget() const override {
        return targetType_;
    }

    std::string makeLink() const override {
        return "";
    }

private:
    models::ruleset::unique::UniqueTarget targetType_;
};

// --- ConsoleTriggerAction ---

ConsoleTriggerAction::ConsoleTriggerAction(const std::string& topLevelCommand)
    : ConsoleAction(getFormat(topLevelCommand), getAction(topLevelCommand)) {}

std::optional<std::string> ConsoleTriggerAction::autocomplete(
    DevConsolePopup& console,
    const std::vector<CliInput>& params) {
    console.showUniqueBuilderButton();
    return ConsoleAction::autocomplete(console, params);
}

std::string ConsoleTriggerAction::getFormat(const std::string& topLevelCommand) {
    const std::string capitalized = capitalizeFirstAscii(topLevelCommand);
    return topLevelCommand + " activatetrigger <triggeredUnique|triggered" + capitalized +
           "UniqueTemplate> [uniqueParam]...";
}

ConsoleAction::ActionCallback ConsoleTriggerAction::getAction(const std::string& topLevelCommand) {
    const models::ruleset::unique::UniqueTarget targetType =
        (topLevelCommand == "unit")
            ? models::ruleset::unique::UniqueTarget::UnitTriggerable
            : models::ruleset::unique::UniqueTarget::Triggerable;

    return [topLevelCommand, targetType](
               DevConsolePopup& console,
               const std::vector<CliInput>& params) -> DevConsoleResponse {
        std::deque<CliInput> paramStack(params.begin(), params.end());

        logic::city::City* city = nullptr;
        try {
            city = &console.getSelectedCity();
        } catch (const ConsoleErrorException&) {
            if (topLevelCommand == "city") {
                throw;
            }
            city = nullptr;
        }

        logic::map::mapunit::MapUnit* unit = nullptr;
        try {
            unit = &console.getSelectedUnit();
        } catch (const ConsoleErrorException&) {
            if (topLevelCommand == "unit") {
                throw;
            }
            unit = nullptr;
        }

        logic::map::tile::Tile* tile = nullptr;
        try {
            tile = &console.getSelectedTile();
        } catch (const ConsoleErrorException&) {
            if (topLevelCommand == "tile") {
                throw;
            }
            tile = nullptr;
        }

        logic::civilization::Civilization* civ = getCiv(console, topLevelCommand, paramStack);
        if (civ == nullptr && city != nullptr) {
            civ = city->civ;
        }
        if (civ == nullptr && unit != nullptr) {
            civ = unit->civ;
        }
        if (civ == nullptr && tile != nullptr) {
            civ = resolveTileOwner(tile);
        }
        if (civ == nullptr) {
            throw ConsoleErrorException("A trigger command needs a Civilization from some source");
        }

        const auto [unique, hint] = getUnique(console, topLevelCommand, paramStack, targetType);
        const std::optional<logic::map::tile::Tile*> triggerTile =
            tile != nullptr ? std::optional<logic::map::tile::Tile*>(tile) : std::nullopt;

        const bool triggered = models::ruleset::unique::UniqueTriggerActivation::triggerUnique(
            unique,
            *civ,
            city,
            unit,
            triggerTile,
            std::optional<std::string>{},
            std::optional<std::string>("due to cheating"));

        if (!triggered) {
            return DevConsoleResponse::error("The `triggerUnique` call failed\n" + hint);
        }
        if (hint.empty()) {
            return DevConsoleResponse::OK;
        }
        return DevConsoleResponse::hint(hint);
    };
}

logic::civilization::Civilization* ConsoleTriggerAction::getCiv(
    DevConsolePopup& console,
    const std::string& topLevelCommand,
    std::deque<CliInput>& paramStack) {
    if (topLevelCommand != "civ") {
        return nullptr;
    }
    // Came from `civ activatetrigger`: civ is optional, defaulting to WorldScreen selected.
    if (paramStack.empty()) {
        // Missing any param needs a throw, let the unique getter handle that.
        return nullptr;
    }
    const CliInput& name = paramStack.front();
    logic::civilization::Civilization* civ = console.getCivByNameOrNull(name);
    if (civ == nullptr) {
        return &console.getSelectedCiv();
    }
    // Name was good - remove from deque
    paramStack.pop_front();
    return civ;
}

std::pair<models::ruleset::unique::Unique, std::string> ConsoleTriggerAction::getUnique(
    DevConsolePopup& console,
    const std::string& topLevelCommand,
    std::deque<CliInput>& paramStack,
    models::ruleset::unique::UniqueTarget targetType) {
    if (paramStack.empty()) {
        throw ConsoleErrorException("Parameter triggeredUnique missing");
    }

    CliInput uniqueText = paramStack.front().toMethod(CliInput::Method::Quoted);
    paramStack.pop_front();

    const models::ruleset::unique::UniqueType uniqueType = getUniqueType(uniqueText, targetType);
    if (!paramStack.empty() &&
        !uniqueText.equals(models::ruleset::unique::UniqueTypeUtil::text(uniqueType))) {
        // Simplification: specify either a fully formatted Unique or template + replacements
        std::vector<std::string> replacementParams;
        replacementParams.reserve(paramStack.size());
        for (const CliInput& item : paramStack) {
            replacementParams.push_back(item.originalUnquoted());
        }
        const std::string filled = models::translations::fillPlaceholders(
            models::ruleset::unique::UniqueTypeUtil::placeholderText(uniqueType),
            replacementParams);
        uniqueText = CliInput(filled, CliInput::Method::Quoted);
    }

    models::ruleset::unique::Unique unique(
        uniqueText.content,
        std::optional<models::ruleset::unique::UniqueTarget>(targetType),
        std::optional<std::string>("DevConsole"));

    // Validate the found Unique
    models::ruleset::validation::UniqueValidator validator(console.gameInfo->ruleset);
    ConsoleRulesetObject container(targetType);
    const models::ruleset::validation::RulesetErrorList errors =
        validator.checkUnique(unique, &container);
    if (!errors.isNotOK()) {
        return {unique, errors.getErrorText(true)};
    }

    // Errors - is deprecation the only problem?
    bool onlyDeprecated = true;
    for (const models::ruleset::validation::RulesetError& err : errors) {
        if (err.errorSeverityToReport !=
                models::ruleset::validation::RulesetErrorSeverity::ErrorOptionsOnly ||
            !gdx::str::contains(err.text, "deprecated")) {
            onlyDeprecated = false;
            break;
        }
    }
    if (!onlyDeprecated) {
        throw ConsoleUniqueErrorException(errors.getErrorText(true));
    }

    // Yes: Replace console text field with the deprecation annotation's recommendation
    std::optional<std::string> replaceWith;
    if (unique.type.has_value()) {
        const auto& annotation =
            models::ruleset::unique::UniqueTypeUtil::getDeprecationAnnotation(*unique.type);
        if (annotation.has_value()) {
            replaceWith = annotation->replaceWith.expression;
        }
    }
    if (replaceWith.has_value()) {
        const std::vector<std::string> originalPlaceholders =
            models::translations::getPlaceholderParameters(unique.text);
        const std::vector<std::string> replacementPlaceholders =
            models::translations::getPlaceholderParameters(*replaceWith);
        if (originalPlaceholders.size() == replacementPlaceholders.size()) {
            *replaceWith =
                models::translations::fillPlaceholders(*replaceWith, originalPlaceholders);
        }
        console.textField->setText(topLevelCommand + " activatetrigger \"" + *replaceWith + "\"");
        console.textField->setCursorPosition(1000);
    }

    // ... and return the Unique plus the error as hint
    return {unique, errors.getErrorText(true)};
}

models::ruleset::unique::UniqueType ConsoleTriggerAction::getUniqueType(
    const CliInput& param,
    models::ruleset::unique::UniqueTarget targetType) {
    const CliInput filterText(
        models::translations::getPlaceholderText(param.content), param.method);

    std::vector<models::ruleset::unique::UniqueType> uniqueTypes;
    uniqueTypes.reserve(4);
    for (const models::ruleset::unique::UniqueType candidate :
         models::ruleset::unique::UniqueTypeUtil::entries()) {
        if (CliInput(models::ruleset::unique::UniqueTypeUtil::placeholderText(candidate),
                     param.method) == filterText) {
            uniqueTypes.push_back(candidate);
            if (uniqueTypes.size() >= 4) {
                break;
            }
        }
    }

    if (uniqueTypes.empty()) {
        throw ConsoleUniqueErrorException("`" + param.toString() + "` not found in UniqueTypes");
    }
    if (uniqueTypes.size() > 1) {
        std::vector<std::string> texts;
        texts.reserve(uniqueTypes.size());
        for (const models::ruleset::unique::UniqueType item : uniqueTypes) {
            texts.push_back(models::ruleset::unique::UniqueTypeUtil::text(item));
        }
        std::string joined;
        const std::size_t limit = std::min<std::size_t>(3, texts.size());
        for (std::size_t i = 0; i < limit; ++i) {
            if (i > 0) {
                joined.append(", ");
            }
            joined.append(texts[i]);
        }
        if (texts.size() > 3) {
            joined.append(", ...");
        }
        throw ConsoleUniqueErrorException(
            "`" + param.toString() + "` has ambiguous UniqueType: " + joined + "?");
    }

    const models::ruleset::unique::UniqueType uniqueType = uniqueTypes.front();
    if (models::ruleset::unique::UniqueTypeUtil::canAcceptUniqueTarget(uniqueType, targetType)) {
        return uniqueType;
    }
    throw ConsoleUniqueErrorException("`" + param.toString() + "` is not a Triggerable");
}

} // namespace unciv::ui::screens::devconsole
