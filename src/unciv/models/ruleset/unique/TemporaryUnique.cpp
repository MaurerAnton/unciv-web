#include "unciv/models/ruleset/unique/TemporaryUnique.hpp"

#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::models::ruleset::unique {

namespace {

std::mutex& uniqueHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

TemporaryUnique::UniqueHooks& uniqueHooksSlot() {
    static TemporaryUnique::UniqueHooks hooks;
    return hooks;
}

TemporaryUnique::UniqueHooks currentUniqueHooks() {
    std::lock_guard<std::mutex> lock(uniqueHooksMutex());
    return uniqueHooksSlot();
}

} // namespace

void TemporaryUnique::setUniqueHooks(UniqueHooks hooks) {
    std::lock_guard<std::mutex> lock(uniqueHooksMutex());
    uniqueHooksSlot() = std::move(hooks);
}

TemporaryUnique::UniqueHooks TemporaryUnique::getUniqueHooks() {
    return currentUniqueHooks();
}

void TemporaryUnique::resetUniqueHooks() {
    std::lock_guard<std::mutex> lock(uniqueHooksMutex());
    uniqueHooksSlot() = UniqueHooks{};
}

TemporaryUnique::TemporaryUnique() = default;

TemporaryUnique::TemporaryUnique(const Unique& uniqueObject, int turns) {
    const auto hooks = currentUniqueHooks();
    if (!hooks.getUniqueText || !hooks.extractConditionalTimedUniqueText) {
        throw std::runtime_error(
            "TemporaryUnique(const Unique&, int) requires UniqueHooks::getUniqueText and "
            "UniqueHooks::extractConditionalTimedUniqueText to be registered");
    }

    const auto turnsText = hooks.extractConditionalTimedUniqueText(uniqueObject);
    if (!turnsText.has_value()) {
        throw std::out_of_range(
            "TemporaryUnique requires a ConditionalTimedUnique modifier on the source Unique");
    }

    const std::string rawText = hooks.getUniqueText(uniqueObject);
    unique = gdx::str::trim(gdx::str::replaceFirst(rawText, "<" + *turnsText + ">", ""));

    if (hooks.getUniqueSourceObjectType) {
        sourceObjectType_ = hooks.getUniqueSourceObjectType(uniqueObject);
        if (sourceObjectType_.has_value() && hooks.uniqueTargetToString) {
            sourceObjectTypeName_ = hooks.uniqueTargetToString(*sourceObjectType_);
        }
    }
    if (hooks.getUniqueSourceObjectName) {
        sourceObjectName_ = hooks.getUniqueSourceObjectName(uniqueObject);
    }
    turnsLeft = turns;
}

TemporaryUnique::TemporaryUnique(std::string uniqueText,
                                 int turns,
                                 std::optional<UniqueTarget> sourceObjectType,
                                 std::optional<std::string> sourceObjectName)
    : unique(std::move(uniqueText)),
      turnsLeft(turns),
      sourceObjectType_(sourceObjectType),
      sourceObjectName_(std::move(sourceObjectName)) {
    if (sourceObjectType_.has_value()) {
        const auto hooks = currentUniqueHooks();
        if (hooks.uniqueTargetToString) {
            sourceObjectTypeName_ = hooks.uniqueTargetToString(*sourceObjectType_);
        }
    }
}

TemporaryUnique::TemporaryUnique(const TemporaryUnique& other)
    : unique(other.unique),
      turnsLeft(other.turnsLeft),
      sourceObjectType_(other.sourceObjectType_),
      sourceObjectTypeName_(other.sourceObjectTypeName_),
      sourceObjectName_(other.sourceObjectName_),
      uniqueObjectCache_(nullptr) {}

TemporaryUnique& TemporaryUnique::operator=(const TemporaryUnique& other) {
    if (this == &other) {
        return *this;
    }
    unique = other.unique;
    turnsLeft = other.turnsLeft;
    sourceObjectType_ = other.sourceObjectType_;
    sourceObjectTypeName_ = other.sourceObjectTypeName_;
    sourceObjectName_ = other.sourceObjectName_;
    uniqueObjectCache_.reset();
    return *this;
}

TemporaryUnique::TemporaryUnique(TemporaryUnique&& other) noexcept = default;
TemporaryUnique& TemporaryUnique::operator=(TemporaryUnique&& other) noexcept = default;
TemporaryUnique::~TemporaryUnique() = default;

void TemporaryUnique::setSourceObjectType(std::optional<UniqueTarget> sourceObjectType) {
    sourceObjectType_ = sourceObjectType;
    sourceObjectTypeName_.reset();
    if (sourceObjectType_.has_value()) {
        const auto hooks = currentUniqueHooks();
        if (hooks.uniqueTargetToString) {
            sourceObjectTypeName_ = hooks.uniqueTargetToString(*sourceObjectType_);
        }
    }
    uniqueObjectCache_.reset();
}

void TemporaryUnique::setSourceObjectName(std::optional<std::string> sourceObjectName) {
    sourceObjectName_ = std::move(sourceObjectName);
    uniqueObjectCache_.reset();
}

std::optional<UniqueTarget> TemporaryUnique::resolveSourceObjectType() const {
    if (sourceObjectType_.has_value()) {
        return sourceObjectType_;
    }
    if (sourceObjectTypeName_.has_value()) {
        const auto hooks = currentUniqueHooks();
        if (hooks.uniqueTargetFromString) {
            return hooks.uniqueTargetFromString(*sourceObjectTypeName_);
        }
    }
    return std::nullopt;
}

std::shared_ptr<Unique> TemporaryUnique::getUniqueObjectPtr() const {
    if (!uniqueObjectCache_) {
        const auto hooks = currentUniqueHooks();
        if (!hooks.createUnique) {
            throw std::runtime_error(
                "TemporaryUnique::uniqueObject requires UniqueHooks::createUnique to be registered");
        }
        uniqueObjectCache_ =
            hooks.createUnique(unique, resolveSourceObjectType(), sourceObjectName_);
    }
    return uniqueObjectCache_;
}

const Unique& TemporaryUnique::uniqueObject() const {
    auto ptr = getUniqueObjectPtr();
    if (!ptr) {
        throw std::runtime_error("TemporaryUnique::uniqueObject hook returned nullptr");
    }
    return *ptr;
}

void TemporaryUnique::invalidateUniqueObjectCache() const noexcept {
    uniqueObjectCache_.reset();
}

TemporaryUnique TemporaryUnique::clone() const {
    TemporaryUnique copy;
    copy.unique = unique;
    copy.sourceObjectType_ = sourceObjectType_;
    copy.sourceObjectTypeName_ = sourceObjectTypeName_;
    copy.sourceObjectName_ = sourceObjectName_;
    copy.turnsLeft = turnsLeft;
    return copy;
}

bool TemporaryUnique::operator==(const TemporaryUnique& other) const {
    const auto lhsType = resolveSourceObjectType();
    const auto rhsType = other.resolveSourceObjectType();
    const bool typesEqual =
        (lhsType.has_value() || rhsType.has_value())
            ? (lhsType == rhsType)
            : (sourceObjectTypeName_ == other.sourceObjectTypeName_);
    return unique == other.unique &&
           turnsLeft == other.turnsLeft &&
           typesEqual &&
           sourceObjectName_ == other.sourceObjectName_;
}

nlohmann::json TemporaryUnique::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    if (!unique.empty()) {
        j["unique"] = unique;
    }

    if (sourceObjectType_.has_value()) {
        const auto hooks = currentUniqueHooks();
        if (hooks.uniqueTargetToString) {
            j["sourceObjectType"] = hooks.uniqueTargetToString(*sourceObjectType_);
        } else if (sourceObjectTypeName_.has_value()) {
            j["sourceObjectType"] = *sourceObjectTypeName_;
        } else {
            j["sourceObjectType"] = static_cast<int>(*sourceObjectType_);
        }
    } else if (sourceObjectTypeName_.has_value()) {
        j["sourceObjectType"] = *sourceObjectTypeName_;
    }

    if (sourceObjectName_.has_value()) {
        j["sourceObjectName"] = *sourceObjectName_;
    }

    if (turnsLeft != 0) {
        j["turnsLeft"] = turnsLeft;
    }
    return j;
}

TemporaryUnique TemporaryUnique::fromJson(const nlohmann::json& j) {
    TemporaryUnique result;
    if (!j.is_object()) {
        return result;
    }

    if (j.contains("unique") && j.at("unique").is_string()) {
        result.unique = j.at("unique").get<std::string>();
    }

    if (j.contains("sourceObjectType") && !j.at("sourceObjectType").is_null()) {
        const auto& typeNode = j.at("sourceObjectType");
        if (typeNode.is_string()) {
            const std::string typeName = typeNode.get<std::string>();
            result.sourceObjectTypeName_ = typeName;
            const auto hooks = currentUniqueHooks();
            if (hooks.uniqueTargetFromString) {
                result.sourceObjectType_ = hooks.uniqueTargetFromString(typeName);
            }
        } else if (typeNode.is_number_integer()) {
            result.sourceObjectType_ = static_cast<UniqueTarget>(typeNode.get<int>());
            const auto hooks = currentUniqueHooks();
            if (hooks.uniqueTargetToString) {
                result.sourceObjectTypeName_ = hooks.uniqueTargetToString(*result.sourceObjectType_);
            }
        }
    }

    if (j.contains("sourceObjectName") && j.at("sourceObjectName").is_string()) {
        result.sourceObjectName_ = j.at("sourceObjectName").get<std::string>();
    }

    if (j.contains("turnsLeft") && j.at("turnsLeft").is_number()) {
        result.turnsLeft = j.at("turnsLeft").get<int>();
    }

    return result;
}

void to_json(nlohmann::json& j, const TemporaryUnique& tempUnique) {
    j = tempUnique.toJson();
}

void from_json(const nlohmann::json& j, TemporaryUnique& tempUnique) {
    tempUnique = TemporaryUnique::fromJson(j);
}

void endTurn(std::vector<TemporaryUnique>& temporaryUniques) {
    for (auto& tempUnique : temporaryUniques) {
        if (tempUnique.turnsLeft >= 0) {
            tempUnique.turnsLeft -= 1;
        }
    }
    std::erase_if(temporaryUniques, [](const TemporaryUnique& tempUnique) {
        return tempUnique.turnsLeft == 0;
    });
}

std::vector<const Unique*> getMatchingTagUniques(
    const std::vector<TemporaryUnique>& temporaryUniques,
    UniqueType uniqueType,
    const GameContext& gameContext) {
    std::vector<const Unique*> result;
    if (temporaryUniques.empty()) {
        return result;
    }

    const auto hooks = currentUniqueHooks();
    if (!hooks.getUniqueType || !hooks.conditionalsApply) {
        return result;
    }

    for (const auto& entry : temporaryUniques) {
        auto uPtr = entry.getUniqueObjectPtr();
        if (!uPtr) continue;
        const auto entryType = hooks.getUniqueType(*uPtr);
        if (entryType.has_value() && *entryType == uniqueType &&
            hooks.conditionalsApply(*uPtr, gameContext)) {
            const int multiplier =
                hooks.getUniqueMultiplier ? hooks.getUniqueMultiplier(*uPtr, gameContext) : 1;
            for (int m = 0; m < multiplier; ++m) {
                result.push_back(uPtr.get());
            }
        }
    }
    return result;
}

std::vector<std::shared_ptr<Unique>> getMatchingTagUniquePtrs(
    const std::vector<TemporaryUnique>& temporaryUniques,
    UniqueType uniqueType,
    const GameContext& gameContext) {
    std::vector<std::shared_ptr<Unique>> result;
    if (temporaryUniques.empty()) {
        return result;
    }

    const auto hooks = currentUniqueHooks();
    if (!hooks.getUniqueType || !hooks.conditionalsApply) {
        return result;
    }

    for (const auto& entry : temporaryUniques) {
        auto uPtr = entry.getUniqueObjectPtr();
        if (!uPtr) continue;
        const auto entryType = hooks.getUniqueType(*uPtr);
        if (entryType.has_value() && *entryType == uniqueType &&
            hooks.conditionalsApply(*uPtr, gameContext)) {
            const int multiplier =
                hooks.getUniqueMultiplier ? hooks.getUniqueMultiplier(*uPtr, gameContext) : 1;
            for (int m = 0; m < multiplier; ++m) {
                result.push_back(uPtr);
            }
        }
    }
    return result;
}

void forEachMatchingUnique(const std::vector<TemporaryUnique>& temporaryUniques,
                           UniqueType uniqueType,
                           const GameContext& gameContext,
                           const std::function<void(const Unique&)>& op) {
    if (!op || temporaryUniques.empty()) {
        return;
    }

    const auto hooks = currentUniqueHooks();
    if (!hooks.getUniqueType || !hooks.conditionalsApply) {
        return;
    }

    for (std::size_t i = 0; i < temporaryUniques.size(); ++i) {
        auto uPtr = temporaryUniques[i].getUniqueObjectPtr();
        if (!uPtr) continue;
        const auto entryType = hooks.getUniqueType(*uPtr);
        if (entryType.has_value() && *entryType == uniqueType &&
            hooks.conditionalsApply(*uPtr, gameContext)) {
            if (hooks.forEachMultiplied) {
                hooks.forEachMultiplied(*uPtr, gameContext, op);
            } else {
                const int multiplier =
                    hooks.getUniqueMultiplier ? hooks.getUniqueMultiplier(*uPtr, gameContext) : 1;
                for (int m = 0; m < multiplier; ++m) {
                    op(*uPtr);
                }
            }
        }
    }
}

} // namespace unciv::models::ruleset::unique
