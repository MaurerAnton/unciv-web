#include "unciv/ui/screens/modmanager/ModUIData.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/models/metadata/ModCategories.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/fonts/Fonts.hpp"
#include "unciv/ui/screens/modmanager/ModManagementScreen.hpp"

#include <utility>

namespace unciv::ui::screens::modmanager {

ModUIData::ModUIData(std::string modName,
                     std::string modDescription,
                     models::ruleset::Ruleset* rulesetValue,
                     std::shared_ptr<logic::github::GithubAPI::Repo> repoValue,
                     bool isVisualMod,
                     bool hasModUpdate)
    : name(std::move(modName)),
      description(std::move(modDescription)),
      ruleset(rulesetValue),
      repo(std::move(repoValue)),
      isVisual(isVisualMod),
      hasUpdate(hasModUpdate) {}

ModUIData::ModUIData()
    : ModUIData("", "", nullptr, nullptr, false, false) {}

ModUIData::ModUIData(models::ruleset::Ruleset* rulesetValue, bool isVisualMod)
    : ModUIData(rulesetValue != nullptr ? rulesetValue->name : std::string(),
                buildInstalledDescription(rulesetValue),
                rulesetValue,
                nullptr,
                isVisualMod,
                false) {}

ModUIData::ModUIData(models::ruleset::Ruleset& rulesetValue, bool isVisualMod)
    : ModUIData(&rulesetValue, isVisualMod) {}

ModUIData::ModUIData(std::shared_ptr<logic::github::GithubAPI::Repo> repoValue, bool isUpdated)
    : ModUIData(repoValue != nullptr ? repoValue->name : std::string(),
                buildOnlineDescription(repoValue.get()),
                nullptr,
                std::move(repoValue),
                false,
                isUpdated) {}

ModUIData::ModUIData(const logic::github::GithubAPI::Repo& repoValue, bool isUpdated)
    : ModUIData(std::make_shared<logic::github::GithubAPI::Repo>(repoValue), isUpdated) {}

std::string ModUIData::buildInstalledDescription(const models::ruleset::Ruleset* rulesetValue) {
    const std::string summary = rulesetValue != nullptr ? rulesetValue->getSummary() : std::string();
    return models::translations::tr("Installed") + (summary.empty() ? "" : ": " + summary);
}

std::string ModUIData::buildOnlineDescription(const logic::github::GithubAPI::Repo* repoValue) {
    if (repoValue == nullptr) {
        return "";
    }
    const std::string desc = repoValue->description.has_value()
                                 ? *repoValue->description
                                 : models::translations::tr("-{No description provided}-");
    const std::string stars = models::translations::tr(
        "[" + std::to_string(repoValue->stargazers_count) + "]" +
        std::string(components::fonts::Fonts::starStr));
    return desc + "\n" + stars;
}

std::string ModUIData::lastUpdated() const {
    if (ruleset != nullptr) {
        return ruleset->modOptions.lastUpdated;
    }
    if (repo != nullptr) {
        return repo->pushed_at;
    }
    return "";
}

int ModUIData::stargazers() const noexcept {
    return repo != nullptr ? repo->stargazers_count : 0;
}

std::string ModUIData::author() const {
    if (ruleset != nullptr) {
        return ruleset->modOptions.author;
    }
    if (repo != nullptr) {
        return repo->owner.login;
    }
    return "";
}

std::vector<std::string> ModUIData::topics() const {
    if (ruleset != nullptr) {
        return ruleset->modOptions.topics;
    }
    if (repo != nullptr) {
        return repo->topics;
    }
    return {};
}

std::string ModUIData::buttonText() const {
    if (ruleset != nullptr) {
        return ModManagementScreen::cleanModName(ruleset->name);
    }
    if (repo != nullptr) {
        return ModManagementScreen::cleanModName(repo->name) +
               (hasUpdate ? " - {Updated}" : "");
    }
    return "";
}

bool ModUIData::matchesFilter(const ModFilter& filter) const {
    if (!matchesCategory(filter)) {
        return false;
    }
    if (filter.text.empty()) {
        return true;
    }
    if (gdx::str::contains(name, filter.text, /*ignoreCase=*/true)) {
        return true;
    }
    // description.contains(filterText, true) intentionally omitted to match upstream behavior
    if (gdx::str::contains(author(), filter.text, /*ignoreCase=*/true)) {
        return true;
    }
    return false;
}

bool ModUIData::matchesCategory(const ModFilter& filter) const {
    if (filter.topic == models::metadata::ModCategories::defaultCategory().topic) {
        return true;
    }
    if (repo != nullptr) {
        return gdx::contains(repo->topics, filter.topic);
    }
    if (ruleset != nullptr) {
        return gdx::contains(ruleset->modOptions.topics, filter.topic);
    }
    return false;
}

int ModUIData::stateSortWeight() const noexcept {
    if (hasUpdate && isVisual) {
        return 3;
    }
    if (hasUpdate) {
        return 2;
    }
    if (isVisual) {
        return 1;
    }
    return 0;
}

bool ModUIData::operator==(const ModUIData& other) const noexcept {
    if (this == &other) {
        return true;
    }
    return other.isInstalled() == isInstalled() && other.name == name;
}

std::size_t ModUIData::hashCode() const noexcept {
    return std::hash<std::string>{}(name) * (isInstalled() ? 31U : 19U);
}

nlohmann::json ModUIData::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    j["name"] = name;
    j["description"] = description;
    if (repo != nullptr) {
        j["repo"] = repo->toJson();
    }
    j["isVisual"] = isVisual;
    j["hasUpdate"] = hasUpdate;
    return j;
}

ModUIData ModUIData::fromJson(const nlohmann::json& j) {
    ModUIData data;
    if (!j.is_object()) {
        return data;
    }
    if (j.contains("name") && j.at("name").is_string()) {
        data.name = j.at("name").get<std::string>();
    }
    if (j.contains("description") && j.at("description").is_string()) {
        data.description = j.at("description").get<std::string>();
    }
    if (j.contains("repo") && j.at("repo").is_object()) {
        data.repo = std::make_shared<logic::github::GithubAPI::Repo>(
            logic::github::GithubAPI::Repo::fromJson(j.at("repo")));
    }
    if (j.contains("isVisual") && j.at("isVisual").is_boolean()) {
        data.isVisual = j.at("isVisual").get<bool>();
    }
    if (j.contains("hasUpdate") && j.at("hasUpdate").is_boolean()) {
        data.hasUpdate = j.at("hasUpdate").get<bool>();
    }
    return data;
}

void to_json(nlohmann::json& j, const ModUIData& data) {
    j = data.toJson();
}

void from_json(const nlohmann::json& j, ModUIData& data) {
    data = ModUIData::fromJson(j);
}

} // namespace unciv::ui::screens::modmanager
