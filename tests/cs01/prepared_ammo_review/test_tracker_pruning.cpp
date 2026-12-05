#include "../../../src/Bot/PreparedAmmoMaintenancePolicy.h"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <vector>

using PlayerbotPreparedAmmo::MaintenanceGate;

struct Record
{
    unsigned bot;
    MaintenanceGate::Claim reservation;
};

int main()
{
    constexpr unsigned bots = 8;
    unsigned checks = 0;
    auto check = [&](bool condition) {
        if (!condition)
            std::abort();
        ++checks;
    };
    // Model the native erase/remove_if shape with every possible subset
    // of invalidated records. The gates are real; the tracker is a fixture.
    for (unsigned invalid = 0; invalid < (1u << bots); ++invalid)
    {
        std::array<MaintenanceGate, bots> gates;
        std::vector<Record> records;
        for (unsigned i = 0; i < bots; ++i)
        {
            auto claim = gates[i].TryReservePreparation();
            check(bool(claim));
            records.push_back({i, std::move(claim)});
            check(!claim);
        }
        records.erase(std::remove_if(records.begin(), records.end(),
            [&](Record const& record) { return (invalid & (1u << record.bot)) != 0; }), records.end());
        unsigned survivors = 0;
        for (unsigned i = 0; i < bots; ++i)
        {
            bool const removed = (invalid & (1u << i)) != 0;
            check(gates[i].Suppress() == !removed);
            auto legacy = gates[i].TryBeginLegacy();
            check(bool(legacy) == removed);
            legacy.Reset();
            auto reprepare = gates[i].TryReservePreparation();
            check(bool(reprepare) == removed);
            reprepare.Reset();
            survivors += !removed;
        }
        check(records.size() == survivors);
        for (auto const& record : records)
        {
            check(bool(record.reservation));
            check(gates[record.bot].Suppress());
        }
        // Normal reprepare clears the previous tracker and can reserve again.
        records.clear();
        for (unsigned i = 0; i < bots; ++i)
        {
            check(!gates[i].Suppress());
            auto next = gates[i].TryReservePreparation();
            check(bool(next));
        }
    }
    std::cout << checks << " checks passed across 256 pruning masks\n";
}
