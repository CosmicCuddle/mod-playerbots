// Standalone arithmetic regression. No command dispatch, game data or inventory changes.
#include "AutoGearSelectionCap.h"
#include <array>
#include <iostream>
#include <limits>

int main()
{
    using namespace PlayerbotsAutoGearSelection;
    constexpr std::array<unsigned, 19> expectedStage{
        66, 78, 78, 83, 83, 83, 88, 92, 125, 125, 141, 0, 156, 226, 226, 245, 258, 284, 284};
    constexpr unsigned stages[]{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 255};
    constexpr unsigned limits[]{0, 1, 65, 66, 78, 92, 125, 159, 284, std::numeric_limits<unsigned>::max()};
    constexpr unsigned samples[]{0, 1, 40, 66, 78, 100, 285, std::numeric_limits<unsigned>::max()};
    constexpr CapMode modes[]{CapMode::Endgame, CapMode::Leveling, CapMode::Match};
    unsigned checks = 0;
    for (unsigned raw : stages)
    for (unsigned effective : stages)
    for (unsigned limit : limits)
    for (unsigned sample : samples)
    for (CapMode mode : modes)
    for (bool sampleKnown : {false, true})
    {
        CapInput in;
        in.playerContext = true;
        in.progressionContext = true;
        in.rawStage = static_cast<std::uint8_t>(raw);
        in.effectiveStage = static_cast<std::uint8_t>(effective);
        in.policy = ApprovedCapPolicy();
        in.mode = mode;
        in.scoreLimit = limit;
        in.senderSampleKnown = sampleKnown;
        in.senderAverage = sample;
        in.matchSampleKnown = sampleKnown;
        in.matchAverage = sample;
        unsigned want = 0;
        if (raw < expectedStage.size() && effective <= raw && expectedStage[raw] != 0 &&
            (mode == CapMode::Endgame || (sampleKnown && sample != 0)))
        {
            unsigned eraCeiling = effective <= 7 ? 92 : effective <= 12 ? 159 : 284;
            want = expectedStage[raw];
            if (want > eraCeiling) want = eraCeiling;
            if (limit != 0 && want > limit) want = limit;
            if (mode != CapMode::Endgame && want > sample) want = sample;
        }
        auto got = ComposeCap(in);
        ++checks;
        if (got.cap != want || got.preserve != (want == 0))
        {
            std::cerr << "Mismatch raw=" << raw << " effective=" << effective << " limit=" << limit
                      << " sample=" << sample << " known=" << sampleKnown << " mode=" << static_cast<int>(mode)
                      << " expected=" << want << " actual=" << got.cap << '\n';
            return 1;
        }
    }
    std::cout << "checks=" << checks << '\n';
}
