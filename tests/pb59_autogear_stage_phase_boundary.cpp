/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

// Standalone phase-boundary regression. No command dispatch, game data or inventory changes.
// Owner decision 18 Nov 2026 13:06 UK: stages 0-7 level below 60, TBC 8-12 below 70,
// Wrath 13-18 below 80; stage 11 and unsupported stages are Unknown. The 22 phase cases
// below are the ones in tests/pb59_autogear_cp31_stage_leveling.cpp on PB #93, without
// its route dependency.
#include <cstdint>
#include <iostream>
#include <limits>
#include <string>

#include "AutoGearCommandEligibility.h"

using namespace PlayerbotsAutoGearSelection;

namespace
{
int g_checks = 0;

bool Check(bool condition, std::string const& text)
{
    ++g_checks;
    if (!condition)
    {
        std::cerr << "FAIL " << text << "\n";
        return false;
    }
    return true;
}

// Independent restatement of the owner decision, used for the sweep.
SenderPhase Expected(bool levelKnown, std::uint32_t level, bool stageKnown, std::uint32_t stage)
{
    if (!levelKnown || level == 0 || !stageKnown || stage == 11 || stage > 18)
        return SenderPhase::Unknown;
    std::uint32_t const maxLevel = stage <= 7 ? 60 : stage <= 12 ? 70 : 80;
    return level < maxLevel ? SenderPhase::Leveling : SenderPhase::MaxLevel;
}

char const* Name(SenderPhase phase)
{
    return phase == SenderPhase::Leveling ? "Leveling" : phase == SenderPhase::MaxLevel ? "MaxLevel" : "Unknown";
}

struct Case
{
    std::uint8_t stage;
    std::uint32_t level;
    SenderPhase phase;
};

constexpr std::uint32_t kApprovedVanilla[8] = {66, 78, 78, 83, 83, 83, 88, 92};

CapInput Vanilla(std::uint8_t stage, CapMode mode)
{
    CapInput in;
    in.playerContext = true;
    in.progressionContext = true;
    in.mode = mode;
    in.rawStage = stage;
    in.effectiveStage = stage;
    in.policy = ApprovedCapPolicy();
    return in;
}
}  // namespace

static_assert(StageMaxLevel(0) == 60 && StageMaxLevel(7) == 60);
static_assert(StageMaxLevel(8) == 70 && StageMaxLevel(10) == 70 && StageMaxLevel(12) == 70);
static_assert(StageMaxLevel(11) == 0);
static_assert(StageMaxLevel(13) == 80 && StageMaxLevel(18) == 80);
static_assert(StageMaxLevel(19) == 0 && StageMaxLevel(255) == 0);
static_assert(SenderPhaseForStage(true, 59, true, 0) == SenderPhase::Leveling);
static_assert(SenderPhaseForStage(true, 60, true, 0) == SenderPhase::MaxLevel);
static_assert(SenderPhaseForStage(true, 59, true, 7) == SenderPhase::Leveling);
static_assert(SenderPhaseForStage(true, 60, true, 7) == SenderPhase::MaxLevel);

int main()
{
    bool ok = true;

    // PB #93 phase cases, unchanged.
    Case const cases[] = {
        {0, 59, SenderPhase::Leveling},  {0, 60, SenderPhase::MaxLevel},  {7, 59, SenderPhase::Leveling},
        {7, 60, SenderPhase::MaxLevel},  {7, 70, SenderPhase::MaxLevel},  {8, 59, SenderPhase::Leveling},
        {8, 60, SenderPhase::Leveling},  {8, 65, SenderPhase::Leveling},  {8, 69, SenderPhase::Leveling},
        {8, 70, SenderPhase::MaxLevel},  {12, 69, SenderPhase::Leveling}, {12, 70, SenderPhase::MaxLevel},
        {13, 69, SenderPhase::Leveling}, {13, 70, SenderPhase::Leveling}, {13, 79, SenderPhase::Leveling},
        {13, 80, SenderPhase::MaxLevel}, {18, 79, SenderPhase::Leveling}, {18, 80, SenderPhase::MaxLevel},
        {11, 70, SenderPhase::Unknown},  {11, 65, SenderPhase::Unknown},  {19, 80, SenderPhase::Unknown},
        {8, 0, SenderPhase::Unknown}};
    for (Case const& c : cases)
    {
        std::string const tag = "stage " + std::to_string(c.stage) + " level " + std::to_string(c.level);
        ok = Check(SenderPhaseForStage(true, c.level, true, c.stage) == c.phase, tag + " phase") && ok;
    }
    ok = Check(SenderPhaseForStage(false, 70, true, 8) == SenderPhase::Unknown, "unknown level is Unknown") && ok;
    ok = Check(SenderPhaseForStage(true, 70, false, 8) == SenderPhase::Unknown, "unknown stage is Unknown") && ok;

    // Every Vanilla stage changes phase exactly between levels 59 and 60. Level 61 and
    // above stay MaxLevel; level 1 is Leveling; level 0 is Unknown.
    for (std::uint8_t stage = 0; stage <= 7; ++stage)
    {
        std::string const tag = "vanilla stage " + std::to_string(stage);
        ok = Check(SenderPhaseForStage(true, 0, true, stage) == SenderPhase::Unknown, tag + " level 0") && ok;
        ok = Check(SenderPhaseForStage(true, 1, true, stage) == SenderPhase::Leveling, tag + " level 1") && ok;
        ok = Check(SenderPhaseForStage(true, 58, true, stage) == SenderPhase::Leveling, tag + " level 58") && ok;
        ok = Check(SenderPhaseForStage(true, 59, true, stage) == SenderPhase::Leveling, tag + " level 59") && ok;
        ok = Check(SenderPhaseForStage(true, 60, true, stage) == SenderPhase::MaxLevel, tag + " level 60") && ok;
        ok = Check(SenderPhaseForStage(true, 61, true, stage) == SenderPhase::MaxLevel, tag + " level 61") && ok;
        ok = Check(SenderPhaseForStage(false, 59, true, stage) == SenderPhase::Unknown, tag + " no level") && ok;
        ok = Check(SenderPhaseForStage(true, 59, false, stage) == SenderPhase::Unknown, tag + " no stage") && ok;
    }

    // Sweep against the restated decision: every stage byte class, levels 0-100 and the
    // extremes, with each known flag.
    std::uint32_t const extraLevels[] = {255, 256, std::numeric_limits<std::uint32_t>::max()};
    for (std::uint32_t stage = 0; stage <= 255; ++stage)
    {
        for (std::uint32_t level = 0; level <= 100 + 3; ++level)
        {
            std::uint32_t const lv = level <= 100 ? level : extraLevels[level - 101];
            for (bool levelKnown : {false, true})
                for (bool stageKnown : {false, true})
                {
                    SenderPhase const got =
                        SenderPhaseForStage(levelKnown, lv, stageKnown, static_cast<std::uint8_t>(stage));
                    SenderPhase const want = Expected(levelKnown, lv, stageKnown, stage);
                    ++g_checks;
                    if (got != want)
                    {
                        ok = false;
                        std::cerr << "FAIL sweep stage=" << stage << " level=" << lv << " levelKnown=" << levelKnown
                                  << " stageKnown=" << stageKnown << " got=" << Name(got) << " want=" << Name(want)
                                  << "\n";
                    }
                }
        }
    }

    // The 59/60 switch carried into the cap. At 59 every non-match form is Leveling and
    // takes the lower of the stage cap and the sender average; without an average it
    // preserves. At 60 every non-match form is Endgame and takes the stage cap. On the
    // caller-flagged first stage after leveling, plain keeps the average and BiS uses
    // the stage cap. Match always needs its own sample.
    CommandForm const forms[] = {CommandForm::Plain,   CommandForm::Reset, CommandForm::Match,     CommandForm::Quality,
                                 CommandForm::Numeric, CommandForm::Bis,   CommandForm::BisNumeric};
    for (std::uint8_t stage = 0; stage <= 7; ++stage)
    {
        std::uint32_t const stageCap = kApprovedVanilla[stage];
        for (std::uint32_t level : {59u, 60u})
        {
            bool const leveling = SenderPhaseForStage(true, level, true, stage) == SenderPhase::Leveling;
            for (CommandForm form : forms)
                for (bool first : {false, true})
                {
                    std::string const tag = "stage " + std::to_string(stage) + " level " + std::to_string(level) +
                                            " form " + std::to_string(static_cast<int>(form)) + (first ? " first" : "");
                    CapMode const mode = ModeForForm(form, leveling, first);
                    bool const bis = form == CommandForm::Bis || form == CommandForm::BisNumeric;
                    CapMode const want = form == CommandForm::Match ? CapMode::Match
                                         : leveling                 ? CapMode::Leveling
                                         : first                    ? (bis ? CapMode::Endgame : CapMode::Leveling)
                                                                    : CapMode::Endgame;
                    ok = Check(mode == want, tag + " mode") && ok;

                    CapInput withAverage = Vanilla(stage, mode);
                    withAverage.senderSampleKnown = true;
                    withAverage.senderAverage = 50;
                    withAverage.matchSampleKnown = true;
                    withAverage.matchAverage = 50;
                    CapResult const averaged = ResolveCommandEligibility(form, withAverage);
                    std::uint32_t const wantCap = mode == CapMode::Endgame ? stageCap : 50;
                    ok = Check(!averaged.preserve && averaged.cap == wantCap, tag + " cap") && ok;

                    CapInput noAverage = Vanilla(stage, mode);
                    CapResult const bare = ResolveCommandEligibility(form, noAverage);
                    if (mode == CapMode::Endgame)
                        ok = Check(!bare.preserve && bare.cap == stageCap, tag + " endgame needs no average") && ok;
                    else
                        ok = Check(bare.preserve && bare.cap == 0, tag + " no average preserves") && ok;
                }
        }
    }

    if (!ok)
        return 1;
    std::cout << "checks=" << g_checks << "\n";
    return 0;
}
