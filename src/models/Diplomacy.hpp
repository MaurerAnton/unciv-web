#pragma once

#include <string>
#include <unordered_map>
#include <utility>
#include <vector>
#include <nlohmann/json.hpp>

namespace unciv {

class CivilizationInfo;

enum class DiplomaticState {
    Unmet = 0,
    Peace = 1,
    War = 2
};

// Active timed resource trade between two civilizations (30 turns standard).
struct TradeDeal {
    std::string fromCiv;
    std::string toCiv;
    std::string resource;
    int turnsRemaining = 30;

    nlohmann::json toJson() const;
    static TradeDeal fromJson(const nlohmann::json& j);
};

struct DiplomaticRelation {
    std::string civA;
    std::string civB;
    DiplomaticState state = DiplomaticState::Unmet;
    bool openBordersAtoB = false;
    bool openBordersBtoA = false;
    int openBordersTurnsAtoB = 0;
    int openBordersTurnsBtoA = 0;
    int peaceTreatyTurns = 0;
    int friendshipTurns = 0;
    int denouncedAToBTurns = 0;
    int denouncedBToATurns = 0;
    int turnsAtWar = 0;
    int warCasualtiesA = 0;
    int warCasualtiesB = 0;
    int tradeBonus = 0;
    int warmongerPenaltyA = 0; // B's penalty toward A
    int warmongerPenaltyB = 0; // A's penalty toward B
    int metOnTurn = -1;

    nlohmann::json toJson() const;
    static DiplomaticRelation fromJson(const nlohmann::json& j);
};

struct PeaceEvaluation {
    bool willAccept = false;
    int goldFromProposer = 0; // >0 means responder demands gold; <0 means responder offers gold
    std::string reason;
};

struct OpinionBreakdown {
    int total = 0;
    std::string attitude = "Neutral";
    std::vector<std::pair<std::string, int>> factors;
};

// Manages diplomatic relations, war/peace, open borders, and resource deals
// between all civilizations on the map.
class DiplomacyManager {
public:
    std::unordered_map<std::string, DiplomaticRelation> relations;
    std::vector<TradeDeal> activeDeals;

    static std::string relationKey(const std::string& a, const std::string& b);

    DiplomaticRelation* getRelation(const std::string& a, const std::string& b);
    const DiplomaticRelation* getRelation(const std::string& a, const std::string& b) const;
    DiplomaticRelation& getOrCreateRelation(const std::string& a, const std::string& b);

    bool haveMet(const std::string& a, const std::string& b) const;
    bool areAtWar(const std::string& a, const std::string& b) const;
    bool hasOpenBorders(const std::string& visitorCiv, const std::string& hostCiv) const;
    bool areFriends(const std::string& a, const std::string& b) const;
    bool hasDenounced(const std::string& byCiv, const std::string& targetCiv) const;
    int peaceTreatyTurnsLeft(const std::string& a, const std::string& b) const;

    bool meet(CivilizationInfo* a, CivilizationInfo* b, int turn);
    bool canDeclareWar(const std::string& a, const std::string& b) const;
    bool declareWar(CivilizationInfo* aggressor, CivilizationInfo* target, int turn,
                    const std::vector<CivilizationInfo*>& allCivs);

    PeaceEvaluation evaluatePeace(const CivilizationInfo* proposer,
                                  const CivilizationInfo* responder) const;
    bool makePeace(CivilizationInfo* a, CivilizationInfo* b, int goldFromAToB, int turn);

    void recordCasualty(const std::string& loserCiv, const std::string& winnerCiv, int weight);

    OpinionBreakdown getOpinion(const CivilizationInfo* aiCiv,
                                const CivilizationInfo* aboutCiv) const;

    bool proposeOpenBorders(CivilizationInfo* proposer, CivilizationInfo* target,
                            int goldOffered, bool mutual, std::string& reply);
    bool proposeFriendship(CivilizationInfo* proposer, CivilizationInfo* target,
                           std::string& reply);
    bool denounce(CivilizationInfo* proposer, CivilizationInfo* target, std::string& reply);
    bool proposeResourceTrade(CivilizationInfo* proposer, CivilizationInfo* target,
                              const std::string& offerResource, const std::string& requestResource,
                              int goldFromProposer, std::string& reply);

    std::unordered_map<std::string, int> getImportedResources(const std::string& civName) const;
    std::unordered_map<std::string, int> getExportedResources(const std::string& civName) const;

    void nextTurn(const std::vector<CivilizationInfo*>& allCivs);

    nlohmann::json toJson() const;
    void fromJson(const nlohmann::json& j);
};

} // namespace unciv
