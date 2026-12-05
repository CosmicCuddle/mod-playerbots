#include "AutoGearArgumentPolicy.h"
#include <iostream>
#include <string>
#include <cstdlib>

using PlayerbotsAutoGearSelection::AllowsAutoGearCommandArgument;
int main()
{
    unsigned checks = 0;
    auto check = [&](std::string_view arg, bool bis, bool expected)
    {
        ++checks;
        if (AllowsAutoGearCommandArgument(arg, bis) != expected)
        {
            std::cerr << "Unexpected argument result: " << arg << '\n';
            std::exit(1);
        }
    };
    for (unsigned n = 0; n <= 100000; ++n)
    {
        auto number = std::to_string(n);
        for (auto const& arg : {number, "0" + number, "+" + number, "-" + number,
                                " \t" + number + " ", "reset " + number,
                                "RESET\t" + number, number + "x"})
        {
            check(arg, false, false);
            check(arg, true, false);
        }
    }
    for (auto arg : {"", " ", "\t", " \t "})
    {
        check(arg, false, true);
        check(arg, true, true);
    }
    for (auto arg : {"reset", "match", "green", "reset green", "RESET BLUE", "legendary"})
    {
        check(arg, false, true);
        check(arg, true, false);
    }
    for (auto arg : {"999999999999999999999999999999999", "reset 0xFF", "1e9", " 7.5", "bis 80"})
    {
        check(arg, false, false);
        check(arg, true, false);
    }
    std::cout << checks << " checks passed\n";
}
