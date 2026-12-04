#pragma once
#include <cstdint>

// Review-only pure policy. No Playerbots or Naxx runtime caller.
namespace CS01RaidAmmoReview
{
    struct Input
    {
        bool enabled;
        bool scopedControlledHunter; // Fresh explicit preparation authority, not a cached guess.
        bool validWeapon; // Intact compatible weapon, native checks required.
        bool selectedStockKnown;
        bool standardUsable; // Native template, inventory and CanUseAmmo checks.
        std::uint32_t weaponSubclass;
        std::uint32_t selectedId;
        std::uint32_t selectedStock;
        std::uint32_t standardStock;
    };

    // Zero means no change. Preserve any nonempty selection and do not override
    // an unrelated selected item even if depleted. Only select existing standard
    // backup after the approved premium is empty or the selection is unset.
    constexpr std::uint32_t ChooseFallback(Input const& in)
    {
        if (!in.enabled || !in.scopedControlledHunter || !in.validWeapon ||
            !in.selectedStockKnown || !in.standardUsable || !in.standardStock ||
            in.selectedStock)
            return 0;
        bool const arrow = in.weaponSubclass == 2 || in.weaponSubclass == 18;
        if (!arrow && in.weaponSubclass != 3)
            return 0;
        std::uint32_t const premium = arrow ? 12654u : 13377u;
        std::uint32_t const standard = arrow ? 11285u : 11284u;
        return (!in.selectedId || in.selectedId == premium) ? standard : 0u;
    }
}
