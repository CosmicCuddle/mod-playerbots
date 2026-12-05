#include "../../../src/Bot/PreparedAmmoMaintenancePolicy.h"
#include <cstdlib>
#include <iostream>
#include <vector>
using PlayerbotPreparedAmmo::MaintenanceGate;
struct TrackerRecord { unsigned bot; MaintenanceGate::Claim reservation; };
static void check(bool yes) { if (!yes) std::abort(); }
static bool refill(MaintenanceGate* gate, bool hunter) {
    MaintenanceGate::Claim claim;
    if (hunter && gate) {
        claim = gate->TryBeginLegacy();
        if (!claim) return false;
    }
    return true;
}
int main(){
    MaintenanceGate first, second;
    std::vector<TrackerRecord> records;
    check(refill(&first,true));
    auto reservation=first.TryReservePreparation();
    check(bool(reservation));
    records.push_back({1,std::move(reservation)});
    check(!refill(&first,true));
    check(refill(&first,false));
    check(refill(nullptr,true));
    records.push_back({2,second.TryReservePreparation()});
    check(!refill(&first,true));
    check(!refill(&second,true));
    records.erase(records.begin());
    check(refill(&first,true));
    check(!refill(&second,true));
    records.clear();
    check(refill(&second,true));
    { auto temporary=first.TryReservePreparation(); check(bool(temporary)); }
    check(refill(&first,true));
    std::cout << "12 tracker ownership and factory-shaped checks passed\n";
}
