#include "desktop/UniqueDocsWriter.hpp"

#include "desktop/DesktopLauncher.hpp"
#include "gdx/FilesAndNet.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/map/mapunit/MapUnitCache.hpp"
#include "unciv/models/ruleset/unique/Countables.hpp"
#include "unciv/models/ruleset/unique/UniqueFlag.hpp"
#include "unciv/models/ruleset/unique/UniqueParameterType.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <exception>
#include <fstream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <utility>

#include <nlohmann/json.hpp>

namespace unciv::app::desktop {

namespace {

using models::ruleset::unique::Countables;
using models::ruleset::unique::CountablesUtil;
using models::ruleset::unique::ModifierType;
using models::ruleset::unique::UniqueFlag;
using models::ruleset::unique::UniqueFlagSet;
using models::ruleset::unique::UniqueParameterType;
using models::ruleset::unique::UniqueParameterTypeUtil;
using models::ruleset::unique::UniqueTarget;
using models::ruleset::unique::UniqueTargetSet;
using models::ruleset::unique::UniqueTargetUtil;
using models::ruleset::unique::UniqueType;
using models::ruleset::unique::UniqueTypeUtil;

std::string readUtf8FileStrict(const std::string& filePath) {
    std::ifstream in(filePath, std::ios::binary);
    if (!in) {
        throw std::runtime_error("Cannot open file for reading: " + filePath);
    }
    std::ostringstream oss;
    oss << in.rdbuf();
    if (in.bad()) {
        throw std::runtime_error("I/O error reading file: " + filePath);
    }
    return oss.str();
}

void writeUtf8FileStrict(const std::string& filePath, const std::string& content) {
    std::ofstream out(filePath, std::ios::binary | std::ios::trunc);
    if (!out) {
        throw std::runtime_error("Cannot open file for writing: " + filePath);
    }
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    out.flush();
    if (!out) {
        throw std::runtime_error("I/O error writing file: " + filePath);
    }
}

// Mirrors Kotlin `char.category == '.'.category` (Unicode General Category Po: Other_Punctuation).
bool isOtherPunctuationAscii(char ch) noexcept {
    switch (ch) {
        case '!':
        case '"':
        case '#':
        case '%':
        case '&':
        case '\'':
        case '*':
        case ',':
        case '.':
        case '/':
        case ':':
        case ';':
        case '?':
        case '@':
        case '\\':
            return true;
        default:
            return false;
    }
}

std::vector<std::string> buildParamExamples(UniqueType uniqueType) {
    const auto& paramTypeMap = UniqueParameterTypeUtil::parameterTypeMap(uniqueType);
    std::vector<std::string> paramExamples;
    paramExamples.reserve(paramTypeMap.size());
    for (const auto& alternatives : paramTypeMap) {
        if (!alternatives.empty()) {
            paramExamples.push_back(UniqueParameterTypeUtil::docExample(alternatives.front()));
        } else {
            paramExamples.emplace_back("");
        }
    }
    return paramExamples;
}

} // namespace

std::vector<UniqueTarget> UniqueDocsWriter::allTargets(UniqueTarget target) {
    std::vector<UniqueTarget> result;
    if (showInheritedTargets) {
        if (const auto parent = UniqueTargetUtil::inheritsFrom(target); parent.has_value()) {
            std::vector<UniqueTarget> inherited = allTargets(*parent);
            result.insert(result.end(), inherited.begin(), inherited.end());
        }
    }
    result.push_back(target);
    return result;
}

std::vector<UniqueTarget> UniqueDocsWriter::allTargets(UniqueType uniqueType) {
    gdx::OrderedSet<UniqueTarget> distinctTargets;
    for (UniqueTarget direct : UniqueTypeUtil::targetTypes(uniqueType)) {
        for (UniqueTarget expanded : allTargets(direct)) {
            distinctTargets.insert(expanded);
        }
    }
    return distinctTargets.toVector();
}

std::vector<UniqueType> UniqueDocsWriter::allUniqueTypes(UniqueTarget target) {
    std::vector<UniqueType> result;
    for (UniqueType uniqueType : UniqueTypeUtil::entries()) {
        if (UniqueTypeUtil::targetTypes(uniqueType).contains(target)) {
            result.push_back(uniqueType);
        }
    }
    return result;
}

std::string UniqueDocsWriter::toLink(const std::string& str) const {
    const std::vector<std::string> parts = gdx::str::split(str, ' ');
    std::vector<std::string> lowered;
    lowered.reserve(parts.size());
    for (const std::string& part : parts) {
        lowered.push_back(gdx::str::toLower(part));
    }
    return "#" + gdx::str::join(lowered, "-");
}

std::string UniqueDocsWriter::escapeHtml(std::string_view input, int indent) {
    std::string out;
    out.reserve(input.size() + static_cast<std::size_t>(std::max(0, indent)) + 6U);
    const std::string indentTabs(static_cast<std::size_t>(std::max(0, indent)), '\t');

    bool inCodeBlock = false;
    for (const char ch : input) {
        switch (ch) {
            case '`':
                inCodeBlock = !inCodeBlock;
                out.push_back('`');
                break;
            case '&':
                out.append("&amp;");
                break;
            case '<':
                out.append(inCodeBlock ? "<" : "&lt;");
                break;
            case '>':
                out.append(inCodeBlock ? ">" : "&gt;");
                break;
            case '\n':
                out.append("\n\n");
                out.append(indentTabs);
                break;
            default:
                out.push_back(ch);
                break;
        }
    }
    return out;
}

void UniqueDocsWriter::write() const {
    write(uniqueTypesFileName, countablesFileName, schemaFileName);
}

void UniqueDocsWriter::write(const std::string& uniqueTypesPath,
                             const std::string& countablesPath,
                             const std::string& schemaPath) const {
    writeUniqueTypes(uniqueTypesPath);
    writeCountables(countablesPath);
    writeSchema(schemaPath);
}

void UniqueDocsWriter::writeUniqueTypes(const std::string& targetPath) {
    // Ordered by UniqueTarget enum ordinal (source declaration order).
    std::map<UniqueTarget, std::vector<UniqueType>> targetTypesToUniques;

    if (showUniqueOnOneTarget) {
        // Output each unique only once under the allowed UniqueTarget with the lowest enum ordinal.
        for (UniqueType uniqueType : UniqueTypeUtil::entries()) {
            const UniqueTargetSet& targets = UniqueTypeUtil::targetTypes(uniqueType);
            if (!targets.empty()) {
                const UniqueTarget minTarget = *targets.begin();
                targetTypesToUniques[minTarget].push_back(uniqueType);
            }
        }
    } else {
        // List every UniqueType under each of the target groups it is applicable to.
        for (UniqueTarget target : UniqueTargetUtil::entries()) {
            gdx::OrderedSet<UniqueType> collected;
            for (UniqueTarget inheritedTarget : allTargets(target)) {
                for (UniqueType uniqueType : allUniqueTypes(inheritedTarget)) {
                    collected.insert(uniqueType);
                }
            }
            targetTypesToUniques.emplace(target, collected.toVector());
        }
    }

    const std::size_t capacity =
        25U + targetTypesToUniques.size() +
        UniqueTypeUtil::entries().size() * (showUniqueOnOneTarget ? 3U : 16U);
    std::vector<std::string> lines;
    lines.reserve(capacity);

    lines.emplace_back("# Uniques");
    lines.emplace_back("An overview of uniques can be found [here](../Developers/Uniques.md)");
    lines.emplace_back(
        "\nSimple unique parameters are explained by mouseover. Complex parameters are explained in [Unique parameter types](Unique-parameters.md)");
    lines.emplace_back("");

    const auto& unitMovementUniques = logic::map::mapunit::MapUnitCache::unitMovementUniques();
    const std::string& speedModifierText = UniqueTypeUtil::text(UniqueType::ModifiedByGameSpeed);
    const std::string& progressModifierText =
        UniqueTypeUtil::text(UniqueType::ModifiedByGameProgress);

    for (const auto& [targetType, uniqueTypes] : targetTypesToUniques) {
        if (uniqueTypes.empty()) continue;

        lines.push_back("## " + UniqueTargetUtil::name(targetType) + " uniques");

        const std::string& targetDoc = UniqueTargetUtil::documentationString(targetType);
        if (!targetDoc.empty()) {
            lines.push_back("!!! note \"\"\n\n    " + targetDoc + "\n");
        }

        for (UniqueType uniqueType : uniqueTypes) {
            if (UniqueTypeUtil::getDeprecationAnnotation(uniqueType).has_value()) continue;

            const std::string& rawText = UniqueTypeUtil::text(uniqueType);
            const std::string uniqueText =
                (UniqueTargetUtil::modifierType(targetType) != ModifierType::None)
                    ? ("&lt;" + rawText + "&gt;")
                    : rawText;

            // Collapsible material mkdocs block
            lines.push_back("??? example  \"" + uniqueText + "\"");

            if (const auto& docDesc = UniqueTypeUtil::docDescription(uniqueType);
                docDesc.has_value()) {
                lines.push_back("\t" + escapeHtml(*docDesc, 1) + "\n");
            }

            const auto& paramTypeMap = UniqueParameterTypeUtil::parameterTypeMap(uniqueType);
            if (!paramTypeMap.empty()) {
                const std::vector<std::string> paramExamples = buildParamExamples(uniqueType);
                lines.push_back("\tExample: \"" +
                                models::translations::fillPlaceholders(uniqueText, paramExamples) +
                                "\"\n");
            }

            const UniqueFlagSet& uFlags = UniqueTypeUtil::flags(uniqueType);
            if (uFlags.contains(UniqueFlag::AcceptsSpeedModifier)) {
                lines.push_back("\tThis unique's effect can be modified with &lt;" +
                                speedModifierText + "&gt;\n");
            }
            if (uFlags.contains(UniqueFlag::AcceptsGameProgressModifier)) {
                lines.push_back("\tThis unique's effect can be modified with &lt;" +
                                progressModifierText + "&gt;\n");
            }
            if (unitMovementUniques.contains(uniqueType)) {
                lines.emplace_back(
                    "\tDue to performance considerations, this unique is cached, thus conditionals that may change within a turn may not work.\n");
            }
            if (uFlags.contains(UniqueFlag::NoConditionals)) {
                lines.emplace_back("\tThis unique does not support conditionals.\n");
            }
            if (uFlags.contains(UniqueFlag::HiddenToUsers)) {
                lines.emplace_back("\tThis unique is automatically hidden from users.\n");
            }

            std::vector<UniqueTarget> applicableTargets = allTargets(uniqueType);
            std::sort(applicableTargets.begin(), applicableTargets.end());
            std::vector<std::string> targetNames;
            targetNames.reserve(applicableTargets.size());
            for (UniqueTarget t : applicableTargets) {
                targetNames.push_back(UniqueTargetUtil::name(t));
            }
            lines.push_back("\tApplicable to: " + gdx::str::join(targetNames, ", "));
            lines.emplace_back("");
        }
    }

    // Abbreviations, for adding short unique parameter help in mkdocs-material
    lines.emplace_back("");

    const auto& paramEntries = UniqueParameterTypeUtil::entries();
    std::vector<UniqueParameterType> sortedParamTypes(paramEntries.begin(), paramEntries.end());
    std::stable_sort(sortedParamTypes.begin(), sortedParamTypes.end(),
                     [](UniqueParameterType a, UniqueParameterType b) {
                         return UniqueParameterTypeUtil::parameterName(a) <
                                UniqueParameterTypeUtil::parameterName(b);
                     });

    for (UniqueParameterType paramType : sortedParamTypes) {
        const auto& docDesc = UniqueParameterTypeUtil::docDescription(paramType);
        if (!docDesc.has_value()) continue;
        const std::string punctuation =
            (!docDesc->empty() && isOtherPunctuationAscii(docDesc->back())) ? "" : ".";
        lines.push_back("*[" + UniqueParameterTypeUtil::parameterName(paramType) + "]: " +
                        *docDesc + punctuation);
    }

    try {
        writeUtf8FileStrict(targetPath, gdx::str::join(lines, "\n"));
    } catch (const std::exception& ex) {
        utils::Log::error("Can't write " + targetPath, ex);
    }
}

void UniqueDocsWriter::writeCountables(const std::string& targetPath) {
    std::string oldContent;
    try {
        oldContent = readUtf8FileStrict(targetPath);
    } catch (const std::exception& ex) {
        utils::Log::error("Can't read " + targetPath, ex);
        return;
    }

    const std::size_t truncateBegin = oldContent.find(countablesBeginMarker);
    if (truncateBegin == std::string::npos) {
        utils::Log::error("Can't find `%s` in %s", countablesBeginMarker, targetPath);
    }
    const std::size_t truncateEnd = oldContent.find(countablesEndMarker);
    if (truncateEnd == std::string::npos) {
        utils::Log::error("Can't find `%s` in %s", countablesEndMarker, targetPath);
    }
    if (truncateBegin == std::string::npos || truncateEnd == std::string::npos) {
        return;
    }
    if (truncateEnd < truncateBegin) {
        utils::Log::error("Inverted Countables markers in %s", countablesEndMarker, targetPath);
        return;
    }

    std::string newContent;
    newContent.reserve(oldContent.size() + 1024U);
    newContent.append(oldContent, 0,
                      truncateBegin + std::string_view(countablesBeginMarker).size());
    newContent.push_back('\n');

    for (Countables countable : CountablesUtil::entries()) {
        if (CountablesUtil::getDeprecationAnnotation(countable).has_value()) continue;
        newContent.append("-   ")
            .append(CountablesUtil::documentationHeader(countable))
            .push_back('\n');
        newContent.append("    - Example: `Only available <when number of [")
            .append(CountablesUtil::example(countable))
            .append("] is more than [0]>`\n");
        for (const std::string& extraLine : CountablesUtil::documentationStrings(countable)) {
            newContent.append("    - ").append(extraLine).push_back('\n');
        }
    }

    newContent.push_back('\n');
    newContent.append(oldContent, truncateEnd, std::string::npos);

    try {
        writeUtf8FileStrict(targetPath, newContent);
    } catch (const std::exception& ex) {
        utils::Log::error("Can't write " + targetPath, ex);
    }
}

void UniqueDocsWriter::writeSchema(const std::string& targetPath) {
    std::string oldContent;
    try {
        oldContent = readUtf8FileStrict(targetPath);
    } catch (const std::exception& ex) {
        utils::Log::error("Can't read " + targetPath, ex);
        return;
    }

    // Generate examples from non-deprecated UniqueTypes
    std::vector<std::string> examples;
    examples.reserve(UniqueTypeUtil::entries().size());
    for (UniqueType uniqueType : UniqueTypeUtil::entries()) {
        if (UniqueTypeUtil::getDeprecationAnnotation(uniqueType).has_value()) continue;
        const std::vector<std::string> paramExamples = buildParamExamples(uniqueType);
        examples.push_back(
            models::translations::fillPlaceholders(UniqueTypeUtil::text(uniqueType), paramExamples));
    }

    // Parse schema preserving key order, replace items.examples, and serialize back.
    nlohmann::ordered_json schema;
    try {
        const std::string cleanJson = gdx::JsonParser::sanitizeGdxJson(oldContent);
        schema = nlohmann::ordered_json::parse(cleanJson);
    } catch (const std::exception& ex) {
        utils::Log::error("Can't parse " + targetPath, ex);
        return;
    }

    if (!schema.is_object() || !schema.contains("items") || !schema["items"].is_object()) {
        utils::Log::error("Can't find items object in %s", targetPath);
        return;
    }

    nlohmann::ordered_json& items = schema["items"];
    items.erase("examples");
    nlohmann::ordered_json examplesArray = nlohmann::ordered_json::array();
    for (const std::string& example : examples) {
        examplesArray.push_back(example);
    }
    items["examples"] = std::move(examplesArray);

    try {
        writeUtf8FileStrict(targetPath, schema.dump(2));
    } catch (const std::exception& ex) {
        utils::Log::error("Can't write " + targetPath, ex);
    }
}

void UniqueDocsWriter::registerDesktopLauncherHooks() {
    auto hooks = DesktopLauncher::getRuntimeHooks();
    if (!hooks.writeUniqueDocs) {
        hooks.writeUniqueDocs = []() { UniqueDocsWriter().write(); };
    }
    DesktopLauncher::setRuntimeHooks(std::move(hooks));
}

namespace {
struct UniqueDocsWriterHookRegistrar {
    UniqueDocsWriterHookRegistrar() { UniqueDocsWriter::registerDesktopLauncherHooks(); }
};
const UniqueDocsWriterHookRegistrar kUniqueDocsWriterHookRegistrar{};
} // namespace

} // namespace unciv::app::desktop
