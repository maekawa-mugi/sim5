#pragma once
#include "Core.h"
#include "NativeMemory.h"
#include <algorithm>
#include <elfio/elfio.hpp>

// Only for the CLI's first load, immediately after begin() allocated zeroed
// memory. A second begin() reuses RAM; never assume that it clears an image.
inline bool installInitialImage(const ELFIO::elfio& image) {
    // Bytes at and above dirtyEnd in ordinary RAM are still demand-zero.
    // Sections need not be sorted and later sections can overwrite earlier ones.
    Address dirtyEnd = 0;
    for (const auto& section : image.sections) {
        if (!(section->get_flags() & ELFIO::SHF_ALLOC)) continue;

        const auto address = static_cast<Address>(section->get_address());
        const auto size = static_cast<Ordinal>(section->get_size());
        if (!size) continue;

        // Preserve the loader's 32-bit addressing, but never infer untouched
        // RAM from truncated, wrapping or device-mapped section ranges.
        const bool plain = address == section->get_address() && size == section->get_size()
                           && NativeMemory::inRAM(address, size);
        if (section->get_type() == ELFIO::SHT_PROGBITS) {
            const auto* data = section->get_data();
            if (!data) return false;
            installToMainMemory(address, data, size);
            dirtyEnd = plain ? std::max(dirtyEnd, address + size) : NativeMemory::ramEnd;
        } else if (section->get_type() == ELFIO::SHT_NOBITS) {
            if (!plain) {
                clearMainMemory(address, size);
            } else if (address < dirtyEnd) {
                // A partially overlapping BSS needs only its dirty prefix zeroed.
                clearMainMemory(address, std::min(size, dirtyEnd - address));
            }
        }
    }
    return true;
}
