#include "RaidAmmoRetentionPolicy.h"
#include <cstdlib>
#include <iostream>
#include <limits>
using namespace CS01RaidAmmoReview;

int main()
{
    unsigned checks = 0, capped = 0, refused = 0, legacy = 0;
    auto check = [&](bool pass) { ++checks; if (!pass) std::abort(); };
    for (bool enabled : {false, true})
    for (auto scope : {Scope::Inactive, Scope::Active, Scope::Uncertain})
    for (auto origin : {Origin::Automatic, Origin::VerifiedExplicitOwner, Origin::Unknown})
    for (auto route : {Route::PartialCount, Route::WholeItemId, Route::Unknown})
    for (auto protectedId : {0u, 11284u, 11285u, 12654u, 13377u, 999u})
    for (auto item : {0u, 11284u, 11285u, 12654u, 13377u, 999u})
    for (bool known : {false, true})
    for (auto count : {0u, 1u, 600u, 2199u, 2200u, 2201u, 2400u, 4400u, std::numeric_limits<unsigned>::max()})
    for (auto request : {0u, 1u, 200u, 2200u, 4400u, std::numeric_limits<unsigned>::max()})
    {
        RetentionInput in{enabled, scope, origin, route, protectedId, item, known, count, request};
        auto const out = ProtectStandardAmmo(in);
        bool const applies = enabled && scope != Scope::Inactive &&
            ((protectedId == 11284 && item == 11284) || (protectedId == 11285 && item == 11285)) &&
            origin != Origin::VerifiedExplicitOwner;
        if (!applies)
        {
            check(out.decision == Decision::Legacy && out.maximumCount == 0);
            ++legacy;
        }
        else if (scope == Scope::Active && origin == Origin::Automatic && route == Route::PartialCount && known && request && count > 2200)
        {
            check(out.decision == Decision::Capped && out.maximumCount > 0);
            check(out.maximumCount <= request && out.maximumCount <= count);
            check(count - out.maximumCount >= 2200);
            check(out.maximumCount == request || count - out.maximumCount == 2200);
            ++capped;
        }
        else
        {
            check(out.decision == Decision::Refuse && out.maximumCount == 0);
            ++refused;
        }
    }
    // Simulate repeated partial automatic disposal with fresh counts. No stale cap reuse.
    for (auto item : {11284u, 11285u})
    for (unsigned count = 0; count <= 5000; ++count)
    {
        RetentionInput in{true, Scope::Active, Origin::Automatic, Route::PartialCount, item, item, true, count, 200};
        unsigned remaining = count;
        for (unsigned step = 0; step < 30; ++step)
        {
            in.accessibleCount = remaining;
            auto const out = ProtectStandardAmmo(in);
            if (out.decision != Decision::Capped) break;
            check(out.maximumCount > 0 && out.maximumCount <= remaining);
            remaining -= out.maximumCount;
        }
        check(remaining == (count > 2200 ? 2200u : count));
    }
    std::cout << checks << " checks; " << capped << " capped, " << refused << " refused, " << legacy << " legacy matrix cases\n";
}
