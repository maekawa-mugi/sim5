// sim5
// Copyright (c) 2022-2023, Joshua Scoggins
// All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are met:
//     * Redistributions of source code must retain the above copyright
//       notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above copyright
//       notice, this list of conditions and the following disclaimer in the
//       documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
// ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
// WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR
// ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
// LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
// ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
// SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
#define _XOPEN_SOURCE 600
#include "Core.h"
#include "NativeMemory.h"
#include <string>
#include <bit>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <sstream>
#include <mutex>
#include <atomic>
#include <chrono>
namespace {
    union Cell {
        ByteOrdinal bytes[16];
        ByteInteger byteIntegers[16];
        ShortOrdinal shortOrdinals[8];
        ShortInteger shortIntegers[8];
        Ordinal ordinals[4];
        Integer integers[4];
        LongOrdinal longOrdinals[2];
        LongInteger longIntegers[2];
        float reals[4];
        double realLongs[2];
        long double extendedReal;
        QuadOrdinal quadOrdinal;
#define X(type) \
        void setValue(Address address, type value , TreatAs < type > ) noexcept; \
        type getValue(Address address, TreatAs < type > ) const noexcept
        X(ByteOrdinal);
        X(ByteInteger);
        X(ShortOrdinal);
        X(ShortInteger);
        X(Ordinal);
        X(Integer);
        X(LongOrdinal);
        X(LongInteger);
        X(float);
        X(double);
        X(long double);
        X(QuadOrdinal);
#undef X
    };
    struct FreeRAM {
        void operator()(uint8_t* p) const noexcept { std::free(p); }
    };
    std::unique_ptr<uint8_t[], FreeRAM> physicalMemory;
    std::chrono::time_point startup = std::chrono::system_clock::now();
    //bool* tagBits = nullptr;
} // end namespace
void
Core::nonPortableBegin() {
    if (!physicalMemory) {
        // Ask the allocator for zeroed storage so it can use demand-zero pages.
        // Keep the entire guest address space reserved, including MMIO backing.
        static_assert(sizeof(std::size_t) > sizeof(Address));
        physicalMemory.reset(static_cast<uint8_t*>(std::calloc(0x1'0000'0000ULL, 1)));
        if (!physicalMemory) {
            throw std::runtime_error("Cannot allocate 4 GiB of simulated memory");
        }
    }
}

ByteOrdinal*
Core::plainRAM(Address address, Ordinal length) noexcept {
    if (std::endian::native != std::endian::little || !NativeMemory::inRAM(address, length)) {
        return nullptr;
    }
    return physicalMemory.get() + address;
}

void
Core::lockBus() noexcept {
}

void
Core::unlockBus() noexcept {
}


bool
Core::runNonPortableSelfTests() noexcept {
    return true;
}

void
Core::assertFailureState() noexcept {
}

void
Core::deassertFailureState() noexcept {
}


namespace {
    constexpr uint8_t getOffset32(Address input) noexcept { return (input >> 2) & 0b11; }
    constexpr uint8_t getOffset16(Address input) noexcept { return (input >> 1) & 0b111; }
    constexpr uint8_t getOffset8(Address input) noexcept { return input & 0b1111; }
    constexpr uint8_t getOffset(Address input, TreatAsLongOrdinal) noexcept { return (input >> 3) & 0b1; }
    constexpr uint8_t getOffset(Address input, TreatAsOrdinal) noexcept { return getOffset32(input); }
    constexpr uint8_t getOffset(Address input, TreatAsInteger) noexcept { return getOffset32(input); }
    constexpr uint8_t getOffset(Address input, TreatAsShortOrdinal) noexcept { return getOffset16(input); }
    constexpr uint8_t getOffset(Address input, TreatAsShortInteger) noexcept { return getOffset16(input); }
    constexpr uint8_t getOffset(Address input, TreatAsByteOrdinal) noexcept { return getOffset8(input); }
    constexpr uint8_t getOffset(Address input, TreatAsByteInteger) noexcept { return getOffset8(input); }
    Cell&
    getCell(Address address) noexcept {
        return *reinterpret_cast<Cell*>(physicalMemory.get() + (address & 0xFFFF'FFF0));
    }
    // Guest accesses need not be naturally aligned on the host. Copying
    // exactly the requested bytes also avoids aliasing the byte array as T.
    template<typename T>
    T readRAM(Address address) noexcept {
        T value;
        std::memcpy(&value, physicalMemory.get() + address, sizeof(value));
        return value;
    }
    template<typename T>
    void writeRAM(Address address, T value) noexcept {
        std::memcpy(physicalMemory.get() + address, &value, sizeof(value));
    }
    template<typename T>
    T tryGetFromConsole() {
        auto value = static_cast<T>(std::cin.get());
        if (std::cin.fail()) {
            return static_cast<T>(-1);
        } else {
            return value;
        }
    }
    decltype(auto) getDurationSinceStartup() noexcept {
        return std::chrono::system_clock::now() - startup;
    }
    template<typename T>
    T micros() noexcept {
        return static_cast<T>(std::chrono::duration_cast<std::chrono::microseconds>(getDurationSinceStartup()).count());
    }
    template<typename T>
    T millis() noexcept {
        return static_cast<T>(std::chrono::duration_cast<std::chrono::milliseconds>(getDurationSinceStartup()).count());
    }
    template<typename T>
    T ioLoad(Address offset, TreatAs<T>) {
        DEBUG_LOG_LEVEL(1) {
            std::cout << __PRETTY_FUNCTION__ << "(0x" << std::hex << offset << ")" << std::endl;
        }
        if (auto target = offset & 0xFF'FFFF; target >= 0x10'0000) {
            return readRAM<T>(offset);
        } else {
            switch (target) {
                case 0x00'0000:
                    return static_cast<T>(10 * 1024 * 1024);
                case 0x00'0004:
                    return static_cast<T>(20 * 1024 * 1024);
                case 0x00'0008:
                    return tryGetFromConsole<T>();
                case 0x00'0040:
                    return millis<T>();
                case 0x00'0044:
                    return micros<T>();
                default:
                    return 0;
            }
        }
    }
    template<typename T>
    void ioStore(Address offset, T value, TreatAs<T>) {
        DEBUG_LOG_LEVEL(1) {
            std::cout << __PRETTY_FUNCTION__ << "(0x" << std::hex << offset << ", 0x" << std::hex << static_cast<Ordinal>(value) << ")" << std::endl;
        }
        if (auto target = offset & 0xFF'FFFF; target >= 0x10'0000) {
            writeRAM(offset, value);
        } else {
            switch (target) {
                case 0x00'0008:
                    std::cout.put(static_cast<char>(value));
                    break;
                case 0x00'000C:
                    std::cout.flush();
                    break;
                default:
                    break;
            }
        }
    }
    template<typename T>
    T load(Address address, TreatAs<T>) {
        // Classify the common RAM range with one unsigned comparison.
        if (address < NativeMemory::ramEnd) {
            return readRAM<T>(address);
        }
        if (address < 0xff00'0000u) {
            return ioLoad<T>(address, TreatAs<T>{});
        }
        return 0; // CPU reserved
    }
    template<typename T>
    void store(Address address, T value, TreatAs<T>) {
        if (address < NativeMemory::ramEnd) {
            writeRAM(address, value);
        } else if (address < 0xff00'0000u) {
            ioStore<T>(address, value, TreatAs<T>{});
        }
    }
    void
    store8(Address address, ByteOrdinal value, TreatAsByteOrdinal) noexcept {
        store(address, value, TreatAsByteOrdinal{});
    }
    void Cell::setValue(Address address, ByteOrdinal value, TreatAsByteOrdinal) noexcept { bytes[getOffset(address, TreatAsByteOrdinal{})] = value; }
    void Cell::setValue(Address address, ByteInteger value, TreatAsByteInteger) noexcept { byteIntegers[getOffset(address, TreatAsByteInteger{})] = value; }
    void Cell::setValue(Address address, ShortOrdinal value, TreatAsShortOrdinal) noexcept { shortOrdinals[getOffset(address, TreatAsShortOrdinal{})] = value; }
    void Cell::setValue(Address address, ShortInteger value, TreatAsShortInteger) noexcept { shortIntegers[getOffset(address, TreatAsShortInteger{})] = value; }
    void Cell::setValue(Address address, Ordinal value, TreatAsOrdinal) noexcept { ordinals[getOffset(address, TreatAsOrdinal{})] = value; }
    void Cell::setValue(Address address, Integer value, TreatAsInteger) noexcept { integers[getOffset(address, TreatAsInteger{})] = value; }
    void Cell::setValue(Address address, LongOrdinal value, TreatAsLongOrdinal) noexcept { longOrdinals[getOffset(address, TreatAsLongOrdinal{})] = value; }
    ByteOrdinal
    Cell::getValue(Address address, TreatAsByteOrdinal) const noexcept {
        return bytes[getOffset(address, TreatAsByteOrdinal{})];
    }

    ByteInteger
    Cell::getValue(Address address, TreatAsByteInteger) const noexcept {
        return byteIntegers[getOffset(address, TreatAsByteInteger{})];
    }

    ShortOrdinal
    Cell::getValue(Address address, TreatAsShortOrdinal) const noexcept {
        return shortOrdinals[getOffset(address, TreatAsShortOrdinal{})];
    }

    ShortInteger
    Cell::getValue(Address address, TreatAsShortInteger) const noexcept {
        return shortIntegers[getOffset(address, TreatAsShortInteger{})];

    }
    Ordinal
    Cell::getValue(Address address, TreatAsOrdinal) const noexcept {
        return ordinals[getOffset(address, TreatAsOrdinal{})];
    }

    Integer
    Cell::getValue(Address address, TreatAsInteger) const noexcept {
        return integers[getOffset(address, TreatAsInteger{})];
    }

    LongOrdinal
    Cell::getValue(Address address, TreatAsLongOrdinal) const noexcept {
        return longOrdinals[getOffset(address, TreatAsLongOrdinal{})];
    }

}

Ordinal
Core::load(Address address, TreatAsOrdinal) const noexcept {
    return ::load(address, TreatAsOrdinal{});
}

Integer
Core::load(Address address, TreatAsInteger) const noexcept {
    return ::load(address, TreatAsInteger{});
}



void
Core::store(Address address, Ordinal value, TreatAsOrdinal) noexcept {
    ::store(address, value, TreatAsOrdinal{});
}

void
Core::store(Address address, Integer value, TreatAsInteger) noexcept {
    ::store(address, value, TreatAsInteger{});
}

void
Core::store(Address address, ShortOrdinal value, TreatAsShortOrdinal) noexcept {
    ::store(address, value, TreatAsShortOrdinal{});
}

void
Core::store(Address address, ShortInteger value, TreatAsShortInteger) noexcept {
    ::store(address, value, TreatAsShortInteger{});
}

void
Core::store(Address address, ByteOrdinal value, TreatAsByteOrdinal) noexcept {
    ::store(address, value, TreatAsByteOrdinal {});
}

void
Core::store(Address address, ByteInteger value, TreatAsByteInteger) noexcept {
    ::store(address, value, TreatAsByteInteger{});
}
void
Core::checksumFail() {
    throw std::runtime_error("checksum fail");
    // cause termination to happen
}
void
Core::selfTestFailure() {
    throw std::runtime_error("self test failure!");
}
void
Core::badFault(const FaultRecord& record) {
    throw std::runtime_error("bad fault");
}

void
installToMainMemory(std::istream& stream, Address baseAddress) {
    while (stream.good()) {
        store8(baseAddress, stream.get(), TreatAsByteOrdinal {});
        ++baseAddress;
    }
}
void
installToMainMemory(Address baseAddress, const char* data, Address size) {
    if (!size) return;
    if (NativeMemory::inRAM(baseAddress, size)) {
        auto* dst = physicalMemory.get() + baseAddress;
        // If data aliases RAM, keep the original forward-copy semantics.
        const std::less_equal<const void*> beforeOrAt;
        if (beforeOrAt(data + size, dst) || beforeOrAt(dst + size, data)) {
            std::memcpy(dst, data, size);
            return;
        }
    }
    for (Address addr = 0; addr < size; ++addr) {
        store8(baseAddress + addr, data[addr], TreatAsByteOrdinal{});
    }
}
void
clearMainMemory(Address baseAddress, Address size) {
    if (!size) return;
    if (NativeMemory::inRAM(baseAddress, size)) {
        std::memset(physicalMemory.get() + baseAddress, 0, size);
        return;
    }
    for (Address addr = 0; addr < size; ++addr) {
        store8(baseAddress + addr, 0, TreatAsByteOrdinal{});
    }
}
namespace {
    void
    Cell::setValue(Address, QuadOrdinal value, TreatAs<QuadOrdinal>) noexcept {
        // only works on aligned values so don't check address
        quadOrdinal = value;
    }
    QuadOrdinal Cell::getValue(Address, TreatAs<QuadOrdinal>) const noexcept { return quadOrdinal; }
}
void
Core::store(Address address, QuadOrdinal value, TreatAsQuadOrdinal) noexcept {
    ::store(address, value, TreatAsQuadOrdinal {});
}

QuadOrdinal
Core::load(Address address, TreatAsQuadOrdinal) const noexcept {
    return ::load(address, TreatAsQuadOrdinal{});
}

LongOrdinal
Core::load(Address address, TreatAs<LongOrdinal>) const noexcept {
    return ::load(address, TreatAsLongOrdinal{});
}

void
Core::store(Address address, LongOrdinal value, TreatAs<LongOrdinal>) noexcept {
    ::store(address, value, TreatAsLongOrdinal{});
}
