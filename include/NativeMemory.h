#pragma once
#include "Types.h"

namespace NativeMemory {
inline constexpr Address ramEnd = 0xfe00'0000; // exclusive; I/O and CPU-reserved space follow

// Do not let a range crossing I/O or wrapping at 4 GiB bypass device handling.
constexpr bool inRAM(Address address, Ordinal length) noexcept {
    return address < ramEnd && length <= ramEnd - address;
}
}
