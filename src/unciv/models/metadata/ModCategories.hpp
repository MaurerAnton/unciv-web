#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "gdx/FilesAndNet.hpp"
#include "gdx/Scene2D.hpp"

namespace unciv::models::metadata {

// Mirrors GithubAPI.TopicSearchResponse.Topic for standalone compilation.
struct GithubTopic {
    std::string name;
    std::optional<std::string> display_name;
    std::string created_at;
    std::string updated_at;

    nlohmann::json toJson() const;
    static GithubTopic fromJson(const nlohmann::json& j);
};

struct GithubTopicSearchResponse {
    std::vector<GithubTopic> items;

    nlohmann::json toJson() const;
    static GithubTopicSearchResponse fromJson(const nlohmann::json& j);
};

class ModCategories {
public:
    class Category {
    public:
        std::string label;
        std::string topic;
        bool hidden = false;
        // Copy of GitHub created_at, preserved for evaluation and serialization.
        std::string createDate;
        // Copy of GitHub updated_at, updated during mergeOnline.
        std::string modifyDate;

        Category();
        Category(std::string label,
                 std::string topic,
                 bool hidden,
                 std::string createDate,
                 std::string modifyDate);
        explicit Category(const GithubTopic& topicData);

        static const Category& All();
        static std::string labelSuggestion(const GithubTopic& topicData);

        // Equality and hash contract compare strictly by `topic`, matching Kotlin.
        bool operator==(const Category& other) const;
        bool operator!=(const Category& other) const { return !(*this == other); }
        std::size_t hashCode() const;
        const std::string& toString() const { return label; }

        nlohmann::json toJson() const;
        static Category fromJson(const nlohmann::json& j);
    };

    static constexpr const char* kFileLocation = "jsons/ModCategories.json";

    using TopicsFetcher = std::function<std::optional<GithubTopicSearchResponse>()>;
    using LocalFileProvider = std::function<gdx::FileHandle(const std::string&)>;

    ModCategories() = default;
    explicit ModCategories(std::vector<Category> categories);

    // List-like container interface mirroring `ArrayList<Category>`.
    std::vector<Category>& items() { return categories_; }
    const std::vector<Category>& items() const { return categories_; }
    std::size_t size() const { return categories_.size(); }
    bool empty() const { return categories_.empty(); }
    void clear() { categories_.clear(); }
    void add(const Category& category) { categories_.push_back(category); }
    void add(Category&& category) { categories_.push_back(std::move(category)); }
    Category& operator[](std::size_t index) { return categories_[index]; }
    const Category& operator[](std::size_t index) const { return categories_[index]; }
    auto begin() { return categories_.begin(); }
    auto end() { return categories_.end(); }
    auto begin() const { return categories_.begin(); }
    auto end() const { return categories_.end(); }
    auto cbegin() const { return categories_.cbegin(); }
    auto cend() const { return categories_.cend(); }

    // Instance methods mirroring ModCategories.kt.
    Category findByLabel(const std::string& selectedLabel) const;
    Category fromSelectBoxInstance(const gdx::SelectBox<std::string>& selectBox) const;

    // Template overload accepting TranslatedSelectBox (where selected item exposes `.value`).
    template <typename SelectBoxT>
    Category fromTranslatedSelectBox(const SelectBoxT& selectBox) const {
        const auto selected = selectBox.getSelected();
        if (!selected.has_value()) {
            return Category::All();
        }
        return findByLabel(selected->value);
    }

    // Returns only non-hidden categories in stored order.
    std::vector<Category> visibleCategories() const;

    // Merges sorted GitHub topics into this collection, persists via save(), and returns "[N] new categories".
    std::string mergeTopics(const GithubTopicSearchResponse& topics);

    // Fetches GitHub topics (using configured fetcher or Gdx::net) and merges them.
    std::string mergeOnlineInstance();

    // Companion-object singleton and static helpers mirroring ModCategories.Companion.
    static ModCategories& instance();
    static void resetInstance();
    static const Category& defaultCategory();
    static std::string mergeOnline();
    static Category fromSelectBox(const gdx::SelectBox<std::string>& selectBox);
    static Category fromSelectedLabel(const std::string& selectedLabel);

    template <typename SelectBoxT>
    static Category fromSelectBox(const SelectBoxT& selectBox) {
        return instance().fromTranslatedSelectBox(selectBox);
    }

    // Mirrors `ModCategories.asSequence()` / `ModCategories.iterator()` (filtered to `!hidden`).
    static std::vector<Category> asSequence();

    // Hooks allowing higher layers (Github, UncivFiles) to plug in network/file providers.
    static void setTopicsFetcher(TopicsFetcher fetcher);
    static void setLocalFileProvider(LocalFileProvider provider);

    bool operator==(const ModCategories& other) const { return categories_ == other.categories_; }
    bool operator!=(const ModCategories& other) const { return !(*this == other); }

    nlohmann::json toJson() const;
    static ModCategories fromJson(const nlohmann::json& j);

private:
    void save() const;

    std::vector<Category> categories_;
};

void to_json(nlohmann::json& j, const ModCategories::Category& category);
void from_json(const nlohmann::json& j, ModCategories::Category& category);
void to_json(nlohmann::json& j, const ModCategories& categories);
void from_json(const nlohmann::json& j, ModCategories& categories);

} // namespace unciv::models::metadata

namespace std {
template <>
struct hash<unciv::models::metadata::ModCategories::Category> {
    std::size_t operator()(
        const unciv::models::metadata::ModCategories::Category& category) const noexcept {
        return category.hashCode();
    }
};
} // namespace std
