#include "../../../src/Bot/PreparedAmmoMaintenancePolicy.h"
#include <array>
#include <cstdlib>
#include <iostream>
using namespace PlayerbotPreparedAmmo;

// Mock only the newly inserted admission boundary, not inventory opcodes.
static bool Sell(MaintenanceGate& gate, bool force, bool hunter, bool projectile, std::uint32_t item)
{
    MaintenanceGate::Claim claim;
    if (!force && hunter && projectile && IsVanillaRaidReserveItem(item))
    {
        claim = gate.TryBeginLegacy();
        if (!claim)
            return false;
    }
    return true;
}
static bool SmartDestroy(MaintenanceGate& gate, bool hunter, std::uint32_t item)
{
    MaintenanceGate::Claim claim;
    if (hunter && IsVanillaRaidReserveItem(item))
    {
        claim = gate.TryBeginLegacy();
        if (!claim)
            return false;
    }
    return true;
}
int main()
{
    constexpr std::array<std::uint32_t, 10> ids{{11285,11284,12654,13377,18042,15997,2512,0,11286,4294967295u}};
    unsigned checks = 0;
    auto verify = [&](bool value) { if (!value) std::abort(); ++checks; };
    for (auto item : ids)
    {
        bool const protectedId = item == 11285 || item == 11284 || item == 12654 || item == 13377;
        verify(IsVanillaRaidReserveItem(item) == protectedId);
        for (bool hunter : {false,true})
        for (bool projectile : {false,true})
        for (bool force : {false,true})
        for (bool prepared : {false,true})
        {
            MaintenanceGate gate;
            auto reservation = prepared ? gate.TryReservePreparation() : MaintenanceGate::Claim{};
            verify(bool(reservation) == prepared);
            verify(Sell(gate,force,hunter,projectile,item) == !(prepared && !force && hunter && projectile && protectedId));
            verify(SmartDestroy(gate,hunter,item) == !(prepared && hunter && protectedId));
            verify(gate.Suppress() == prepared);
            reservation.Reset();
            verify(Sell(gate,force,hunter,projectile,item));
            verify(SmartDestroy(gate,hunter,item));
        }
    }
    std::cout << checks << " automatic disposal admission checks passed\n";
}
