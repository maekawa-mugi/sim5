// Exercise the CLI section loader with real ELFIO sections and initially zeroed RAM.
#include "BootImage.h"
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <string>

namespace {
class TestCore : public Core {
public:
    using Core::load;
};

void check(bool ok, const char* test) {
    if (!ok) {
        std::fprintf(stderr, "Boot image test failed: %s\n", test);
        std::exit(EXIT_FAILURE);
    }
}
}

int main() {
    TestCore core{};
    core.begin();
    ELFIO::elfio image;
    image.create(ELFIO::ELFCLASS32, ELFIO::ELFDATA2LSB);
    auto data = [&](Address address, const std::string& bytes) {
        auto* section = image.sections.add(".data");
        section->set_type(ELFIO::SHT_PROGBITS);
        section->set_flags(ELFIO::SHF_ALLOC);
        section->set_address(address);
        section->set_data(bytes);
        return section;
    };
    auto bss = [&](Address address, Ordinal size) {
        auto* section = image.sections.add(".bss");
        section->set_type(ELFIO::SHT_NOBITS);
        section->set_flags(ELFIO::SHF_ALLOC);
        section->set_address(address);
        section->set_size(size);
    };

    constexpr Address base = 0x8001;
    data(base, "abcdefgh");
    data(0x400, "low");                  // a lower address must not shrink dirtyEnd
    bss(base + 3, 2048);                 // overlaps five nonzero bytes
    data(base + 6, "X");                 // later data wins
    data(base, "ignored")->set_flags(0);
    bss(base + 1, 1);
    bss(base, 0);
    bss(0x10000, 4096);

    // Both ranges cross the RAM boundary and reach the console (0xfe000008).
    data(0xfdff'fffe, std::string(11, '!'));
    bss(0xfdff'ffff, 10);
    data(0xffff'fffe, "12345");          // wraps to low RAM
    bss(0xffff'ffff, 3);

    std::ostringstream console;
    auto* previous = std::cout.rdbuf(console.rdbuf());
    const bool loaded = installInitialImage(image);
    std::cout.rdbuf(previous);
    check(loaded, "install");
    check(console.str() == std::string("!\0", 2), "device byte order");
    check(core.load<ByteOrdinal>(0xfdff'fffe) == '!', "RAM before I/O");
    check(core.load<ByteOrdinal>(0xfdff'ffff) == 0, "clear crossing I/O");
    check(core.load<Ordinal>(0) == 0x0035'0000, "wrapped data and clear");
    const std::string expected("a\0c\0\0\0X\0", 8);
    for (unsigned i = 0; i < expected.size(); ++i) {
        check(core.load<ByteOrdinal>(base + i) == expected[i], "overlapping sections");
    }
    check(core.load<Ordinal>(0x10ffc) == 0, "fresh BSS");

    // The general-purpose clear API must never skip previously used RAM.
    core.begin();
    check(core.load<ByteOrdinal>(base) == 'a', "reused memory");
    clearMainMemory(base, 8);
    check(core.load<LongOrdinal>(base) == 0, "clear reused memory");
}
