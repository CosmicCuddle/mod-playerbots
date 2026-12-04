#include "RaidAmmoFallbackPolicy.h"
#include <cstdlib>
#include <iostream>
#include <array>
using namespace CS01RaidAmmoReview;
int main()
{
    unsigned checks = 0, selections = 0;
    for (unsigned flags = 0; flags < 32; ++flags)
    for (auto weapon : {0u, 2u, 3u, 18u, 19u})
    for (auto selected : {0u, 12654u, 13377u, 11285u, 11284u, 18042u, 999u})
    for (auto stock : {0u, 1u, 600u})
    for (auto backup : {0u, 1u, 2200u})
    {
        Input in{bool(flags&1), bool(flags&2), bool(flags&4), bool(flags&8),
            bool(flags&16), weapon, selected, stock, backup};
        auto const actual = ChooseFallback(in);
        bool const bow = weapon == 2 || weapon == 18;
        bool const gun = weapon == 3;
        std::uint32_t expected = 0;
        if (flags == 31 && stock == 0 && backup > 0)
        {
            if (bow && (selected == 0 || selected == 12654)) expected = 11285;
            if (gun && (selected == 0 || selected == 13377)) expected = 11284;
        }
        if (actual != expected) std::abort();
        ++checks;
        if (actual)
        {
            ++selections;
            // After successful native selection, the policy must not switch again.
            in.selectedId = actual; in.selectedStock = backup;
            if (ChooseFallback(in) != 0) std::abort();
            ++checks;
        }
    }
    std::cout << checks << " checks; " << selections << " permitted selections\n";
}
