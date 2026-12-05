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
    MaintenanceGate gate, other;
    auto verify = [&](bool ok) { if (!ok) std::abort(); ++cases; };
    verify(!gate.Suppress());
    {
        auto reservation = gate.TryReservePreparation();
        verify(bool(reservation));
        verify(gate.Suppress());
        verify(!other.Suppress());
        verify(!gate.TryBeginLegacy());
        verify(!gate.TryReservePreparation());
        auto moved = std::move(reservation);
        verify(!reservation);
        reservation.Reset();
        verify(gate.Suppress());
        moved.Reset();
        verify(!gate.Suppress());
        auto next = gate.TryReservePreparation();
        verify(bool(next));
        moved.Reset();
        verify(gate.Suppress());
    }
    verify(!gate.Suppress());
    {
        auto legacy = gate.TryBeginLegacy();
        verify(bool(legacy));
        verify(!gate.TryBeginLegacy());
        verify(!gate.TryReservePreparation());
    }
    verify(!gate.Suppress());
    // Removing an AI does not invalidate the reservation's control block,
    // or affect a new AI created for that character.
    MaintenanceGate::Claim old;
    {
        MaintenanceGate retiring;
        old = retiring.TryReservePreparation();
        verify(bool(old));
    }
    auto replacement = other.TryReservePreparation();
    old.Reset();
    verify(other.Suppress());
    replacement.Reset();
    verify(!other.Suppress());
    for (unsigned i = 0; i < 2000; ++i)
    {
        std::atomic<bool> start{false}, finished{false};
        bool began = false;
        std::thread maintenance([&] {
            while (!start.load(std::memory_order_acquire)) std::this_thread::yield();
            auto claim = gate.TryBeginLegacy();
            began = bool(claim);
            while (!finished.load(std::memory_order_acquire)) std::this_thread::yield();
        });
        start.store(true, std::memory_order_release);
        auto reservation = gate.TryReservePreparation();
        finished.store(true, std::memory_order_release);
        maintenance.join();
        verify(began != bool(reservation));
        verify(gate.Suppress() == bool(reservation));
        reservation.Reset();
        verify(!gate.Suppress());
    }
    std::cout << cases << " checks passed\n";
}
