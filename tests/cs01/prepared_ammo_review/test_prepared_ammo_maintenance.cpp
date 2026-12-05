#include "PreparedAmmoMaintenancePolicy.h"
#include <array>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <thread>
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
    verify(gate.TryPublish(Scope::Active));
    verify(gate.Suppress());
    verify(!other.Suppress());
    verify(gate.TryPublish(Scope::Uncertain));
    verify(gate.Suppress());
    verify(gate.TryPublish(static_cast<Scope>(99)));
    verify(gate.Suppress());
    verify(gate.TryPublish(Scope::Unmanaged));
    verify(!gate.Suppress());
    // No reentrant refill or publication while a legacy claim lives.
    {
        auto claim = gate.TryBeginLegacy();
        verify(bool(claim));
        verify(gate.Suppress());
        verify(!gate.TryPublish(Scope::Active));
        verify(!gate.TryPublish(Scope::Unmanaged));
        verify(!gate.TryBeginLegacy());
        verify(!other.Suppress());
    }
    verify(!gate.Suppress());
    verify(gate.TryPublish(Scope::Active));
    verify(!gate.TryBeginLegacy());
    verify(gate.TryPublish(Scope::Unmanaged));
    // Race publication against a legacy claim. Both cannot succeed while
    // the claim remains live. Thread joins provide test-side synchronization.
    for (unsigned i = 0; i < 2000; ++i)
    {
        std::atomic<bool> start{false}, finished{false};
        bool began = false, published = false;
        std::thread maintenance([&] {
            while (!start.load(std::memory_order_acquire)) std::this_thread::yield();
            auto claim = gate.TryBeginLegacy();
            began = bool(claim);
            while (!finished.load(std::memory_order_acquire)) std::this_thread::yield();
        });
        start.store(true, std::memory_order_release);
        published = gate.TryPublish(Scope::Active);
        finished.store(true, std::memory_order_release);
        maintenance.join();
        verify(began != published);
        verify(gate.Suppress() == published);
        verify(gate.TryPublish(Scope::Unmanaged));
    }
    std::cout << cases << " checks passed\n";
}
