#pragma once
#include <cstdint>

// Review-only. Caller must verify authority and counts at the actual mutation.
// This is not a runtime inventory guard or a general item permission system.
namespace CS01RaidAmmoReview
{
    enum class Scope { Inactive, Active, Uncertain };
    enum class Origin { Automatic, VerifiedExplicitOwner, Unknown };
    enum class Route { PartialCount, WholeItemId, Unknown };
    enum class Decision { Legacy, Refuse, Capped };

    struct RetentionInput
    {
        bool enabled;
        Scope scope; // Uncertain only for a previously established protection record.
        Origin origin;
        Route route;
        std::uint32_t protectedStandardId; // Bound to preparation, not current weapon.
        std::uint32_t itemId;
        bool countKnown;
        std::uint32_t accessibleCount;
        std::uint32_t requestedCount;
    };
    struct RetentionResult
    {
        Decision decision;
        std::uint32_t maximumCount; // Meaningful only for Capped.
    };

    constexpr std::uint32_t StandardReserve = 2200;

    constexpr RetentionResult ProtectStandardAmmo(RetentionInput const& in)
    {
        if (!in.enabled || in.scope == Scope::Inactive ||
            (in.protectedStandardId != 11285 && in.protectedStandardId != 11284) ||
            in.itemId != in.protectedStandardId || in.origin == Origin::VerifiedExplicitOwner)
            return {Decision::Legacy, 0};

        // Never interpret an unknown source as an explicit owner command.
        // Whole-ID destroy cannot express a partial count safely.
        if (in.scope != Scope::Active || in.origin != Origin::Automatic ||
            in.route != Route::PartialCount || !in.countKnown ||
            !in.requestedCount || in.accessibleCount <= StandardReserve)
            return {Decision::Refuse, 0};

        auto const excess = in.accessibleCount - StandardReserve;
        return {Decision::Capped, in.requestedCount < excess ? in.requestedCount : excess};
    }
}
