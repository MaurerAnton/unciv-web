#pragma once

#include "unciv/logic/github/GithubAPI.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::ui::screens::modmanager {

/**
 * Filter criteria shared between `ModManagementOptions` (`ModManagementOptions::Filter`)
 * and `ModUIData::matchesFilter`.
 *
 * Mirrors `com.unciv.ui.screens.modmanager.ModManagementOptions.Filter` 1:1.
 */
struct ModFilter {
    std::string text;
    std::string topic;

    ModFilter() = default;
    ModFilter(std::string textValue, std::string topicValue)
        : text(std::move(textValue)), topic(std::move(topicValue)) {}

    bool operator==(const ModFilter& other) const = default;
    bool operator!=(const ModFilter& other) const = default;
};

/**
 * Helper class holds combined mod info for `ModManagementScreen`, used for both installed
 * and online lists.
 *
 * Contains metadata only, some preformatted for the UI, but no Gdx actors.
 * (This is important on resize - `ModUIData` entries are passed to the recreated screen.)
 * Note it is guaranteed either `ruleset` or `repo` is non-null, never both.
 *
 * Mirrors `com.unciv.ui.screens.modmanager.ModUIData` 1:1.
 */
class ModUIData {
public:
    std::string name;
    std::string description;
    models::ruleset::Ruleset* ruleset = nullptr;
    std::shared_ptr<logic::github::GithubAPI::Repo> repo;
    bool isVisual = false;
    bool hasUpdate = false;

    /** Default constructor for deserialization from cache file (`ModListCache.json`). */
    ModUIData();

    /** Constructs UI metadata for an installed mod [rulesetValue]. */
    ModUIData(models::ruleset::Ruleset* rulesetValue, bool isVisualMod);
    ModUIData(models::ruleset::Ruleset& rulesetValue, bool isVisualMod);

    /** Constructs UI metadata for an online GitHub [repoValue]. */
    ModUIData(std::shared_ptr<logic::github::GithubAPI::Repo> repoValue, bool isUpdated);
    ModUIData(const logic::github::GithubAPI::Repo& repoValue, bool isUpdated);

    ModUIData(const ModUIData&) = default;
    ModUIData& operator=(const ModUIData&) = default;
    ModUIData(ModUIData&&) noexcept = default;
    ModUIData& operator=(ModUIData&&) noexcept = default;
    ~ModUIData() = default;

    bool isInstalled() const noexcept { return ruleset != nullptr; }
    std::string lastUpdated() const;
    int stargazers() const noexcept;
    std::string author() const;
    std::vector<std::string> topics() const;
    std::string buttonText() const;

    bool matchesFilter(const ModFilter& filter) const;
    int stateSortWeight() const noexcept;

    // Equality and hash contract required to use ModUIData as a map key.
    bool operator==(const ModUIData& other) const noexcept;
    bool operator!=(const ModUIData& other) const noexcept { return !(*this == other); }
    std::size_t hashCode() const noexcept;

    nlohmann::json toJson() const;
    static ModUIData fromJson(const nlohmann::json& j);

private:
    ModUIData(std::string modName,
              std::string modDescription,
              models::ruleset::Ruleset* rulesetValue,
              std::shared_ptr<logic::github::GithubAPI::Repo> repoValue,
              bool isVisualMod,
              bool hasModUpdate);

    bool matchesCategory(const ModFilter& filter) const;

    static std::string buildInstalledDescription(const models::ruleset::Ruleset* rulesetValue);
    static std::string buildOnlineDescription(const logic::github::GithubAPI::Repo* repoValue);
};

// nlohmann::json ADL serialization hooks for ModListCache.json.
void to_json(nlohmann::json& j, const ModUIData& data);
void from_json(const nlohmann::json& j, ModUIData& data);

} // namespace unciv::ui::screens::modmanager

namespace std {

template <>
struct hash<unciv::ui::screens::modmanager::ModUIData> {
    std::size_t operator()(
        const unciv::ui::screens::modmanager::ModUIData& data) const noexcept {
        return data.hashCode();
    }
};

} // namespace std
