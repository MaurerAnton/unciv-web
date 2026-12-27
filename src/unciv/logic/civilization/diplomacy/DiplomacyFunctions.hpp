#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"

#include <vector>

namespace unciv::logic::civilization::diplomacy {

/**
 * Civilization-scoped diplomatic helper operations: first contact / meeting gifts,
 * war-state queries, embassy checks/removal, Declaration of Friendship / Research Agreement /
 * Defensive Pact eligibility, Research Agreement cost calculation, and territory pass-through checks.
 *
 * Mirrors `com.unciv.logic.civilization.diplomacy.DiplomacyFunctions` 1:1.
 */
class DiplomacyFunctions {
public:
    /** Non-owning pointer to the owning [Civilization] (`val civInfo: Civilization`). */
    Civilization* civInfo = nullptr;

    DiplomacyFunctions() = default;
    explicit DiplomacyFunctions(Civilization& civInfoRef) noexcept : civInfo(&civInfoRef) {}
    explicit DiplomacyFunctions(Civilization* civInfoPtr) noexcept : civInfo(civInfoPtr) {}
    DiplomacyFunctions(const DiplomacyFunctions&) = default;
    DiplomacyFunctions& operator=(const DiplomacyFunctions&) = default;
    DiplomacyFunctions(DiplomacyFunctions&&) noexcept = default;
    DiplomacyFunctions& operator=(DiplomacyFunctions&&) noexcept = default;
    ~DiplomacyFunctions() = default;

    void setCivInfo(Civilization& civInfoRef) noexcept { civInfo = &civInfoRef; }
    void setCivInfo(Civilization* civInfoPtr) noexcept { civInfo = civInfoPtr; }

    bool isCivInfoInitialized() const noexcept { return civInfo != nullptr; }
    Civilization& getCivInfo();
    const Civilization& getCivInfo() const;

    /**
     * A sorted list of all other civs we know (excluding barbarians and spectators).
     * Mirrors `fun getKnownCivsSorted(includeCityStates: Boolean = true, includeDefeated: Boolean = false)`.
     */
    std::vector<Civilization*> getKnownCivsSorted(bool includeCityStates = true,
                                                  bool includeDefeated = false) const;

    /** Establishes bidirectional diplomatic contact between `civInfo` and [otherCiv]. */
    void makeCivilizationsMeet(Civilization& otherCiv, bool warOnContact = false);

    bool isAtWarWith(const Civilization& otherCiv) const;

    /** Test if we can offer our embassy to [otherCiv]. */
    bool canOfferEmbassyTo(const Civilization& otherCiv) const;

    /** Test if we can establish an embassy in [otherCiv]'s capital. */
    bool canEstablishEmbassyWith(const Civilization& otherCiv) const;

    bool meetsEmbassyRequirementFor(const Civilization& otherCiv) const;

    /** Remove mutual embassies from both civs. */
    void removeEmbassies(Civilization& otherCiv);

    bool canSignDeclarationOfFriendshipWith(const Civilization& otherCiv) const;

    bool canSignResearchAgreement() const;

    bool canSignResearchAgreementNoCostWith(const Civilization& otherCiv) const;

    bool canSignResearchAgreementWith(const Civilization& otherCiv) const;

    int getResearchAgreementCost(const Civilization& otherCiv) const;

    bool canSignDefensivePact() const;

    bool canSignDefensivePactWith(const Civilization& otherCiv) const;

    /**
     * Returns whether units of `civInfo` can pass through tiles owned by [otherCiv],
     * considering only civ-wide filters.
     */
    bool canPassThroughTiles(const Civilization& otherCiv) const;

private:
    void meetCiv(Civilization& otherCiv, bool warOnContact = false);

    /**
     * If denunciation happened this turn from either side, establishing an embassy again
     * is possible only from next turn.
     */
    bool isDenouncedThisTurn(const DiplomacyManager& diploManager) const;

    /**
     * Basic check if we can trade embassies; does not check all prerequisites.
     * Use [canOfferEmbassyTo] and [canEstablishEmbassyWith] instead.
     */
    bool canTradeEmbassies() const;
};

} // namespace unciv::logic::civilization::diplomacy
