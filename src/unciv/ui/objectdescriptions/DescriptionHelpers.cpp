#include "unciv/ui/objectdescriptions/DescriptionHelpers.hpp"

#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"

#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>

namespace unciv::ui::objectdescriptions {

LeadingSeparatorEmitter defaultLeadingSeparator() {
    return [](std::vector<FormattedLineData>& lines) {
        lines.emplace_back();
    };
}

std::vector<std::string>& uniquesToDescription(
    const models::ruleset::unique::IHasUniques& source,
    std::vector<std::string>& lineList,
    const std::function<bool(const models::ruleset::unique::Unique&)>& exclude) {
    for (const auto& unique : source.uniqueObjects()) {
        if (unique.isHiddenToUsers()) {
            continue;
        }
        if (exclude && exclude(unique)) {
            continue;
        }
        lineList.push_back(models::translations::tr(unique.getDisplayText()));
    }
    return lineList;
}

std::vector<std::string> uniquesToDescription(
    const models::ruleset::unique::IHasUniques& source,
    const std::function<bool(const models::ruleset::unique::Unique&)>& exclude) {
    std::vector<std::string> lineList;
    uniquesToDescription(source, lineList, exclude);
    return lineList;
}

std::vector<FormattedLineData> uniquesToCivilopediaTextLines(
    const models::ruleset::unique::IHasUniques& source,
    const LeadingSeparatorEmitter& leadingSeparator,
    bool colorConsumesResources,
    const std::function<bool(const models::ruleset::unique::Unique&)>& exclude,
    const models::ruleset::Ruleset* ruleset) {
    std::vector<FormattedLineData> result;
    uniquesToCivilopediaTextLines(source, result, leadingSeparator, colorConsumesResources, exclude,
                                  ruleset);
    return result;
}

void uniquesToCivilopediaTextLines(
    const models::ruleset::unique::IHasUniques& source,
    std::vector<FormattedLineData>& lineList,
    const LeadingSeparatorEmitter& leadingSeparator,
    bool colorConsumesResources,
    const std::function<bool(const models::ruleset::unique::Unique&)>& exclude,
    const models::ruleset::Ruleset* ruleset) {
    bool firstEmitted = false;
    for (const auto& unique : source.uniqueObjects()) {
        if (unique.isHiddenToUsers() || (exclude && exclude(unique))) {
            continue;
        }
        if (!firstEmitted) {
            firstEmitted = true;
            if (leadingSeparator) {
                leadingSeparator(lineList);
            }
        }
        // Optionally special-case ConsumesResources to give it a reddish color. Also ensures link
        // always points to the resource (the other constructor guesses the first object by name in
        // the Unique parameters).
        if (colorConsumesResources &&
            unique.type == models::ruleset::unique::UniqueType::ConsumesResources) {
            const std::string resourceParam =
                unique.params.size() > 1 ? unique.params[1] : std::string{};
            FormattedLineData::Params params;
            params.text = unique.getDisplayText();
            params.link = "Resources/" + resourceParam;
            params.color = "#F42";
            lineList.emplace_back(params);
        } else {
            lineList.emplace_back(unique, 0, ruleset);
        }
    }
}

std::string getConsumesAmountString(std::string_view resourceName,
                                    int amount,
                                    bool isStockpiled,
                                    int available) {
    std::string result = "{Consumes [" + std::to_string(amount) + "] [" +
                         std::string(resourceName) + "]}";
    if (isStockpiled) {
        result += " /";
        result += fonts::kTurn;
    }
    if (available >= 0) {
        result += " ({[" + std::to_string(available) + "] available})";
    }
    return result;
}

std::string getCostsAmountString(std::string_view resourceName, int amount, int available) {
    std::string result =
        "{Costs [" + std::to_string(amount) + "] [" + std::string(resourceName) + "]}";
    if (available >= 0) {
        result += " ({[" + std::to_string(available) + "] available})";
    }
    return result;
}

std::string toStringSigned(int value) {
    if (value > 0) {
        return "+" + models::translations::tr(value);
    }
    return models::translations::tr(value);
}

std::string formatDoubleKotlin(double value) {
    if (std::isnan(value)) {
        return "NaN";
    }
    if (std::isinf(value)) {
        return value < 0.0 ? "-Infinity" : "Infinity";
    }
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss << std::setprecision(15) << value;
    std::string result = oss.str();
    if (result.find('.') == std::string::npos && result.find('e') == std::string::npos &&
        result.find('E') == std::string::npos) {
        result += ".0";
    }
    return result;
}

std::string escapeRegex(std::string_view literal) {
    std::string escaped;
    escaped.reserve(literal.size() + 8u);
    for (const char ch : literal) {
        switch (ch) {
            case '\\':
            case '^':
            case '$':
            case '.':
            case '|':
            case '?':
            case '*':
            case '+':
            case '(':
            case ')':
            case '[':
            case ']':
            case '{':
            case '}':
                escaped.push_back('\\');
                escaped.push_back(ch);
                break;
            default:
                escaped.push_back(ch);
                break;
        }
    }
    return escaped;
}

} // namespace unciv::ui::objectdescriptions
