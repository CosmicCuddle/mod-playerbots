#pragma once
#include <atomic>
#include <cstdint>
#include <memory>
#include <utility>
namespace PlayerbotPreparedAmmo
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
    // Only one live claim owns the state. Claims retain the atomic control
    // block, not a Player, AI, session or group pointer. A retired AI's
    // claim cannot unlock a replacement AI's independent control block.
    class MaintenanceGate
    {
        enum class State { Unmanaged, Prepared, LegacyRunning };
        using Control = std::atomic<State>;
    public:
        class Claim
        {
        public:
            Claim() noexcept = default;
            Claim(Claim const&) = delete;
            Claim& operator=(Claim const&) = delete;
            Claim(Claim&& other) noexcept = default;
            Claim& operator=(Claim&& other) noexcept
            {
                if (this != &other)
                {
                    Reset();
                    _control = std::move(other._control);
                }
                return *this;
            }
            ~Claim() { Reset(); }
            explicit operator bool() const noexcept { return bool(_control); }
            void Reset() noexcept
            {
                if (_control)
                {
                    _control->store(State::Unmanaged, std::memory_order_release);
                    _control.reset();
                }
            }
        private:
            friend class MaintenanceGate;
            explicit Claim(std::shared_ptr<Control> control) noexcept : _control(std::move(control)) {}
            std::shared_ptr<Control> _control;
        };
        using LegacyClaim = Claim;

        MaintenanceGate() = default;
        MaintenanceGate(MaintenanceGate const&) = delete;
        MaintenanceGate& operator=(MaintenanceGate const&) = delete;
        [[nodiscard]] Claim TryBeginLegacy() noexcept { return TryClaim(State::LegacyRunning); }
        // Reserve before granting any prepared ammo. Failure defers the
        // command's ammo component. Only this claim may release its state.
        [[nodiscard]] Claim TryReservePreparation() noexcept { return TryClaim(State::Prepared); }
        bool Suppress() const noexcept
        {
            return _control->load(std::memory_order_acquire) != State::Unmanaged;
        }
    private:
        [[nodiscard]] Claim TryClaim(State next) noexcept
        {
            State expected = State::Unmanaged;
            return _control->compare_exchange_strong(expected, next,
                std::memory_order_acq_rel, std::memory_order_acquire) ? Claim(_control) : Claim{};
        }
        std::shared_ptr<Control> const _control = std::make_shared<Control>(State::Unmanaged);
    };
    // The Vanilla raid reserve catalogue: arrows and bullets, normal and premium.
    // Bulk disposal is conservatively blocked for these four IDs while a
    // preparation owns the gate. Consumption and explicit commands are separate.
    constexpr bool IsVanillaRaidReserveItem(std::uint32_t itemId) noexcept
    {
        return itemId == 11285 || itemId == 11284 || itemId == 12654 || itemId == 13377;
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
