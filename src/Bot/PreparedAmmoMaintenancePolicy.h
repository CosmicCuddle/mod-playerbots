#pragma once
#include <atomic>
#include <cstdint>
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
    // Native object lifetime and authenticated enrollment remain caller responsibilities.
    // A nonblocking claim prevents publication racing an already-running legacy refill.
    class MaintenanceGate
    {
        enum class State { Unmanaged, Active, Uncertain, LegacyRunning };
    public:
        class LegacyClaim
        {
        public:
            LegacyClaim(LegacyClaim const&) = delete;
            LegacyClaim& operator=(LegacyClaim const&) = delete;
            LegacyClaim(LegacyClaim&&) = delete;
            LegacyClaim& operator=(LegacyClaim&&) = delete;
            ~LegacyClaim()
            {
                if (_gate)
                    _gate->_state.store(State::Unmanaged, std::memory_order_release);
            }
            explicit operator bool() const noexcept { return _gate != nullptr; }
        private:
            friend class MaintenanceGate;
            explicit LegacyClaim(MaintenanceGate* gate) noexcept : _gate(gate) {}
            MaintenanceGate* _gate;
        };

        [[nodiscard]] LegacyClaim TryBeginLegacy() noexcept
        {
            State expected = State::Unmanaged;
            return LegacyClaim(_state.compare_exchange_strong(expected, State::LegacyRunning,
                std::memory_order_acq_rel, std::memory_order_acquire) ? this : nullptr);
        }
        // A false result must defer preparation BEFORE any grant or selection.
        // This does not by itself authenticate a caller or authorize inventory writes.
        [[nodiscard]] bool TryPublish(Scope scope) noexcept
        {
            State const next = scope == Scope::Unmanaged ? State::Unmanaged :
                scope == Scope::Active ? State::Active : State::Uncertain;
            State expected = _state.load(std::memory_order_acquire);
            if (expected == State::LegacyRunning)
                return false;
            return _state.compare_exchange_strong(expected, next,
                std::memory_order_acq_rel, std::memory_order_acquire);
        }
        bool Suppress() const noexcept
        {
            return _state.load(std::memory_order_acquire) != State::Unmanaged;
        }
    private:
        std::atomic<State> _state{State::Unmanaged};
    };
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
