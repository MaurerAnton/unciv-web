#include "unciv/models/metadata/ModCategories.hpp"

#include <algorithm>
#include <cctype>
#include <functional>
#include <mutex>
#include <utility>

#include "gdx/Gdx.hpp"
#include "gdx/KotlinCompat.hpp"

namespace unciv::models::metadata {

namespace {

std::mutex& hooksMutex() {
    static std::mutex mtx;
    return mtx;
}

ModCategories::TopicsFetcher& topicsFetcherSlot() {
    static ModCategories::TopicsFetcher fetcher;
    return fetcher;
}

ModCategories::LocalFileProvider& localFileProviderSlot() {
    static ModCategories::LocalFileProvider provider;
    return provider;
}

std::optional<ModCategories>& singletonSlot() {
    static std::optional<ModCategories> instance;
    return instance;
}

std::string titlecaseFirstChar(std::string s) {
    if (!s.empty()) {
        s[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(s[0])));
    }
    return s;
}

std::optional<GithubTopicSearchResponse> fetchTopicsViaGdxNet() {
    std::optional<GithubTopicSearchResponse> result;
    gdx::Net::HttpRequest req;
    req.method = "GET";
    req.url = "https://api.github.com/search/topics?q=unciv-mod+repositories:%3E1&sort=name&order=asc";
    req.headers["Accept"] = "application/vnd.github+json";
    req.headers["X-GitHub-Api-Version"] = "2022-11-28";

    gdx::Net::HttpResponseListener listener;
    listener.handleHttpResponse = [&result](const gdx::Net::HttpResponse& resp) {
        if (resp.statusCode >= 200 && resp.statusCode < 300) {
            nlohmann::json parsed = gdx::JsonParser::parse(resp.body);
            if (!parsed.is_discarded() && parsed.is_object()) {
                result = GithubTopicSearchResponse::fromJson(parsed);
            }
        }
    };
    listener.failed = [](const std::string&) {};
    listener.cancelled = []() {};

    gdx::Gdx::net().sendHttpRequest(req, listener);
    return result;
}

} // namespace

nlohmann::json GithubTopic::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    j["name"] = name;
    if (display_name.has_value()) {
        j["display_name"] = *display_name;
    }
    j["created_at"] = created_at;
    j["updated_at"] = updated_at;
    return j;
}

GithubTopic GithubTopic::fromJson(const nlohmann::json& j) {
    GithubTopic t;
    if (!j.is_object()) {
        return t;
    }
    if (j.contains("name") && j.at("name").is_string()) {
        t.name = j.at("name").get<std::string>();
    }
    if (j.contains("display_name") && j.at("display_name").is_string()) {
        t.display_name = j.at("display_name").get<std::string>();
    }
    if (j.contains("created_at") && j.at("created_at").is_string()) {
        t.created_at = j.at("created_at").get<std::string>();
    }
    if (j.contains("updated_at") && j.at("updated_at").is_string()) {
        t.updated_at = j.at("updated_at").get<std::string>();
    }
    return t;
}

nlohmann::json GithubTopicSearchResponse::toJson() const {
    nlohmann::json arr = nlohmann::json::array();
    for (const auto& item : items) {
        arr.push_back(item.toJson());
    }
    return nlohmann::json{{"items", std::move(arr)}};
}

GithubTopicSearchResponse GithubTopicSearchResponse::fromJson(const nlohmann::json& j) {
    GithubTopicSearchResponse resp;
    if (j.is_object() && j.contains("items") && j.at("items").is_array()) {
        for (const auto& item : j.at("items")) {
            resp.items.push_back(GithubTopic::fromJson(item));
        }
    }
    return resp;
}

ModCategories::Category::Category()
    : label(), topic(), hidden(false), createDate(), modifyDate() {}

ModCategories::Category::Category(std::string labelValue,
                                  std::string topicValue,
                                  bool hiddenValue,
                                  std::string createDateValue,
                                  std::string modifyDateValue)
    : label(std::move(labelValue)),
      topic(std::move(topicValue)),
      hidden(hiddenValue),
      createDate(std::move(createDateValue)),
      modifyDate(std::move(modifyDateValue)) {}

ModCategories::Category::Category(const GithubTopic& topicData)
    : Category(labelSuggestion(topicData),
               topicData.name,
               true,
               topicData.created_at,
               topicData.updated_at) {}

const ModCategories::Category& ModCategories::Category::All() {
    static const Category kAll("All mods", "unciv-mod", false, "", "");
    return kAll;
}

std::string ModCategories::Category::labelSuggestion(const GithubTopic& topicData) {
    if (topicData.display_name.has_value() && !gdx::str::isBlank(*topicData.display_name)) {
        return *topicData.display_name;
    }
    std::string stripped = gdx::str::removePrefix(topicData.name, "unciv-mod-");
    return titlecaseFirstChar(std::move(stripped));
}

bool ModCategories::Category::operator==(const Category& other) const {
    return this == &other || topic == other.topic;
}

std::size_t ModCategories::Category::hashCode() const {
    return std::hash<std::string>{}(topic);
}

nlohmann::json ModCategories::Category::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    j["label"] = label;
    j["topic"] = topic;
    if (hidden) {
        j["hidden"] = true;
    }
    j["createDate"] = createDate;
    j["modifyDate"] = modifyDate;
    return j;
}

ModCategories::Category ModCategories::Category::fromJson(const nlohmann::json& j) {
    Category cat;
    if (!j.is_object()) {
        return cat;
    }
    if (j.contains("label") && j.at("label").is_string()) {
        cat.label = j.at("label").get<std::string>();
    }
    if (j.contains("topic") && j.at("topic").is_string()) {
        cat.topic = j.at("topic").get<std::string>();
    }
    if (j.contains("hidden") && j.at("hidden").is_boolean()) {
        cat.hidden = j.at("hidden").get<bool>();
    }
    if (j.contains("createDate") && j.at("createDate").is_string()) {
        cat.createDate = j.at("createDate").get<std::string>();
    }
    if (j.contains("modifyDate") && j.at("modifyDate").is_string()) {
        cat.modifyDate = j.at("modifyDate").get<std::string>();
    }
    return cat;
}

ModCategories::ModCategories(std::vector<Category> categories)
    : categories_(std::move(categories)) {}

ModCategories::Category ModCategories::findByLabel(const std::string& selectedLabel) const {
    for (const auto& category : categories_) {
        if (category.label == selectedLabel) {
            return category;
        }
    }
    return Category::All();
}

ModCategories::Category ModCategories::fromSelectBoxInstance(
    const gdx::SelectBox<std::string>& selectBox) const {
    const auto selected = selectBox.getSelected();
    if (!selected.has_value()) {
        return Category::All();
    }
    return findByLabel(*selected);
}

std::vector<ModCategories::Category> ModCategories::visibleCategories() const {
    std::vector<Category> visible;
    visible.reserve(categories_.size());
    for (const auto& category : categories_) {
        if (!category.hidden) {
            visible.push_back(category);
        }
    }
    return visible;
}

void ModCategories::save() const {
    const std::string verbose = gdx::JsonParser::prettyPrint(toJson());
    gdx::FileHandle targetFile;
    {
        std::lock_guard<std::mutex> lock(hooksMutex());
        if (localFileProviderSlot()) {
            targetFile = localFileProviderSlot()(kFileLocation);
        } else {
            targetFile = gdx::Gdx::files().local(kFileLocation);
        }
    }
    targetFile.writeString(verbose, false, "UTF-8");
}

std::string ModCategories::mergeTopics(const GithubTopicSearchResponse& topics) {
    std::vector<GithubTopic> sortedItems = topics.items;
    std::sort(sortedItems.begin(), sortedItems.end(),
              [](const GithubTopic& a, const GithubTopic& b) { return a.name < b.name; });

    int newCount = 0;
    for (const auto& topic : sortedItems) {
        auto it = std::find_if(categories_.begin(), categories_.end(),
                               [&topic](const Category& existing) {
                                   return existing.topic == topic.name;
                               });
        if (it != categories_.end()) {
            it->modifyDate = topic.updated_at;
        } else {
            categories_.emplace_back(topic);
            ++newCount;
        }
    }
    save();
    return "[" + std::to_string(newCount) + "] new categories";
}

std::string ModCategories::mergeOnlineInstance() {
    TopicsFetcher fetcher;
    {
        std::lock_guard<std::mutex> lock(hooksMutex());
        fetcher = topicsFetcherSlot();
    }
    std::optional<GithubTopicSearchResponse> topics =
        fetcher ? fetcher() : fetchTopicsViaGdxNet();
    if (!topics.has_value()) {
        return "Failed";
    }
    return mergeTopics(*topics);
}

ModCategories& ModCategories::instance() {
    auto& slot = singletonSlot();
    if (!slot.has_value()) {
        gdx::FileHandle file = gdx::Gdx::files().internal(kFileLocation);
        if (file.exists()) {
            nlohmann::json parsed = gdx::JsonParser::parseFile(file);
            if (!parsed.is_discarded() && parsed.is_array()) {
                slot = ModCategories::fromJson(parsed);
            }
        }
        if (!slot.has_value()) {
            ModCategories fallback;
            fallback.add(defaultCategory());
            slot = std::move(fallback);
        }
    }
    return *slot;
}

void ModCategories::resetInstance() {
    singletonSlot().reset();
}

const ModCategories::Category& ModCategories::defaultCategory() {
    return Category::All();
}

std::string ModCategories::mergeOnline() {
    return instance().mergeOnlineInstance();
}

ModCategories::Category ModCategories::fromSelectBox(
    const gdx::SelectBox<std::string>& selectBox) {
    return instance().fromSelectBoxInstance(selectBox);
}

ModCategories::Category ModCategories::fromSelectedLabel(const std::string& selectedLabel) {
    return instance().findByLabel(selectedLabel);
}

std::vector<ModCategories::Category> ModCategories::asSequence() {
    return instance().visibleCategories();
}

void ModCategories::setTopicsFetcher(TopicsFetcher fetcher) {
    std::lock_guard<std::mutex> lock(hooksMutex());
    topicsFetcherSlot() = std::move(fetcher);
}

void ModCategories::setLocalFileProvider(LocalFileProvider provider) {
    std::lock_guard<std::mutex> lock(hooksMutex());
    localFileProviderSlot() = std::move(provider);
}

nlohmann::json ModCategories::toJson() const {
    nlohmann::json arr = nlohmann::json::array();
    for (const auto& category : categories_) {
        arr.push_back(category.toJson());
    }
    return arr;
}

ModCategories ModCategories::fromJson(const nlohmann::json& j) {
    ModCategories result;
    if (!j.is_array()) {
        return result;
    }
    for (const auto& elem : j) {
        if (elem.is_object()) {
            result.add(Category::fromJson(elem));
        }
    }
    return result;
}

void to_json(nlohmann::json& j, const ModCategories::Category& category) {
    j = category.toJson();
}

void from_json(const nlohmann::json& j, ModCategories::Category& category) {
    category = ModCategories::Category::fromJson(j);
}

void to_json(nlohmann::json& j, const ModCategories& categories) {
    j = categories.toJson();
}

void from_json(const nlohmann::json& j, ModCategories& categories) {
    categories = ModCategories::fromJson(j);
}

} // namespace unciv::models::metadata
