#include "unciv/models/ModConstants.hpp"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <iomanip>
#include <sstream>

namespace unciv::models {

namespace {

std::uint32_t withHash(std::uint32_t current, std::uint32_t fieldHash) {
    return current * 31u + fieldHash;
}

std::uint32_t hashInt(int value) {
    return static_cast<std::uint32_t>(value);
}

std::uint32_t hashFloat(float value) {
    if (std::isnan(value)) return 0x7fc00000u;
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

std::uint32_t hashDouble(double value) {
    if (std::isnan(value)) {
        constexpr std::uint64_t nanBits = 0x7ff8000000000000ULL;
        return static_cast<std::uint32_t>(nanBits ^ (nanBits >> 32));
    }
    std::uint64_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    return static_cast<std::uint32_t>(bits ^ (bits >> 32));
}

std::string formatFloat(float value) {
    std::ostringstream oss;
    oss << std::setprecision(7) << value;
    std::string s = oss.str();
    if (s.find('.') == std::string::npos && s.find('e') == std::string::npos &&
        s.find('E') == std::string::npos && !std::isnan(value) && !std::isinf(value)) {
        s += ".0";
    }
    return s;
}

std::string formatDouble(double value) {
    std::ostringstream oss;
    oss << std::setprecision(15) << value;
    std::string s = oss.str();
    if (s.find('.') == std::string::npos && s.find('e') == std::string::npos &&
        s.find('E') == std::string::npos && !std::isnan(value) && !std::isinf(value)) {
        s += ".0";
    }
    return s;
}

void readIntField(const nlohmann::json& j, const char* name, int& out) {
    auto it = j.find(name);
    if (it == j.end() || it->is_null()) return;
    if (it->is_number_integer()) {
        out = it->get<int>();
    } else if (it->is_number_unsigned()) {
        out = static_cast<int>(it->get<std::uint64_t>());
    } else if (it->is_number_float()) {
        out = static_cast<int>(it->get<double>());
    }
}

void readFloatField(const nlohmann::json& j, const char* name, float& out) {
    auto it = j.find(name);
    if (it == j.end() || it->is_null()) return;
    if (it->is_number()) {
        out = it->get<float>();
    }
}

void readDoubleField(const nlohmann::json& j, const char* name, double& out) {
    auto it = j.find(name);
    if (it == j.end() || it->is_null()) return;
    if (it->is_number()) {
        out = it->get<double>();
    }
}

} // namespace

const ModConstants ModConstants::defaults{};

int ModConstants::UnitUpgradeCost::hashCode() const {
    std::uint32_t result = hashFloat(base);
    result = withHash(result, hashFloat(perProduction));
    result = withHash(result, hashFloat(eraMultiplier));
    result = withHash(result, hashFloat(exponent));
    result = withHash(result, hashInt(roundTo));
    return static_cast<int>(result);
}

std::string ModConstants::UnitUpgradeCost::toString() const {
    std::ostringstream oss;
    oss << "UnitUpgradeCost(base=" << formatFloat(base)
        << ", perProduction=" << formatFloat(perProduction)
        << ", eraMultiplier=" << formatFloat(eraMultiplier)
        << ", exponent=" << formatFloat(exponent)
        << ", roundTo=" << roundTo << ')';
    return oss.str();
}

nlohmann::json ModConstants::UnitUpgradeCost::toJson() const {
    return nlohmann::json{
        {"base", base},
        {"perProduction", perProduction},
        {"eraMultiplier", eraMultiplier},
        {"exponent", exponent},
        {"roundTo", roundTo}
    };
}

ModConstants::UnitUpgradeCost ModConstants::UnitUpgradeCost::fromJson(const nlohmann::json& j) {
    UnitUpgradeCost result{};
    if (!j.is_object()) return result;
    readFloatField(j, "base", result.base);
    readFloatField(j, "perProduction", result.perProduction);
    readFloatField(j, "eraMultiplier", result.eraMultiplier);
    readFloatField(j, "exponent", result.exponent);
    readIntField(j, "roundTo", result.roundTo);
    return result;
}

void ModConstants::merge(const ModConstants& other) {
    if (other.maxXPfromBarbarians != defaults.maxXPfromBarbarians)
        maxXPfromBarbarians = other.maxXPfromBarbarians;

    if (other.cityStrengthBase != defaults.cityStrengthBase)
        cityStrengthBase = other.cityStrengthBase;
    if (other.cityStrengthPerPop != defaults.cityStrengthPerPop)
        cityStrengthPerPop = other.cityStrengthPerPop;
    if (other.cityStrengthFromTechsMultiplier != defaults.cityStrengthFromTechsMultiplier)
        cityStrengthFromTechsMultiplier = other.cityStrengthFromTechsMultiplier;
    if (other.cityStrengthFromTechsExponent != defaults.cityStrengthFromTechsExponent)
        cityStrengthFromTechsExponent = other.cityStrengthFromTechsExponent;
    if (other.cityStrengthFromTechsFullMultiplier != defaults.cityStrengthFromTechsFullMultiplier)
        cityStrengthFromTechsFullMultiplier = other.cityStrengthFromTechsFullMultiplier;
    if (other.cityStrengthFromGarrison != defaults.cityStrengthFromGarrison)
        cityStrengthFromGarrison = other.cityStrengthFromGarrison;

    if (other.unitSupplyPerPopulation != defaults.unitSupplyPerPopulation)
        unitSupplyPerPopulation = other.unitSupplyPerPopulation;

    if (other.minimalCityDistance != defaults.minimalCityDistance)
        minimalCityDistance = other.minimalCityDistance;
    if (other.minimalCityDistanceOnDifferentContinents != defaults.minimalCityDistanceOnDifferentContinents)
        minimalCityDistanceOnDifferentContinents = other.minimalCityDistanceOnDifferentContinents;

    if (other.baseCityBombardRange != defaults.baseCityBombardRange)
        baseCityBombardRange = other.baseCityBombardRange;
    if (other.cityWorkRange != defaults.cityWorkRange)
        cityWorkRange = other.cityWorkRange;
    if (other.cityExpandRange != defaults.cityExpandRange)
        cityExpandRange = other.cityExpandRange;

    if (other.cityAirUnitCapacity != defaults.cityAirUnitCapacity)
        cityAirUnitCapacity = other.cityAirUnitCapacity;

    if (other.goldGiftMultiplier != defaults.goldGiftMultiplier)
        goldGiftMultiplier = other.goldGiftMultiplier;
    if (other.goldGiftTradeMultiplier != defaults.goldGiftTradeMultiplier)
        goldGiftTradeMultiplier = other.goldGiftTradeMultiplier;
    if (other.goldGiftDegradationMultiplier != defaults.goldGiftDegradationMultiplier)
        goldGiftDegradationMultiplier = other.goldGiftDegradationMultiplier;

    if (other.unitUpgradeCost != defaults.unitUpgradeCost)
        unitUpgradeCost = other.unitUpgradeCost;

    if (other.naturalWonderCountMultiplier != defaults.naturalWonderCountMultiplier)
        naturalWonderCountMultiplier = other.naturalWonderCountMultiplier;
    if (other.naturalWonderCountAddedConstant != defaults.naturalWonderCountAddedConstant)
        naturalWonderCountAddedConstant = other.naturalWonderCountAddedConstant;

    if (other.ancientRuinCountMultiplier != defaults.ancientRuinCountMultiplier)
        ancientRuinCountMultiplier = other.ancientRuinCountMultiplier;
    if (other.maxLakeSize != defaults.maxLakeSize)
        maxLakeSize = other.maxLakeSize;
    if (other.riverCountMultiplier != defaults.riverCountMultiplier)
        riverCountMultiplier = other.riverCountMultiplier;
    if (other.minRiverLength != defaults.minRiverLength)
        minRiverLength = other.minRiverLength;
    if (other.maxRiverLength != defaults.maxRiverLength)
        maxRiverLength = other.maxRiverLength;

    if (other.religionLimitBase != defaults.religionLimitBase)
        religionLimitBase = other.religionLimitBase;
    if (other.religionLimitMultiplier != defaults.religionLimitMultiplier)
        religionLimitMultiplier = other.religionLimitMultiplier;

    if (other.pantheonBase != defaults.pantheonBase)
        pantheonBase = other.pantheonBase;
    if (other.pantheonGrowth != defaults.pantheonGrowth)
        pantheonGrowth = other.pantheonGrowth;

    if (other.workboatAutomationSearchMaxTiles != defaults.workboatAutomationSearchMaxTiles)
        workboatAutomationSearchMaxTiles = other.workboatAutomationSearchMaxTiles;
    if (other.minimumCityLocationTileValue != defaults.minimumCityLocationTileValue)
        minimumCityLocationTileValue = other.minimumCityLocationTileValue;

    if (other.minimumWarDuration != defaults.minimumWarDuration)
        minimumWarDuration = other.minimumWarDuration;
    if (other.baseTurnsUntilRevolt != defaults.baseTurnsUntilRevolt)
        baseTurnsUntilRevolt = other.baseTurnsUntilRevolt;
    if (other.cityStateElectionTurns != defaults.cityStateElectionTurns)
        cityStateElectionTurns = other.cityStateElectionTurns;

    if (other.maxGoldTradeOffer != defaults.maxGoldTradeOffer)
        maxGoldTradeOffer = other.maxGoldTradeOffer;

    if (other.tributeGlobalModifier != defaults.tributeGlobalModifier)
        tributeGlobalModifier = other.tributeGlobalModifier;
    if (other.tributeLocalModifier != defaults.tributeLocalModifier)
        tributeLocalModifier = other.tributeLocalModifier;

    if (other.maxSpyRank != defaults.maxSpyRank)
        maxSpyRank = other.maxSpyRank;
    if (other.spyRankSkillPercentBonus != defaults.spyRankSkillPercentBonus)
        spyRankSkillPercentBonus = other.spyRankSkillPercentBonus;
    if (other.spyRankStealPercentBonus != defaults.spyRankStealPercentBonus)
        spyRankStealPercentBonus = other.spyRankStealPercentBonus;
    if (other.spyTechStealCostModifier != defaults.spyTechStealCostModifier)
        spyTechStealCostModifier = other.spyTechStealCostModifier;

    if (other.scoreFromPopulation != defaults.scoreFromPopulation)
        scoreFromPopulation = other.scoreFromPopulation;
    if (other.scoreFromWonders != defaults.scoreFromWonders)
        scoreFromWonders = other.scoreFromWonders;

    if (other.maxImprovementTechErasForward != defaults.maxImprovementTechErasForward)
        maxImprovementTechErasForward = other.maxImprovementTechErasForward;
}

int ModConstants::hashCode() const {
    std::uint32_t result = 0u;
    result = withHash(result, hashInt(maxXPfromBarbarians));

    result = withHash(result, hashDouble(cityStrengthBase));
    result = withHash(result, hashDouble(cityStrengthPerPop));
    result = withHash(result, hashDouble(cityStrengthFromTechsMultiplier));
    result = withHash(result, hashDouble(cityStrengthFromTechsExponent));
    result = withHash(result, hashDouble(cityStrengthFromTechsFullMultiplier));
    result = withHash(result, hashDouble(cityStrengthFromGarrison));

    result = withHash(result, hashDouble(unitSupplyPerPopulation));

    result = withHash(result, hashInt(minimalCityDistance));
    result = withHash(result, hashInt(minimalCityDistanceOnDifferentContinents));

    result = withHash(result, hashInt(baseCityBombardRange));
    result = withHash(result, hashInt(cityWorkRange));
    result = withHash(result, hashInt(cityExpandRange));

    result = withHash(result, hashInt(cityAirUnitCapacity));

    result = withHash(result, hashFloat(goldGiftMultiplier));
    result = withHash(result, hashFloat(goldGiftTradeMultiplier));
    result = withHash(result, hashFloat(goldGiftDegradationMultiplier));

    result = withHash(result, static_cast<std::uint32_t>(unitUpgradeCost.hashCode()));

    result = withHash(result, hashFloat(naturalWonderCountMultiplier));
    result = withHash(result, hashFloat(naturalWonderCountAddedConstant));

    result = withHash(result, hashFloat(ancientRuinCountMultiplier));
    result = withHash(result, hashInt(maxLakeSize));
    result = withHash(result, hashFloat(riverCountMultiplier));
    result = withHash(result, hashInt(minRiverLength));
    result = withHash(result, hashInt(maxRiverLength));

    result = withHash(result, hashInt(religionLimitBase));
    result = withHash(result, hashFloat(religionLimitMultiplier));

    result = withHash(result, hashInt(pantheonBase));
    result = withHash(result, hashInt(pantheonGrowth));

    result = withHash(result, hashInt(workboatAutomationSearchMaxTiles));
    result = withHash(result, hashFloat(minimumCityLocationTileValue));

    result = withHash(result, hashInt(minimumWarDuration));
    result = withHash(result, hashInt(baseTurnsUntilRevolt));
    result = withHash(result, hashInt(cityStateElectionTurns));

    result = withHash(result, hashInt(maxGoldTradeOffer));

    result = withHash(result, hashInt(tributeGlobalModifier));
    result = withHash(result, hashInt(tributeLocalModifier));

    result = withHash(result, hashInt(maxSpyRank));
    result = withHash(result, hashInt(spyRankSkillPercentBonus));
    result = withHash(result, hashInt(spyRankStealPercentBonus));
    result = withHash(result, hashFloat(spyTechStealCostModifier));

    result = withHash(result, hashInt(scoreFromPopulation));
    result = withHash(result, hashInt(scoreFromWonders));

    result = withHash(result, hashInt(maxImprovementTechErasForward));
    return static_cast<int>(result);
}

std::string ModConstants::toString() const {
    std::string out = "{";
    auto appendInt = [&](const char* name, int val, int def) {
        if (val != def) {
            out += name;
            out += ':';
            out += std::to_string(val);
            out += ',';
        }
    };
    auto appendFloat = [&](const char* name, float val, float def) {
        if (val != def) {
            out += name;
            out += ':';
            out += formatFloat(val);
            out += ',';
        }
    };
    auto appendDouble = [&](const char* name, double val, double def) {
        if (val != def) {
            out += name;
            out += ':';
            out += formatDouble(val);
            out += ',';
        }
    };

    appendInt("maxXPfromBarbarians", maxXPfromBarbarians, defaults.maxXPfromBarbarians);

    appendDouble("cityStrengthBase", cityStrengthBase, defaults.cityStrengthBase);
    appendDouble("cityStrengthPerPop", cityStrengthPerPop, defaults.cityStrengthPerPop);
    appendDouble("cityStrengthFromTechsMultiplier", cityStrengthFromTechsMultiplier,
                 defaults.cityStrengthFromTechsMultiplier);
    appendDouble("cityStrengthFromTechsExponent", cityStrengthFromTechsExponent,
                 defaults.cityStrengthFromTechsExponent);
    appendDouble("cityStrengthFromTechsFullMultiplier", cityStrengthFromTechsFullMultiplier,
                 defaults.cityStrengthFromTechsFullMultiplier);
    appendDouble("cityStrengthFromGarrison", cityStrengthFromGarrison,
                 defaults.cityStrengthFromGarrison);

    appendDouble("unitSupplyPerPopulation", unitSupplyPerPopulation,
                 defaults.unitSupplyPerPopulation);

    appendInt("minimalCityDistance", minimalCityDistance, defaults.minimalCityDistance);
    appendInt("minimalCityDistanceOnDifferentContinents", minimalCityDistanceOnDifferentContinents,
              defaults.minimalCityDistanceOnDifferentContinents);

    appendInt("baseCityBombardRange", baseCityBombardRange, defaults.baseCityBombardRange);
    appendInt("cityWorkRange", cityWorkRange, defaults.cityWorkRange);
    appendInt("cityExpandRange", cityExpandRange, defaults.cityExpandRange);

    appendInt("cityAirUnitCapacity", cityAirUnitCapacity, defaults.cityAirUnitCapacity);

    appendFloat("goldGiftMultiplier", goldGiftMultiplier, defaults.goldGiftMultiplier);
    appendFloat("goldGiftTradeMultiplier", goldGiftTradeMultiplier, defaults.goldGiftTradeMultiplier);
    appendFloat("goldGiftDegradationMultiplier", goldGiftDegradationMultiplier,
                defaults.goldGiftDegradationMultiplier);

    if (unitUpgradeCost != defaults.unitUpgradeCost) {
        out += "unitUpgradeCost:";
        out += unitUpgradeCost.toString();
        out += ',';
    }

    appendFloat("naturalWonderCountMultiplier", naturalWonderCountMultiplier,
                defaults.naturalWonderCountMultiplier);
    appendFloat("naturalWonderCountAddedConstant", naturalWonderCountAddedConstant,
                defaults.naturalWonderCountAddedConstant);

    appendFloat("ancientRuinCountMultiplier", ancientRuinCountMultiplier,
                defaults.ancientRuinCountMultiplier);
    appendInt("maxLakeSize", maxLakeSize, defaults.maxLakeSize);
    appendFloat("riverCountMultiplier", riverCountMultiplier, defaults.riverCountMultiplier);
    appendInt("minRiverLength", minRiverLength, defaults.minRiverLength);
    appendInt("maxRiverLength", maxRiverLength, defaults.maxRiverLength);

    appendInt("religionLimitBase", religionLimitBase, defaults.religionLimitBase);
    appendFloat("religionLimitMultiplier", religionLimitMultiplier, defaults.religionLimitMultiplier);

    appendInt("pantheonBase", pantheonBase, defaults.pantheonBase);
    appendInt("pantheonGrowth", pantheonGrowth, defaults.pantheonGrowth);

    appendInt("workboatAutomationSearchMaxTiles", workboatAutomationSearchMaxTiles,
              defaults.workboatAutomationSearchMaxTiles);
    appendFloat("minimumCityLocationTileValue", minimumCityLocationTileValue,
                defaults.minimumCityLocationTileValue);

    appendInt("minimumWarDuration", minimumWarDuration, defaults.minimumWarDuration);
    appendInt("baseTurnsUntilRevolt", baseTurnsUntilRevolt, defaults.baseTurnsUntilRevolt);
    appendInt("cityStateElectionTurns", cityStateElectionTurns, defaults.cityStateElectionTurns);

    appendInt("maxGoldTradeOffer", maxGoldTradeOffer, defaults.maxGoldTradeOffer);

    appendInt("tributeGlobalModifier", tributeGlobalModifier, defaults.tributeGlobalModifier);
    appendInt("tributeLocalModifier", tributeLocalModifier, defaults.tributeLocalModifier);

    appendInt("maxSpyRank", maxSpyRank, defaults.maxSpyRank);
    appendInt("spyRankSkillPercentBonus", spyRankSkillPercentBonus, defaults.spyRankSkillPercentBonus);
    appendInt("spyRankStealPercentBonus", spyRankStealPercentBonus, defaults.spyRankStealPercentBonus);
    appendFloat("spyTechStealCostModifier", spyTechStealCostModifier,
                defaults.spyTechStealCostModifier);

    appendInt("scoreFromPopulation", scoreFromPopulation, defaults.scoreFromPopulation);
    appendInt("scoreFromWonders", scoreFromWonders, defaults.scoreFromWonders);

    appendInt("maxImprovementTechErasForward", maxImprovementTechErasForward,
              defaults.maxImprovementTechErasForward);

    if (out.size() == 1) {
        return "defaults";
    }
    out.back() = '}';
    return out;
}

nlohmann::json ModConstants::toJson(bool includeDefaults) const {
    nlohmann::json obj = nlohmann::json::object();
    auto putField = [&](const char* name, const auto& val, const auto& def) {
        if (includeDefaults || val != def) {
            obj[name] = val;
        }
    };

    putField("maxXPfromBarbarians", maxXPfromBarbarians, defaults.maxXPfromBarbarians);

    putField("cityStrengthBase", cityStrengthBase, defaults.cityStrengthBase);
    putField("cityStrengthPerPop", cityStrengthPerPop, defaults.cityStrengthPerPop);
    putField("cityStrengthFromTechsMultiplier", cityStrengthFromTechsMultiplier,
             defaults.cityStrengthFromTechsMultiplier);
    putField("cityStrengthFromTechsExponent", cityStrengthFromTechsExponent,
             defaults.cityStrengthFromTechsExponent);
    putField("cityStrengthFromTechsFullMultiplier", cityStrengthFromTechsFullMultiplier,
             defaults.cityStrengthFromTechsFullMultiplier);
    putField("cityStrengthFromGarrison", cityStrengthFromGarrison,
             defaults.cityStrengthFromGarrison);

    putField("unitSupplyPerPopulation", unitSupplyPerPopulation, defaults.unitSupplyPerPopulation);

    putField("minimalCityDistance", minimalCityDistance, defaults.minimalCityDistance);
    putField("minimalCityDistanceOnDifferentContinents", minimalCityDistanceOnDifferentContinents,
             defaults.minimalCityDistanceOnDifferentContinents);

    putField("baseCityBombardRange", baseCityBombardRange, defaults.baseCityBombardRange);
    putField("cityWorkRange", cityWorkRange, defaults.cityWorkRange);
    putField("cityExpandRange", cityExpandRange, defaults.cityExpandRange);

    putField("cityAirUnitCapacity", cityAirUnitCapacity, defaults.cityAirUnitCapacity);

    putField("goldGiftMultiplier", goldGiftMultiplier, defaults.goldGiftMultiplier);
    putField("goldGiftTradeMultiplier", goldGiftTradeMultiplier, defaults.goldGiftTradeMultiplier);
    putField("goldGiftDegradationMultiplier", goldGiftDegradationMultiplier,
             defaults.goldGiftDegradationMultiplier);

    if (includeDefaults || unitUpgradeCost != defaults.unitUpgradeCost) {
        obj["unitUpgradeCost"] = unitUpgradeCost.toJson();
    }

    putField("naturalWonderCountMultiplier", naturalWonderCountMultiplier,
             defaults.naturalWonderCountMultiplier);
    putField("naturalWonderCountAddedConstant", naturalWonderCountAddedConstant,
             defaults.naturalWonderCountAddedConstant);

    putField("ancientRuinCountMultiplier", ancientRuinCountMultiplier,
             defaults.ancientRuinCountMultiplier);
    putField("maxLakeSize", maxLakeSize, defaults.maxLakeSize);
    putField("riverCountMultiplier", riverCountMultiplier, defaults.riverCountMultiplier);
    putField("minRiverLength", minRiverLength, defaults.minRiverLength);
    putField("maxRiverLength", maxRiverLength, defaults.maxRiverLength);

    putField("religionLimitBase", religionLimitBase, defaults.religionLimitBase);
    putField("religionLimitMultiplier", religionLimitMultiplier, defaults.religionLimitMultiplier);

    putField("pantheonBase", pantheonBase, defaults.pantheonBase);
    putField("pantheonGrowth", pantheonGrowth, defaults.pantheonGrowth);

    putField("workboatAutomationSearchMaxTiles", workboatAutomationSearchMaxTiles,
             defaults.workboatAutomationSearchMaxTiles);
    putField("minimumCityLocationTileValue", minimumCityLocationTileValue,
             defaults.minimumCityLocationTileValue);

    putField("minimumWarDuration", minimumWarDuration, defaults.minimumWarDuration);
    putField("baseTurnsUntilRevolt", baseTurnsUntilRevolt, defaults.baseTurnsUntilRevolt);
    putField("cityStateElectionTurns", cityStateElectionTurns, defaults.cityStateElectionTurns);

    putField("maxGoldTradeOffer", maxGoldTradeOffer, defaults.maxGoldTradeOffer);

    putField("tributeGlobalModifier", tributeGlobalModifier, defaults.tributeGlobalModifier);
    putField("tributeLocalModifier", tributeLocalModifier, defaults.tributeLocalModifier);

    putField("maxSpyRank", maxSpyRank, defaults.maxSpyRank);
    putField("spyRankSkillPercentBonus", spyRankSkillPercentBonus, defaults.spyRankSkillPercentBonus);
    putField("spyRankStealPercentBonus", spyRankStealPercentBonus, defaults.spyRankStealPercentBonus);
    putField("spyTechStealCostModifier", spyTechStealCostModifier,
             defaults.spyTechStealCostModifier);

    putField("scoreFromPopulation", scoreFromPopulation, defaults.scoreFromPopulation);
    putField("scoreFromWonders", scoreFromWonders, defaults.scoreFromWonders);

    putField("maxImprovementTechErasForward", maxImprovementTechErasForward,
             defaults.maxImprovementTechErasForward);

    return obj;
}

ModConstants ModConstants::fromJson(const nlohmann::json& j) {
    ModConstants result{};
    if (!j.is_object()) return result;

    readIntField(j, "maxXPfromBarbarians", result.maxXPfromBarbarians);

    readDoubleField(j, "cityStrengthBase", result.cityStrengthBase);
    readDoubleField(j, "cityStrengthPerPop", result.cityStrengthPerPop);
    readDoubleField(j, "cityStrengthFromTechsMultiplier", result.cityStrengthFromTechsMultiplier);
    readDoubleField(j, "cityStrengthFromTechsExponent", result.cityStrengthFromTechsExponent);
    readDoubleField(j, "cityStrengthFromTechsFullMultiplier",
                    result.cityStrengthFromTechsFullMultiplier);
    readDoubleField(j, "cityStrengthFromGarrison", result.cityStrengthFromGarrison);

    readDoubleField(j, "unitSupplyPerPopulation", result.unitSupplyPerPopulation);

    readIntField(j, "minimalCityDistance", result.minimalCityDistance);
    readIntField(j, "minimalCityDistanceOnDifferentContinents",
                 result.minimalCityDistanceOnDifferentContinents);

    readIntField(j, "baseCityBombardRange", result.baseCityBombardRange);
    readIntField(j, "cityWorkRange", result.cityWorkRange);
    readIntField(j, "cityExpandRange", result.cityExpandRange);

    readIntField(j, "cityAirUnitCapacity", result.cityAirUnitCapacity);

    readFloatField(j, "goldGiftMultiplier", result.goldGiftMultiplier);
    readFloatField(j, "goldGiftTradeMultiplier", result.goldGiftTradeMultiplier);
    readFloatField(j, "goldGiftDegradationMultiplier", result.goldGiftDegradationMultiplier);

    auto upgradeIt = j.find("unitUpgradeCost");
    if (upgradeIt != j.end() && upgradeIt->is_object()) {
        result.unitUpgradeCost = UnitUpgradeCost::fromJson(*upgradeIt);
    }

    readFloatField(j, "naturalWonderCountMultiplier", result.naturalWonderCountMultiplier);
    readFloatField(j, "naturalWonderCountAddedConstant", result.naturalWonderCountAddedConstant);

    readFloatField(j, "ancientRuinCountMultiplier", result.ancientRuinCountMultiplier);
    readIntField(j, "maxLakeSize", result.maxLakeSize);
    readFloatField(j, "riverCountMultiplier", result.riverCountMultiplier);
    readIntField(j, "minRiverLength", result.minRiverLength);
    readIntField(j, "maxRiverLength", result.maxRiverLength);

    readIntField(j, "religionLimitBase", result.religionLimitBase);
    readFloatField(j, "religionLimitMultiplier", result.religionLimitMultiplier);

    readIntField(j, "pantheonBase", result.pantheonBase);
    readIntField(j, "pantheonGrowth", result.pantheonGrowth);

    readIntField(j, "workboatAutomationSearchMaxTiles", result.workboatAutomationSearchMaxTiles);
    readFloatField(j, "minimumCityLocationTileValue", result.minimumCityLocationTileValue);

    readIntField(j, "minimumWarDuration", result.minimumWarDuration);
    readIntField(j, "baseTurnsUntilRevolt", result.baseTurnsUntilRevolt);
    readIntField(j, "cityStateElectionTurns", result.cityStateElectionTurns);

    readIntField(j, "maxGoldTradeOffer", result.maxGoldTradeOffer);

    readIntField(j, "tributeGlobalModifier", result.tributeGlobalModifier);
    readIntField(j, "tributeLocalModifier", result.tributeLocalModifier);

    readIntField(j, "maxSpyRank", result.maxSpyRank);
    readIntField(j, "spyRankSkillPercentBonus", result.spyRankSkillPercentBonus);
    readIntField(j, "spyRankStealPercentBonus", result.spyRankStealPercentBonus);
    readFloatField(j, "spyTechStealCostModifier", result.spyTechStealCostModifier);

    readIntField(j, "scoreFromPopulation", result.scoreFromPopulation);
    readIntField(j, "scoreFromWonders", result.scoreFromWonders);

    readIntField(j, "maxImprovementTechErasForward", result.maxImprovementTechErasForward);

    return result;
}

void to_json(nlohmann::json& j, const ModConstants::UnitUpgradeCost& cost) {
    j = cost.toJson();
}

void from_json(const nlohmann::json& j, ModConstants::UnitUpgradeCost& cost) {
    cost = ModConstants::UnitUpgradeCost::fromJson(j);
}

void to_json(nlohmann::json& j, const ModConstants& constants) {
    j = constants.toJson();
}

void from_json(const nlohmann::json& j, ModConstants& constants) {
    constants = ModConstants::fromJson(j);
}

} // namespace unciv::models
