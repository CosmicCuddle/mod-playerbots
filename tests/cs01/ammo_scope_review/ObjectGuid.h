#pragma once
#include <cstdint>
struct ObjectGuid
{
    std::uint64_t value;
    bool IsPlayer() const { return value != 0; }
    std::uint64_t GetRawValue() const { return value; }
};
