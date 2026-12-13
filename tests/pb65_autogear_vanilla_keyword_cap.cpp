/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "AutoGearVanillaKeywordCap.h"
#include <array>
#include <iostream>

using namespace PlayerbotsAutoGearSelection;

int main()
{
    unsigned checks = 0;
    unsigned failures = 0;
    auto const check = [&](CommandForm form, VanillaKeywordCapFacts const& facts, std::uint32_t limit,
                           std::uint32_t expected)
    {
        ++checks;
        auto const result = ResolveCommandEligibility(form, BuildVanillaKeywordCapInput(form, facts, limit));
        if (result.preserve != (expected == 0) || result.cap != expected)
        {
            ++failures;
            std::cerr << "case " << checks << ": expected " << expected << ", got " << result.cap << '\n';
        }
    };

    constexpr std::array<std::uint32_t, 8> caps{66, 78, 78, 83, 83, 83, 88, 92};
    constexpr std::array normal{CommandForm::Plain, CommandForm::Reset, CommandForm::Quality};
    constexpr std::array forms{CommandForm::Plain, CommandForm::Reset, CommandForm::Quality, CommandForm::Match,
                               CommandForm::Bis, CommandForm::Numeric, CommandForm::BisNumeric};
    for (std::uint8_t stage = 0; stage < caps.size(); ++stage)
    {
        VanillaKeywordCapFacts facts{true, 60, stage, stage, 25, 40, 35};
        for (auto form : normal)
        {
            check(form, facts, 0, stage == 0 ? caps[stage] : 40);
            check(form, facts, 30, 30);
        }
        check(CommandForm::Bis, facts, 0, caps[stage]);
        check(CommandForm::Bis, facts, 50, 50);
        check(CommandForm::Match, facts, 0, 35);
        check(CommandForm::Match, facts, 20, 20);
        check(CommandForm::Numeric, facts, 0, 0);
        check(CommandForm::BisNumeric, facts, 0, 0);

        facts.commanderLevel = 59;
        for (auto form : normal)
            check(form, facts, 0, 25);
        check(CommandForm::Bis, facts, 0, 25);
        check(CommandForm::Match, facts, 0, 35);
        facts.levelingAverage = 0;
        for (auto form : normal)
            check(form, facts, 0, 0);
        check(CommandForm::Bis, facts, 0, 0);
        check(CommandForm::Match, facts, 0, 35);

        facts.commanderLevel = 60;
        facts.occupiedSlotAverage = 0;
        facts.matchAverage = 0;
        for (auto form : normal)
            check(form, facts, 0, stage == 0 ? caps[stage] : 0);
        check(CommandForm::Bis, facts, 0, caps[stage]);
        check(CommandForm::Match, facts, 0, 0);
    }

    for (auto form : forms)
    {
        check(form, {false, 60, 0, 0, 25, 40, 35}, 0, 0);
        check(form, {true, 0, 0, 0, 25, 40, 35}, 0, 0);
        check(form, {true, 61, 0, 0, 25, 40, 35}, 0, 0);
        check(form, {true, 60, 8, 7, 25, 40, 35}, 0, 0);
        check(form, {true, 60, 11, 11, 25, 40, 35}, 0, 0);
        check(form, {true, 60, 19, 19, 25, 40, 35}, 0, 0);
        check(form, {true, 60, 0, 1, 25, 40, 35}, 0, 0);
    }
    check(static_cast<CommandForm>(255), {true, 60, 1, 1, 25, 40, 35}, 0, 0);
    // A separate match sample may be higher than the commander average, but never the stage ceiling.
    check(CommandForm::Match, {true, 60, 2, 2, 25, 40, 100}, 0, 78);
    check(CommandForm::Match, {true, 60, 2, 2, 25, 40, 100}, 70, 70);
    check(CommandForm::Plain, {true, 60, 7, 7, 25, 100, 35}, 0, 92);

    std::cout << checks - failures << '/' << checks << " keyword cap checks passed\n";
    return failures ? 1 : 0;
}
