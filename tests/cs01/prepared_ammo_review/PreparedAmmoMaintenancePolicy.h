#pragma once
#include <cstdint>
namespace CS01PreparedAmmoReview
{
    enum class Scope { Unmanaged, Active, Uncertain };
    enum class Decision { Legacy, Preserve, Defer };
    // Scope must come from an authenticated, current enrollment lookup.
    // Uncertain is not equivalent to an authoritative absence.
    constexpr Decision InitAmmoDecision(Scope scope)
    {
        switch (scope)
        {
            case Scope::Unmanaged: return Decision::Legacy;
            case Scope::Active: return Decision::Preserve;
            default: return Decision::Defer;
        }
    }
    // Only the exact protected identities are subject to the reserve floor.
    // No capping of whole-stack operations; deny when the request is too large.
    constexpr bool AllowAutomaticRemoval(Scope scope, bool exactIdentity,
        std::uint32_t accessible, std::uint32_t floor, std::uint32_t removal)
    {
        if (!removal || removal > accessible || scope == Scope::Uncertain)
            return false;
        if (scope == Scope::Unmanaged)
            return true;
        if (scope != Scope::Active)
            return false;
        return !exactIdentity || (accessible >= floor && removal <= accessible - floor);
    }
}
