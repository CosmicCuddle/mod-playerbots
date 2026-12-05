#include "PreparedAmmoMaintenancePolicy.h"
#include <array>
#include <cstdlib>
#include <iostream>
#include <limits>
using namespace CS01PreparedAmmoReview;
int main()
{
    unsigned cases = 0;
    constexpr auto max = std::numeric_limits<std::uint32_t>::max();
    constexpr std::array<std::uint32_t, 12> counts{{0,1,199,200,599,600,601,2199,2200,2201,6000,max}};
    for (auto scope : {Scope::Unmanaged, Scope::Active, Scope::Uncertain, static_cast<Scope>(99)})
    {
        auto expected = scope == Scope::Unmanaged ? Decision::Legacy : scope == Scope::Active ? Decision::Preserve : Decision::Defer;
        if (InitAmmoDecision(scope) != expected) std::abort();
        ++cases;
        for (bool exact : {false,true})
        for (auto held : counts)
        for (auto floor : {0u,600u,2200u,max})
        for (auto remove : counts)
        {
            bool valid = remove != 0 && remove <= held;
            bool allowed = valid && (scope == Scope::Unmanaged || (scope == Scope::Active && (!exact || std::uint64_t(floor) + remove <= held)));
            if (AllowAutomaticRemoval(scope,exact,held,floor,remove) != allowed) std::abort();
            ++cases;
        }
    }
    MaintenanceGate gate;
    MaintenanceGate other;
    auto verify = [&](bool ok) { if (!ok) std::abort(); ++cases; };
    verify(!gate.Suppress());
    gate.Publish(Scope::Active);
    verify(gate.Suppress());
    verify(!other.Suppress());
    gate.Publish(Scope::Uncertain);
    verify(gate.Suppress());
    gate.Publish(static_cast<Scope>(99));
    verify(gate.Suppress());
    gate.Publish(Scope::Unmanaged);
    verify(!gate.Suppress());
    std::cout << cases << " checks passed\n";
}
