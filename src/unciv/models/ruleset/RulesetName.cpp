#include "unciv/models/ruleset/RulesetName.hpp"

#include <cctype>
#include <mutex>
#include <ostream>
#include <tuple>
#include <utility>

namespace unciv::models::ruleset {

namespace {

constexpr const char* kFallbackSimpleName = "RulesetObject";

std::mutex& hooksMutex() {
    static std::mutex mtx;
    return mtx;
}

RulesetNameHooks& hooksSlot() {
    static RulesetNameHooks hooks;
    return hooks;
}

RulesetNameHooks currentHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    return hooksSlot();
}

int javaStringHash(const std::string& value) {
    std::uint32_t h = 0u;
    for (unsigned char ch : value) {
        h = h * 31u + static_cast<std::uint32_t>(ch);
    }
    return static_cast<int>(h);
}

bool isDigitChar(char c) {
    return std::isdigit(static_cast<unsigned char>(c)) != 0;
}

std::string parseItaniumSimpleName(std::string_view raw) {
    // Handle nested Itanium ABI type names: N[qualifiers]<len><ident>...E
    if (raw.size() >= 3 && raw[0] == 'N') {
        std::size_t pos = 1;
        // Skip optional CV/ref qualifiers (r, V, K)
        while (pos < raw.size() && (raw[pos] == 'r' || raw[pos] == 'V' || raw[pos] == 'K')) {
            ++pos;
        }
        std::string lastIdent;
        int templateDepth = 0;
        while (pos < raw.size()) {
            const char ch = raw[pos];
            if (ch == 'E') {
                if (templateDepth > 0) {
                    --templateDepth;
                    ++pos;
                    continue;
                }
                break;
            }
            if (ch == 'I') {
                ++templateDepth;
                ++pos;
                continue;
            }
            if (ch == 'L') {
                ++pos;
                continue;
            }
            if (isDigitChar(ch)) {
                std::size_t len = 0;
                while (pos < raw.size() && isDigitChar(raw[pos])) {
                    len = len * 10 + static_cast<std::size_t>(raw[pos] - '0');
                    ++pos;
                }
                if (len == 0 || pos + len > raw.size()) {
                    break;
                }
                if (templateDepth == 0) {
                    lastIdent.assign(raw.substr(pos, len));
                }
                pos += len;
                continue;
            }
            // Skip other encoding tokens safely.
            ++pos;
        }
        if (!lastIdent.empty()) {
            return lastIdent;
        }
    }

    // Handle top-level Itanium ABI type names: <len><ident>
    if (!raw.empty() && isDigitChar(raw[0])) {
        std::size_t pos = 0;
        std::size_t len = 0;
        while (pos < raw.size() && isDigitChar(raw[pos])) {
            len = len * 10 + static_cast<std::size_t>(raw[pos] - '0');
            ++pos;
        }
        if (len > 0 && pos + len <= raw.size()) {
            return std::string(raw.substr(pos, len));
        }
    }

    return {};
}

std::string parseReadableSimpleName(std::string_view raw) {
    // Handles MSVC `class unciv::models::ruleset::Specialist` and already-demangled strings.
    std::string_view view = raw;
    constexpr std::string_view kPrefixes[] = {"class ", "struct ", "enum ", "union "};
    for (std::string_view prefix : kPrefixes) {
        if (view.size() >= prefix.size() && view.substr(0, prefix.size()) == prefix) {
            view.remove_prefix(prefix.size());
            break;
        }
    }

    // Strip template argument list `<...>` if present.
    const std::size_t templatePos = view.find('<');
    if (templatePos != std::string_view::npos) {
        view = view.substr(0, templatePos);
    }

    // Strip namespace qualifications `...::`.
    const std::size_t scopePos = view.rfind("::");
    if (scopePos != std::string_view::npos) {
        view = view.substr(scopePos + 2);
    }

    // Trim trailing whitespace.
    while (!view.empty() && std::isspace(static_cast<unsigned char>(view.back())) != 0) {
        view.remove_suffix(1);
    }
    return std::string(view);
}

} // namespace

RulesetName::RulesetName(std::string nameValue,
                         std::string sourceValue,
                         std::string originRulesetValue)
    : name(std::move(nameValue)),
      source(std::move(sourceValue)),
      originRuleset(std::move(originRulesetValue)) {}

RulesetName RulesetName::copy(std::optional<std::string> newName,
                              std::optional<std::string> newSource,
                              std::optional<std::string> newOriginRuleset) const {
    return RulesetName(
        newName.has_value() ? std::move(*newName) : name,
        newSource.has_value() ? std::move(*newSource) : source,
        newOriginRuleset.has_value() ? std::move(*newOriginRuleset) : originRuleset);
}

bool RulesetName::equals(const RulesetName& other) const {
    return name == other.name &&
           source == other.source &&
           originRuleset == other.originRuleset;
}

bool RulesetName::operator<(const RulesetName& other) const {
    return std::tie(name, source, originRuleset) <
           std::tie(other.name, other.source, other.originRuleset);
}

int RulesetName::hashCode() const {
    std::uint32_t result = static_cast<std::uint32_t>(javaStringHash(name));
    result = result * 31u + static_cast<std::uint32_t>(javaStringHash(source));
    result = result * 31u + static_cast<std::uint32_t>(javaStringHash(originRuleset));
    return static_cast<int>(result);
}

std::string RulesetName::toString() const {
    return "RulesetName(name=" + name +
           ", source=" + source +
           ", originRuleset=" + originRuleset + ")";
}

nlohmann::json RulesetName::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    j["name"] = name;
    j["source"] = source;
    j["originRuleset"] = originRuleset;
    return j;
}

RulesetName RulesetName::fromJson(const nlohmann::json& j) {
    RulesetName entry;
    if (!j.is_object()) {
        return entry;
    }
    if (auto it = j.find("name"); it != j.end() && it->is_string()) {
        entry.name = it->get<std::string>();
    }
    if (auto it = j.find("source"); it != j.end() && it->is_string()) {
        entry.source = it->get<std::string>();
    }
    if (auto it = j.find("originRuleset"); it != j.end() && it->is_string()) {
        entry.originRuleset = it->get<std::string>();
    }
    return entry;
}

std::ostream& operator<<(std::ostream& os, const RulesetName& entry) {
    return os << entry.toString();
}

void to_json(nlohmann::json& j, const RulesetName& entry) {
    j = entry.toJson();
}

void from_json(const nlohmann::json& j, RulesetName& entry) {
    entry = RulesetName::fromJson(j);
}

void setRulesetNameHooks(RulesetNameHooks hooks) {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = std::move(hooks);
}

void clearRulesetNameHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = RulesetNameHooks{};
}

std::string extractSimpleClassName(const std::type_info& typeInfo) {
    const char* rawName = typeInfo.name();
    if (rawName == nullptr || *rawName == '\0') {
        return kFallbackSimpleName;
    }
    const std::string_view raw(rawName);

    std::string itanium = parseItaniumSimpleName(raw);
    if (!itanium.empty()) {
        return itanium;
    }

    std::string readable = parseReadableSimpleName(raw);
    if (!readable.empty()) {
        return readable;
    }

    return kFallbackSimpleName;
}

std::string simpleTypeName(const stats::INamed& named) {
    const auto hooks = currentHooks();
    if (hooks.getObjectSimpleName) {
        std::string customName = hooks.getObjectSimpleName(named);
        if (!customName.empty()) {
            return customName;
        }
    }
    return extractSimpleClassName(typeid(named));
}

std::string findOriginInComponents(const stats::INamed& named,
                                   const std::string& rulesetName,
                                   const std::vector<RulesetOriginComponent>& componentRulesets) {
    if (!rulesetName.empty()) {
        return rulesetName;
    }
    for (std::size_t i = componentRulesets.size(); i > 0; --i) {
        const auto& component = componentRulesets[i - 1];
        for (const stats::INamed* entry : component.namedObjects) {
            if (entry != nullptr && entry->name == named.name) {
                return component.name;
            }
        }
    }
    return {};
}

std::string findOrigin(const stats::INamed& named,
                       const Ruleset& ruleset,
                       const NamedSequenceExtractor& getINamed) {
    const auto hooks = currentHooks();
    const std::string rsName = hooks.getRulesetName ? hooks.getRulesetName(ruleset) : std::string{};
    if (!getINamed || !rsName.empty()) {
        return rsName;
    }
    if (!hooks.getRulesetMods || !hooks.lookupCachedRuleset) {
        return {};
    }

    const std::vector<std::string> mods = hooks.getRulesetMods(ruleset);
    std::vector<const Ruleset*> componentRulesets;
    componentRulesets.reserve(mods.size());
    for (const std::string& modName : mods) {
        if (const Ruleset* cached = hooks.lookupCachedRuleset(modName)) {
            componentRulesets.push_back(cached);
        }
    }

    for (std::size_t i = componentRulesets.size(); i > 0; --i) {
        const Ruleset* componentRuleset = componentRulesets[i - 1];
        for (const stats::INamed* entry : getINamed(*componentRuleset)) {
            if (entry != nullptr && entry->name == named.name) {
                return hooks.getRulesetName ? hooks.getRulesetName(*componentRuleset) : std::string{};
            }
        }
    }
    return {};
}

RulesetName toRulesetName(const stats::INamed& named,
                          const Ruleset& ruleset,
                          const NamedSequenceExtractor& getINamed) {
    const auto hooks = currentHooks();
    std::string origin;
    if (hooks.getObjectOriginRuleset) {
        origin = hooks.getObjectOriginRuleset(named);
    }
    if (origin.empty()) {
        origin = findOrigin(named, ruleset, getINamed);
    }
    return RulesetName(named.name, simpleTypeName(named), std::move(origin));
}

RulesetName toRulesetName(const stats::INamed& named,
                          const std::string& rulesetNameValue,
                          const std::vector<RulesetOriginComponent>& componentRulesets,
                          const std::string& explicitOriginRuleset) {
    std::string origin = explicitOriginRuleset;
    if (origin.empty()) {
        const auto hooks = currentHooks();
        if (hooks.getObjectOriginRuleset) {
            origin = hooks.getObjectOriginRuleset(named);
        }
    }
    if (origin.empty()) {
        origin = findOriginInComponents(named, rulesetNameValue, componentRulesets);
    }
    return RulesetName(named.name, simpleTypeName(named), std::move(origin));
}

RulesetName rulesetName(const Ruleset& ruleset,
                        const std::string& name,
                        const std::string& source) {
    const auto hooks = currentHooks();
    const std::string origin = hooks.getRulesetName ? hooks.getRulesetName(ruleset) : std::string{};
    return RulesetName(name, source, origin);
}

RulesetName rulesetName(const Ruleset&,
                        const std::string& name,
                        const std::string& source,
                        const std::string& originRuleset) {
    return RulesetName(name, source, originRuleset);
}

RulesetName rulesetName(const std::string& name,
                        const std::string& source,
                        const std::string& originRuleset) {
    return RulesetName(name, source, originRuleset);
}

} // namespace unciv::models::ruleset
