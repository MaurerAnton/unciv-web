#include "TestGame.hpp"

#include <iostream>
#include <string>
#include <vector>

#include "unciv/logic/MultiFilter.hpp"
#include "unciv/models/metadata/BaseRuleset.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/models/ruleset/unique/Countables.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/TemporaryUnique.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unique/expressions/Expressions.hpp"
#include "unciv/models/ruleset/validation/RulesetErrorList.hpp"
#include "unciv/models/ruleset/validation/RulesetValidator.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"

namespace unciv::tests {

void runRulesetAndUniqueTests() {
    ensureTestEnvironment();

    auto& cache = models::ruleset::RulesetCache::instance();
    const std::string& vanillaName =
        models::metadata::fullName(models::metadata::BaseRuleset::Civ_V_Vanilla);
    const std::string& gnkName =
        models::metadata::fullName(models::metadata::BaseRuleset::Civ_V_GnK);

    std::cout << "  [Rulesets 1/7] Loading real Civ V Vanilla & Gods & Kings rulesets..."
              << std::endl;
    const auto* vanilla = cache.get(vanillaName);
    const auto* gnk = cache.get(gnkName);
    UNCIV_TEST_ASSERT(vanilla != nullptr);
    UNCIV_TEST_ASSERT(gnk != nullptr);

    // Verify rich upstream ruleset object counts (mirroring upstream BasicTests)
    UNCIV_TEST_ASSERT(vanilla->buildings.size() >= 80);
    UNCIV_TEST_ASSERT(vanilla->units.size() >= 70);
    UNCIV_TEST_ASSERT(vanilla->technologies.size() >= 70);
    UNCIV_TEST_ASSERT(vanilla->terrains.size() >= 15);
    UNCIV_TEST_ASSERT(vanilla->tileResources.size() >= 25);
    UNCIV_TEST_ASSERT(vanilla->tileImprovements.size() >= 20);
    UNCIV_TEST_ASSERT(vanilla->nations.size() >= 25);
    UNCIV_TEST_ASSERT(vanilla->policyBranches.size() >= 9);
    UNCIV_TEST_ASSERT(vanilla->difficulties.size() >= 8);
    UNCIV_TEST_ASSERT(vanilla->eras.size() >= 7);
    UNCIV_TEST_ASSERT(vanilla->speeds.size() >= 4);
    UNCIV_TEST_ASSERT(vanilla->victories.size() >= 4);
    UNCIV_TEST_ASSERT(vanilla->unitPromotions.size() >= 50);

    UNCIV_TEST_ASSERT(gnk->buildings.size() >= vanilla->buildings.size());
    UNCIV_TEST_ASSERT(gnk->units.size() >= vanilla->units.size());
    UNCIV_TEST_ASSERT(gnk->beliefs.size() >= 40);
    UNCIV_TEST_ASSERT(gnk->religions.size() >= 10);

    std::cout << "  [Rulesets 2/7] Validating Vanilla & G&K rulesets with RulesetValidator..."
              << std::endl;
    {
        auto vanillaValidator = models::ruleset::validation::RulesetValidator::create(*vanilla);
        auto vanillaErrors = vanillaValidator->getErrorList();
        if (vanillaErrors.isError()) {
            std::cerr << "Vanilla validation errors:\n" << vanillaErrors.getErrorText() << std::endl;
        }
        UNCIV_TEST_ASSERT(!vanillaErrors.isError());

        auto gnkValidator = models::ruleset::validation::RulesetValidator::create(*gnk);
        auto gnkErrors = gnkValidator->getErrorList();
        if (gnkErrors.isError()) {
            std::cerr << "G&K validation errors:\n" << gnkErrors.getErrorText() << std::endl;
        }
        UNCIV_TEST_ASSERT(!gnkErrors.isError());
    }

    std::cout << "  [Rulesets 3/7] Complex ruleset merging (RulesetCache::getComplexRuleset)..."
              << std::endl;
    {
        models::metadata::GameParameters params;
        params.baseRuleset = gnkName;
        auto merged = cache.getComplexRuleset(params);
        UNCIV_TEST_ASSERT(merged.units.size() == gnk->units.size());
        UNCIV_TEST_ASSERT(merged.buildings.size() == gnk->buildings.size());
        UNCIV_TEST_ASSERT(merged.technologies.size() == gnk->technologies.size());
    }

    std::cout << "  [Rulesets 4/7] Expressions parser & evaluator (upstream ExpressionTests)..."
              << std::endl;
    {
        models::ruleset::unique::expressions::Expressions expr;
        UNCIV_TEST_ASSERT(expr.eval("1 + 2 * 3") == 7);
        UNCIV_TEST_ASSERT(expr.eval("(1 + 2) * 3") == 9);
        UNCIV_TEST_ASSERT(expr.eval("20 / 4 - 2") == 3);
        UNCIV_TEST_ASSERT(expr.eval("-5 + 12") == 7);
        UNCIV_TEST_ASSERT(expr.eval("2 ^ 5") == 32);
        UNCIV_TEST_ASSERT(expr.eval("max(3, 8) + min(4, 2)") == 10);
        UNCIV_TEST_ASSERT(!expr.eval("1 + * 2").has_value());
    }

    std::cout << "  [Rulesets 5/7] Countables & Expressions against live TestGame state..."
              << std::endl;
    {
        TestGame tg;
        tg.makeHexagonalMap(3);
        auto& civ = tg.addCiv({}, /*isPlayer=*/true);
        auto& city = tg.addCity(civ, tg.getTile(0, 0), /*initialPopulation=*/true);
        tg.addUnit("Warrior", civ, tg.getTile(1, 0));
        tg.addUnit("Archer", civ, tg.getTile(0, 1));
        tg.addBuilding("Monument", city);
        civ.gold = 250;
        tg.gameInfo.turns = 12;

        models::ruleset::unique::GameContext::Params ctxParams;
        ctxParams.civInfo = &civ;
        ctxParams.city = &city;
        models::ruleset::unique::GameContext ctx(ctxParams);
        UNCIV_TEST_ASSERT(models::ruleset::unique::CountablesUtil::getCountableAmount("Cities", ctx) == 1);
        UNCIV_TEST_ASSERT(models::ruleset::unique::CountablesUtil::getCountableAmount("Units", ctx) == 2);
        UNCIV_TEST_ASSERT(models::ruleset::unique::CountablesUtil::getCountableAmount("Gold", ctx) == 250);
        UNCIV_TEST_ASSERT(models::ruleset::unique::CountablesUtil::getCountableAmount("turns", ctx) == 12);
        UNCIV_TEST_ASSERT(
            models::ruleset::unique::CountablesUtil::getCountableAmount("[Warrior] Units", ctx) == 1);
        UNCIV_TEST_ASSERT(
            models::ruleset::unique::CountablesUtil::getCountableAmount("[Monument] Buildings", ctx) == 1);

        models::ruleset::unique::expressions::Expressions expr;
        UNCIV_TEST_ASSERT(expr.eval("[Cities] * 10 + [Units]", ctx) == 12);
        UNCIV_TEST_ASSERT(expr.eval("[Gold] / 50 + [turns]", ctx) == 17);
    }

    std::cout << "  [Rulesets 6/7] Uniques, TemporaryUnique hooks & UniqueTriggerActivation..."
              << std::endl;
    {
        TestGame tg;
        tg.makeHexagonalMap(3);
        auto& civ = tg.addCiv({}, /*isPlayer=*/true);
        auto& city = tg.addCity(civ, tg.getTile(0, 0), /*initialPopulation=*/true);
        const int goldBefore = civ.gold;

        models::ruleset::unique::Unique gainGold("Gain [100] [Gold]");
        UNCIV_TEST_ASSERT(gainGold.type == models::ruleset::unique::UniqueType::OneTimeGainStat);
        const bool triggered = models::ruleset::unique::UniqueTriggerActivation::triggerUnique(
            gainGold, civ, &city);
        UNCIV_TEST_ASSERT(triggered);
        UNCIV_TEST_ASSERT(civ.gold == goldBefore + 100);

        models::ruleset::unique::Unique freeUnit("Free [Warrior] appears");
        UNCIV_TEST_ASSERT(freeUnit.type == models::ruleset::unique::UniqueType::OneTimeFreeUnit);
        const std::size_t unitsBefore = civ.units.getCivUnitsSize();
        const bool unitTriggered = models::ruleset::unique::UniqueTriggerActivation::triggerUnique(
            freeUnit, civ, &city);
        UNCIV_TEST_ASSERT(unitTriggered);
        UNCIV_TEST_ASSERT(civ.units.getCivUnitsSize() == unitsBefore + 1);

        // Timed unique lazy uniqueObject() hook and countdown expiration
        models::ruleset::unique::Unique timedSource(
            "[+20]% [Production] <for [5] turns>");
        models::ruleset::unique::TemporaryUnique temp(timedSource, 5);
        UNCIV_TEST_ASSERT(temp.turnsLeft == 5);
        UNCIV_TEST_ASSERT(temp.uniqueObject().type == models::ruleset::unique::UniqueType::StatPercentBonus);

        std::vector<models::ruleset::unique::TemporaryUnique> tempList = {temp};
        for (int i = 0; i < 4; ++i) {
            models::ruleset::unique::endTurn(tempList);
            UNCIV_TEST_ASSERT(tempList.size() == 1);
        }
        models::ruleset::unique::endTurn(tempList);
        UNCIV_TEST_ASSERT(tempList.empty());
    }

    std::cout << "  [Rulesets 7/7] MultiFilter & TranslationExtensions..." << std::endl;
    {
        auto matcher = [](std::string_view tag) {
            return tag == "Land" || tag == "Melee" || tag == "Ancient";
        };
        UNCIV_TEST_ASSERT(logic::MultiFilter::multiFilter("{Land} {Melee}", matcher));
        UNCIV_TEST_ASSERT(!logic::MultiFilter::multiFilter("{Land} {Water}", matcher));
        UNCIV_TEST_ASSERT(logic::MultiFilter::multiFilter("{Land} {non-[Water]}", matcher));
        UNCIV_TEST_ASSERT(!logic::MultiFilter::multiFilter("non-[Melee]", matcher));

        const std::string filled =
            models::translations::fillPlaceholders("Build [Monument] in [Rome]", {"Granary", "Athens"});
        UNCIV_TEST_ASSERT(filled == "Build [Granary] in [Athens]");

        const auto params =
            models::translations::getPlaceholderParameters("Gain [100] [Gold] from [Barbarians]");
        UNCIV_TEST_ASSERT(params.size() == 3);
        UNCIV_TEST_ASSERT(params[0] == "100" && params[1] == "Gold" && params[2] == "Barbarians");
    }

    std::cout << "  [PASS] All 7 Rulesets, Validation, Expressions, Countables & Uniques tests passed!"
              << std::endl;
}

} // namespace unciv::tests
