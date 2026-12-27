#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset::unique {

/**
 * Serializable timed unique stored on Civilization.temporaryUniques.
 *
 * Mirrors com.unciv.models.ruleset.unique.TemporaryUnique 1:1.
 * Strips the `<for [N] turns>` ConditionalTimedUnique modifier upon construction
 * and lazily instantiates a transient Unique object on demand.
 */
class TemporaryUnique {
public:
    /** Marker corresponding to com.unciv.logic.IsPartOfGameInfoSerialization. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    /**
     * Optional runtime callbacks bridging forward-declared Unique, UniqueTarget,
     * and UniqueType without requiring Unique.hpp or UniqueType.hpp in this header.
     */
    struct UniqueHooks {
        /** Constructs a Unique(text, sourceObjectType, sourceObjectName). */
        std::function<std::shared_ptr<Unique>(const std::string& text,
                                              std::optional<UniqueTarget> sourceObjectType,
                                              std::optional<std::string> sourceObjectName)>
            createUnique;

        /** Returns uniqueObject.getModifiers(UniqueType.ConditionalTimedUnique).first().text. */
        std::function<std::optional<std::string>(const Unique&)>
            extractConditionalTimedUniqueText;

        /** Field readers for constructing TemporaryUnique from a Unique reference. */
        std::function<std::string(const Unique&)> getUniqueText;
        std::function<std::optional<UniqueTarget>(const Unique&)> getUniqueSourceObjectType;
        std::function<std::optional<std::string>(const Unique&)> getUniqueSourceObjectName;

        /** Matching and multiplication helpers used by collection extensions. */
        std::function<std::optional<UniqueType>(const Unique&)> getUniqueType;
        std::function<bool(const Unique&, const GameContext&)> conditionalsApply;
        std::function<int(const Unique&, const GameContext&)> getUniqueMultiplier;
        std::function<void(const Unique&, const GameContext&, const std::function<void(const Unique&)>&)>
            forEachMultiplied;

        /** Enum name serialization hooks for forward-declared UniqueTarget. */
        std::function<std::string(UniqueTarget)> uniqueTargetToString;
        std::function<std::optional<UniqueTarget>(std::string_view)> uniqueTargetFromString;
    };

    std::string unique;
    int turnsLeft = 0;

    TemporaryUnique();

    /**
     * Mirrors constructor(uniqueObject: Unique, turns: Int).
     * Strips the first ConditionalTimedUnique modifier `<turnsText>` from uniqueObject.text,
     * trims the result, preserves sourceObjectType/sourceObjectName, and sets turnsLeft = turns.
     */
    TemporaryUnique(const Unique& uniqueObject, int turns);

    /** Direct value constructor for tests and explicit construction without a pre-built Unique. */
    TemporaryUnique(std::string uniqueText,
                    int turns,
                    std::optional<UniqueTarget> sourceObjectType = std::nullopt,
                    std::optional<std::string> sourceObjectName = std::nullopt);

    /**
     * Compile-time typed factory mirroring constructor(uniqueObject: Unique, turns: Int)
     * directly when Unique.hpp and UniqueType.hpp are complete at the call site.
     */
    template <typename UniqueT, typename UniqueTypeT = UniqueType>
    static TemporaryUnique fromUnique(const UniqueT& uniqueObject, int turns) {
        const auto timedModifiers = uniqueObject.getModifiers(UniqueTypeT::ConditionalTimedUnique);
        if (timedModifiers.empty()) {
            throw std::out_of_range(
                "TemporaryUnique requires a ConditionalTimedUnique modifier on the source Unique");
        }
        const auto& firstMod = timedModifiers.front();
        std::string turnsText;
        if constexpr (std::is_pointer_v<std::remove_cvref_t<decltype(firstMod)>>) {
            if (firstMod == nullptr) {
                throw std::out_of_range(
                    "TemporaryUnique requires a non-null ConditionalTimedUnique modifier");
            }
            turnsText = firstMod->text;
        } else {
            turnsText = firstMod.text;
        }
        const std::string stripped =
            gdx::str::trim(gdx::str::replaceFirst(uniqueObject.text, "<" + turnsText + ">", ""));
        return TemporaryUnique(stripped, turns, uniqueObject.sourceObjectType,
                               uniqueObject.sourceObjectName);
    }

    TemporaryUnique(const TemporaryUnique& other);
    TemporaryUnique& operator=(const TemporaryUnique& other);
    TemporaryUnique(TemporaryUnique&& other) noexcept;
    TemporaryUnique& operator=(TemporaryUnique&& other) noexcept;
    ~TemporaryUnique();

    std::optional<UniqueTarget> getSourceObjectType() const noexcept { return sourceObjectType_; }
    void setSourceObjectType(std::optional<UniqueTarget> sourceObjectType);

    const std::optional<std::string>& getSourceObjectTypeName() const noexcept {
        return sourceObjectTypeName_;
    }

    const std::optional<std::string>& getSourceObjectName() const noexcept {
        return sourceObjectName_;
    }
    void setSourceObjectName(std::optional<std::string> sourceObjectName);

    /**
     * Lazily constructs and caches Unique(unique, sourceObjectType, sourceObjectName)
     * via registered UniqueHooks. Mirrors `@delegate:Transient val uniqueObject: Unique by lazy`.
     */
    std::shared_ptr<Unique> getUniqueObjectPtr() const;

    /**
     * Returns a reference to the lazily instantiated Unique object.
     * Throws std::runtime_error if UniqueHooks::createUnique is not registered.
     */
    const Unique& uniqueObject() const;

    /**
     * Compile-time typed lazy accessor mirroring `val uniqueObject: Unique by lazy`
     * directly when Unique.hpp is complete at the call site.
     */
    template <typename UniqueT = Unique>
    const UniqueT& getUniqueObject() const {
        if (!uniqueObjectCache_) {
            uniqueObjectCache_ =
                std::make_shared<UniqueT>(unique, resolveSourceObjectType(), sourceObjectName_);
        }
        return *uniqueObjectCache_;
    }

    /** Clears the transient cached Unique instance so it is rebuilt on next access. */
    void invalidateUniqueObjectCache() const noexcept;

    /** Mirrors TemporaryUnique.clone(). */
    TemporaryUnique clone() const;

    bool operator==(const TemporaryUnique& other) const;
    bool operator!=(const TemporaryUnique& other) const { return !(*this == other); }

    nlohmann::json toJson() const;
    static TemporaryUnique fromJson(const nlohmann::json& j);

    static void setUniqueHooks(UniqueHooks hooks);
    static UniqueHooks getUniqueHooks();
    static void resetUniqueHooks();

private:
    std::optional<UniqueTarget> resolveSourceObjectType() const;

    std::optional<UniqueTarget> sourceObjectType_;
    /** Preserves serialized UniqueTarget enum name if deserialized before hooks are registered. */
    std::optional<std::string> sourceObjectTypeName_;
    std::optional<std::string> sourceObjectName_;

    // Transient lazy cache; excluded from JSON serialization.
    mutable std::shared_ptr<Unique> uniqueObjectCache_;
};

void to_json(nlohmann::json& j, const TemporaryUnique& tempUnique);
void from_json(const nlohmann::json& j, TemporaryUnique& tempUnique);

// Extension functions mirroring Kotlin's ArrayList<TemporaryUnique> extensions

/**
 * Mirrors ArrayList<TemporaryUnique>.endTurn():
 * Decrements turnsLeft for all entries with turnsLeft >= 0, then removes all entries
 * whose turnsLeft has reached 0 (negative turnsLeft denotes permanent/infinite duration).
 */
void endTurn(std::vector<TemporaryUnique>& temporaryUniques);

/**
 * Mirrors ArrayList<TemporaryUnique>.getMatchingTagUniques(uniqueType, gameContext).
 * Returns non-owning pointers to each matching cached Unique repeated by its multiplier.
 */
std::vector<const Unique*> getMatchingTagUniques(
    const std::vector<TemporaryUnique>& temporaryUniques,
    UniqueType uniqueType,
    const GameContext& gameContext);

/**
 * Shared-ownership variant of getMatchingTagUniques returning std::shared_ptr<Unique>.
 */
std::vector<std::shared_ptr<Unique>> getMatchingTagUniquePtrs(
    const std::vector<TemporaryUnique>& temporaryUniques,
    UniqueType uniqueType,
    const GameContext& gameContext);

/**
 * Mirrors ArrayList<TemporaryUnique>.forEachMatchingUnique(uniqueType, gameContext, op).
 */
void forEachMatchingUnique(const std::vector<TemporaryUnique>& temporaryUniques,
                           UniqueType uniqueType,
                           const GameContext& gameContext,
                           const std::function<void(const Unique&)>& op);

/**
 * Compile-time typed variant of getMatchingTagUniques when Unique.hpp is complete.
 */
template <typename UniqueT = Unique>
std::vector<const UniqueT*> getMatchingTagUniquesTyped(
    const std::vector<TemporaryUnique>& temporaryUniques,
    UniqueType uniqueType,
    const GameContext& gameContext) {
    std::vector<const UniqueT*> result;
    for (const auto& entry : temporaryUniques) {
        const UniqueT& u = entry.getUniqueObject<UniqueT>();
        if (u.type == uniqueType && u.conditionalsApply(gameContext)) {
            const int multiplier = u.getUniqueMultiplier(gameContext);
            for (int m = 0; m < multiplier; ++m) {
                result.push_back(&u);
            }
        }
    }
    return result;
}

/**
 * Compile-time typed variant of forEachMatchingUnique when Unique.hpp is complete.
 */
template <typename UniqueT = Unique, typename Op>
void forEachMatchingUniqueTyped(const std::vector<TemporaryUnique>& temporaryUniques,
                                UniqueType uniqueType,
                                const GameContext& gameContext,
                                Op&& op) {
    for (std::size_t i = 0; i < temporaryUniques.size(); ++i) {
        const UniqueT& u = temporaryUniques[i].getUniqueObject<UniqueT>();
        if (u.type == uniqueType && u.conditionalsApply(gameContext)) {
            u.forEachMultiplied(gameContext, op);
        }
    }
}

} // namespace unciv::models::ruleset::unique
