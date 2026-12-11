// Standalone regression of the search schedule, not an equip or inventory test.
#include "AutoGearSlotPolicy.h"
#include <array>
#include <iostream>

int main()
{
    using namespace PlayerbotsAutoGearSlots;
    // Canonical 19-slot fixture, matching the factory's symbolic Layout order.
    constexpr Layout layout{0, 1, 3, 4, 6, 7, 10, 11, 12, 13, 15, 16, 17, 18};
    // Minimum search levels in slot order; 81 means never searched at levels 1-80.
    constexpr std::array<unsigned, 19> minimum{
        30, 30, 5, 81, 1, 5, 1, 1, 5, 5, 20, 20, 50, 50, 5, 1, 1, 1, 81};
    unsigned checks = 0;
    for (unsigned level = 1; level <= 80; ++level)
    {
        for (unsigned slot = 0; slot < minimum.size(); ++slot)
        {
            ++checks;
            if (SearchAtLevel(level, slot, layout) != (level >= minimum[slot]))
            {
                std::cerr << "Unexpected schedule: level=" << level << " slot=" << slot << '\n';
                return 1;
            }
        }
    }
    std::cout << "checks=" << checks << '\n';
}
