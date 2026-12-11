/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

// Standalone arithmetic regression. No command dispatch, game data or inventory changes.
// Unavailable progression or a missing player must preserve with cap 0 for every stage,
// limit, typed level, sample and mode of pb59_autogear_cap_composition_matrix.cpp. No
// stage value, score limit or typed level may turn it into a cap. Each input is also run
// with both contexts present, so the matrix reports how many available inputs did cap.
#include <cstdint>
#include <iostream>
#include <limits>

#include "AutoGearCommandEligibility.h"

int main()
{
    using namespace PlayerbotsAutoGearSelection;
    constexpr unsigned stages[]{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 255};
    constexpr unsigned limits[]{0, 1, 65, 66, 78, 92, 125, 159, 284, std::numeric_limits<unsigned>::max()};
    constexpr unsigned samples[]{0, 1, 40, 66, 78, 100, 285, std::numeric_limits<unsigned>::max()};
    constexpr unsigned typedLevels[]{1, 65, 66, 92, 284, std::numeric_limits<unsigned>::max()};
    constexpr CapMode modes[]{CapMode::Endgame, CapMode::Leveling, CapMode::Match};
    struct Context
    {
        bool player;
        bool progression;
    };
    constexpr Context unavailable[]{{true, false}, {false, true}, {false, false}};

    unsigned long checks = 0;
    unsigned long availableCaps = 0;
    unsigned long availableVanillaCaps = 0;
    auto fail = [](CapInput const& in, char const* what)
    {
        std::cerr << "FAIL " << what << " raw=" << unsigned(in.rawStage) << " effective=" << unsigned(in.effectiveStage)
                  << " limit=" << in.scoreLimit << " typed=" << in.typedItemLevelPresent << "/" << in.typedItemLevel
                  << " sample=" << in.senderSampleKnown << "/" << in.senderAverage
                  << " mode=" << static_cast<int>(in.mode) << " player=" << in.playerContext
                  << " progression=" << in.progressionContext << '\n';
    };

    for (unsigned raw : stages)
        for (unsigned effective : stages)
            for (unsigned limit : limits)
                for (unsigned sample : samples)
                    for (CapMode mode : modes)
                        for (bool sampleKnown : {false, true})
                            for (int typedIndex = -1;
                                 typedIndex < static_cast<int>(sizeof(typedLevels) / sizeof(typedLevels[0]));
                                 ++typedIndex)
                            {
                                CapInput in;
                                in.rawStage = static_cast<std::uint8_t>(raw);
                                in.effectiveStage = static_cast<std::uint8_t>(effective);
                                in.policy = ApprovedCapPolicy();
                                in.mode = mode;
                                in.scoreLimit = limit;
                                in.senderSampleKnown = sampleKnown;
                                in.senderAverage = sample;
                                in.matchSampleKnown = sampleKnown;
                                in.matchAverage = sample;
                                in.typedItemLevelPresent = typedIndex >= 0;
                                in.typedItemLevel = typedIndex >= 0 ? typedLevels[typedIndex] : 0;

                                in.playerContext = true;
                                in.progressionContext = true;
                                CapResult const available = ComposeCap(in);
                                ++checks;
                                if (available.preserve != (available.cap == 0))
                                {
                                    fail(in, "available preserve flag");
                                    return 1;
                                }
                                if (!available.preserve)
                                {
                                    ++availableCaps;
                                    if (raw <= 7 && effective <= raw)
                                        ++availableVanillaCaps;
                                }

                                for (Context const& context : unavailable)
                                {
                                    in.playerContext = context.player;
                                    in.progressionContext = context.progression;
                                    CapResult const got = ComposeCap(in);
                                    ++checks;
                                    if (!got.preserve || got.cap != 0)
                                    {
                                        fail(in, "unavailable context capped");
                                        return 1;
                                    }
                                }
                            }

    // Every command form and phase flag routes unavailable progression to preserve. Known
    // stage zero stays a real cap through the same route.
    CommandForm const forms[] = {CommandForm::Plain,   CommandForm::Reset, CommandForm::Match,     CommandForm::Quality,
                                 CommandForm::Numeric, CommandForm::Bis,   CommandForm::BisNumeric};
    unsigned long knownZeroCaps = 0;
    for (CommandForm form : forms)
        for (bool leveling : {false, true})
            for (bool first : {false, true})
                for (unsigned raw : stages)
                    for (unsigned limit : limits)
                    {
                        CapInput in;
                        in.playerContext = true;
                        in.mode = ModeForForm(form, leveling, first);
                        in.rawStage = static_cast<std::uint8_t>(raw);
                        in.effectiveStage = static_cast<std::uint8_t>(raw);
                        in.policy = ApprovedCapPolicy();
                        in.scoreLimit = limit;
                        in.senderSampleKnown = true;
                        in.senderAverage = 100;
                        in.matchSampleKnown = true;
                        in.matchAverage = 100;

                        in.progressionContext = false;
                        CapResult const got = ResolveCommandEligibility(form, in);
                        ++checks;
                        if (!got.preserve || got.cap != 0)
                        {
                            fail(in, "unavailable form capped");
                            return 1;
                        }

                        if (raw == 0)
                        {
                            in.progressionContext = true;
                            CapResult const zero = ResolveCommandEligibility(form, in);
                            std::uint32_t const want = limit != 0 && limit < 66 ? limit : 66;
                            ++checks;
                            if (zero.preserve || zero.cap != want)
                            {
                                fail(in, "known stage zero did not cap");
                                return 1;
                            }
                            ++knownZeroCaps;
                        }
                    }

    std::cout << "checks=" << checks << " availableCaps=" << availableCaps
              << " availableVanillaCaps=" << availableVanillaCaps << " knownZeroCaps=" << knownZeroCaps << '\n';
    return availableCaps && availableVanillaCaps && knownZeroCaps ? 0 : 1;
}
