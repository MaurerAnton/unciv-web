#include "unciv/models/ruleset/unique/UniqueMap.hpp"

#include <algorithm>
#include <utility>

namespace unciv::models::ruleset::unique {

const UniqueMap UniqueMap::EMPTY;

const UniqueMap& UniqueMap::emptyMap() {
    static const UniqueMap kEmpty;
    return kEmpty;
}

UniqueMap::UniqueMap() {
    typedUniqueMap_.fill(nullptr);
}

UniqueMap::UniqueMap(const std::vector<Unique>& uniques) : UniqueMap() {
    addUniques(uniques);
}

UniqueMap::UniqueMap(const UniqueMap& other) : tagUniqueMap_(other.tagUniqueMap_) {
    rebuildTypedUniqueMap();
}

UniqueMap& UniqueMap::operator=(const UniqueMap& other) {
    if (this == &other) {
        return *this;
    }
    tagUniqueMap_ = other.tagUniqueMap_;
    rebuildTypedUniqueMap();
    return *this;
}

UniqueMap::UniqueMap(UniqueMap&& other) noexcept
    : tagUniqueMap_(std::move(other.tagUniqueMap_)) {
    other.typedUniqueMap_.fill(nullptr);
    rebuildTypedUniqueMap();
}

UniqueMap& UniqueMap::operator=(UniqueMap&& other) noexcept {
    if (this == &other) {
        return *this;
    }
    tagUniqueMap_ = std::move(other.tagUniqueMap_);
    other.typedUniqueMap_.fill(nullptr);
    rebuildTypedUniqueMap();
    return *this;
}

void UniqueMap::rebuildTypedUniqueMap() {
    typedUniqueMap_.fill(nullptr);
    for (auto& [placeholder, list] : tagUniqueMap_) {
        if (const auto uType = UniqueTypeUtil::fromPlaceholderText(placeholder);
            uType.has_value()) {
            const auto idx = static_cast<std::size_t>(*uType);
            if (idx < UNIQUE_TYPE_COUNT && typedUniqueMap_[idx] == nullptr) {
                typedUniqueMap_[idx] = &list;
            }
        }
    }
}

void UniqueMap::addUnique(const Unique& unique) {
    auto& list = tagUniqueMap_[unique.placeholderText];
    list.push_back(unique);

    if (!unique.type.has_value()) {
        return;
    }
    const auto idx = static_cast<std::size_t>(*unique.type);
    if (idx < UNIQUE_TYPE_COUNT && typedUniqueMap_[idx] == nullptr) {
        typedUniqueMap_[idx] = &list;
    }
}

void UniqueMap::addUniques(const std::vector<Unique>& uniques) {
    for (const Unique& unique : uniques) {
        addUnique(unique);
    }
}

void UniqueMap::addUniques(const std::vector<const Unique*>& uniques) {
    for (const Unique* uniquePtr : uniques) {
        if (uniquePtr != nullptr) {
            addUnique(*uniquePtr);
        }
    }
}

void UniqueMap::addUniques(const UniqueMap& other) {
    if (this == &other) {
        // Snapshot before self-merge so bucket push_back does not invalidate iteration.
        std::vector<Unique> snapshot;
        snapshot.reserve(other.size());
        for (const auto& [placeholder, list] : other.tagUniqueMap_) {
            (void)placeholder;
            snapshot.insert(snapshot.end(), list.begin(), list.end());
        }
        addUniques(snapshot);
        return;
    }
    for (const auto& [placeholder, list] : other.tagUniqueMap_) {
        (void)placeholder;
        for (const Unique& unique : list) {
            addUnique(unique);
        }
    }
}

void UniqueMap::merge(const UniqueMap& other) {
    addUniques(other);
}

void UniqueMap::removeUnique(const Unique& unique) {
    auto it = tagUniqueMap_.find(unique.placeholderText);
    if (it == tagUniqueMap_.end()) {
        return;
    }
    auto& list = it->second;
    auto elemIt = std::find(list.begin(), list.end(), unique);
    if (elemIt != list.end()) {
        list.erase(elemIt);
    }
}

void UniqueMap::clear() {
    tagUniqueMap_.clear();
    typedUniqueMap_.fill(nullptr);
}

bool UniqueMap::isEmpty() const noexcept {
    return tagUniqueMap_.empty();
}

std::size_t UniqueMap::size() const noexcept {
    std::size_t total = 0;
    for (const auto& [placeholder, list] : tagUniqueMap_) {
        (void)placeholder;
        total += list.size();
    }
    return total;
}

const std::vector<Unique>* UniqueMap::getUniqueListPtr(UniqueType uniqueType) const noexcept {
    const auto idx = static_cast<std::size_t>(uniqueType);
    if (idx >= UNIQUE_TYPE_COUNT) {
        return nullptr;
    }
    return typedUniqueMap_[idx];
}

const std::vector<Unique>* UniqueMap::getTagUniqueListPtr(std::string_view uniqueTag) const {
    const auto it = tagUniqueMap_.find(std::string(uniqueTag));
    if (it == tagUniqueMap_.end()) {
        return nullptr;
    }
    return &it->second;
}

bool UniqueMap::hasUnique(UniqueType uniqueType, const GameContext& state) const {
    const std::vector<Unique>* list = getUniqueListPtr(uniqueType);
    if (list == nullptr) {
        return false;
    }
    for (const Unique& unique : *list) {
        if (unique.conditionalsApply(state) && !unique.isTimedTriggerable) {
            return true;
        }
    }
    return false;
}

bool UniqueMap::hasUnique(std::string_view uniqueTag, const GameContext& state) const {
    const std::vector<Unique>* list = getTagUniqueListPtr(uniqueTag);
    if (list == nullptr) {
        return false;
    }
    for (const Unique& unique : *list) {
        if (unique.conditionalsApply(state) && !unique.isTimedTriggerable) {
            return true;
        }
    }
    return false;
}

bool UniqueMap::hasTagUnique(std::string_view tagUnique) const {
    return tagUniqueMap_.find(std::string(tagUnique)) != tagUniqueMap_.end();
}

std::vector<const Unique*> UniqueMap::getUniques(UniqueType uniqueType) const {
    std::vector<const Unique*> result;
    const std::vector<Unique>* list = getUniqueListPtr(uniqueType);
    if (list == nullptr) {
        return result;
    }
    result.reserve(list->size());
    for (const Unique& unique : *list) {
        result.push_back(&unique);
    }
    return result;
}

std::vector<const Unique*> UniqueMap::getTagUniques(std::string_view uniqueTag) const {
    std::vector<const Unique*> result;
    const std::vector<Unique>* list = getTagUniqueListPtr(uniqueTag);
    if (list == nullptr) {
        return result;
    }
    result.reserve(list->size());
    for (const Unique& unique : *list) {
        result.push_back(&unique);
    }
    return result;
}

std::vector<const Unique*> UniqueMap::getMatchingUniques(UniqueType uniqueType,
                                                         const GameContext& state) const {
    std::vector<const Unique*> result;
    const std::vector<Unique>* list = getUniqueListPtr(uniqueType);
    if (list == nullptr) {
        return result;
    }
    result.reserve(list->size());
    for (const Unique& unique : *list) {
        if (unique.isTimedTriggerable || !unique.conditionalsApply(state)) {
            continue;
        }
        const int multiplier = unique.getUniqueMultiplier(state);
        for (int m = 0; m < multiplier; ++m) {
            result.push_back(&unique);
        }
    }
    return result;
}

std::vector<const Unique*> UniqueMap::getMatchingTagUniques(std::string_view uniqueTag,
                                                            const GameContext& state) const {
    std::vector<const Unique*> result;
    const std::vector<Unique>* list = getTagUniqueListPtr(uniqueTag);
    if (list == nullptr) {
        return result;
    }
    result.reserve(list->size());
    for (const Unique& unique : *list) {
        if (unique.isTimedTriggerable || !unique.conditionalsApply(state)) {
            continue;
        }
        const int multiplier = unique.getUniqueMultiplier(state);
        for (int m = 0; m < multiplier; ++m) {
            result.push_back(&unique);
        }
    }
    return result;
}

bool UniqueMap::hasMatchingUnique(UniqueType uniqueType, const GameContext& state) const {
    const std::vector<Unique>* list = getUniqueListPtr(uniqueType);
    if (list == nullptr) {
        return false;
    }
    for (const Unique& unique : *list) {
        if (!unique.isTimedTriggerable && unique.conditionalsApply(state)) {
            return true;
        }
    }
    return false;
}

bool UniqueMap::hasMatchingTagUnique(std::string_view uniqueTag, const GameContext& state) const {
    const std::vector<Unique>* list = getTagUniqueListPtr(uniqueTag);
    if (list == nullptr) {
        return false;
    }
    for (std::size_t i = 0; i < list->size(); ++i) {
        const Unique& tagUnique = (*list)[i];
        if (!tagUnique.isTimedTriggerable && tagUnique.conditionalsApply(state)) {
            return true;
        }
    }
    return false;
}

std::vector<const Unique*> UniqueMap::getAllUniques() const {
    std::vector<const Unique*> result;
    result.reserve(size());
    for (const auto& [placeholder, list] : tagUniqueMap_) {
        (void)placeholder;
        for (const Unique& unique : list) {
            result.push_back(&unique);
        }
    }
    return result;
}

std::vector<const Unique*> UniqueMap::getTriggeredUniques(
    UniqueType trigger,
    const GameContext& gameContext,
    const std::function<bool(const Unique&)>& triggerFilter) const {
    std::vector<const Unique*> result;
    for (const std::vector<Unique>* list : typedUniqueMap_) {
        if (list == nullptr) {
            continue;
        }
        for (const Unique& unique : *list) {
            const auto& triggerMods = unique.getModifiers(trigger);
            if (triggerMods.empty()) {
                continue;
            }
            bool matchedTrigger = !triggerFilter;
            if (triggerFilter) {
                for (const Unique& mod : triggerMods) {
                    if (triggerFilter(mod)) {
                        matchedTrigger = true;
                        break;
                    }
                }
            }
            if (!matchedTrigger || !unique.conditionalsApply(gameContext)) {
                continue;
            }
            const int multiplier = unique.getUniqueMultiplier(gameContext);
            for (int m = 0; m < multiplier; ++m) {
                result.push_back(&unique);
            }
        }
    }
    return result;
}

bool UniqueMap::operator==(const UniqueMap& other) const {
    return tagUniqueMap_ == other.tagUniqueMap_;
}

} // namespace unciv::models::ruleset::unique
