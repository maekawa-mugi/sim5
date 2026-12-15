// Exercise the native memory backend through Core loads, stores and guest opcodes.
#include "Core.h"
#include <cstdio>
#include <cstdlib>

namespace {
class TestCore : public Core {
public:
    using Core::load;
    using Core::store;
};

void check(bool ok, const char* test) {
    if (!ok) {
        std::fprintf(stderr, "Memory test failed: %s\n", test);
        std::exit(EXIT_FAILURE);
    }
}

constexpr Ordinal reg(Ordinal op, Ordinal dest, Ordinal a, Ordinal b) {
    return (op >> 4) << 24 | dest << 19 | b << 14 | (op & 15) << 7 | a;
}
}

int main() {
    TestCore core{};
    core.begin();
    check(core.load<Ordinal>(0xfdff'fffc) == 0, "initial high RAM");
    core.store<ByteOrdinal>(0xfdff'ffff, 0xff);
    check(core.load<ByteInteger>(0xfdff'ffff) == -1, "last byte before I/O");
    check(core.load<Ordinal>(0xfe00'0000) == 10 * 1024 * 1024, "I/O mapping");
    core.store<Ordinal>(0xff00'0000, 1);
    check(core.load<Ordinal>(0xff00'0000) == 0, "CPU-reserved addresses");

    constexpr Address odd = 0x8001;
    core.store<Ordinal>(odd - 1, 0xaa00'0055);
    for (Ordinal v = 0; v < 65536; ++v) {
        core.store<ShortOrdinal>(odd, static_cast<ShortOrdinal>(v));
        check(core.load<ShortOrdinal>(odd) == v, "unaligned halfword");
        check(core.load<ShortInteger>(odd) == static_cast<ShortInteger>(v), "signed halfword");
        check(core.load<ByteOrdinal>(odd) == (v & 255), "low byte");
        check(core.load<ByteInteger>(odd + 1) == static_cast<ByteInteger>(v >> 8), "signed high byte");
    }
    check(core.load<Ordinal>(odd - 1) == 0xaaff'ff55, "unchanged neighbor bytes");

    constexpr Address ip = 0x100, sat = 0x1000, prcb = 0x1100, irq = 0x1200;
    core.store<Ordinal>(0, sat);
    core.store<Ordinal>(4, prcb);
    core.store<Ordinal>(12, ip);
    core.store<Ordinal>(28, 0u - (sat + prcb + ip));
    core.store<Ordinal>(prcb + 20, irq);
    core.store<Ordinal>(prcb + 24, 0x3000);
    check(core.start() == BootResult::Success, "boot");

    Address pc = ip;
    auto emit = [&](Ordinal word) {
        core.store<Ordinal>(pc, word);
        pc += 4;
    };
    auto stringOp = [&](Ordinal opcode, Ordinal a, Ordinal b, Ordinal length) {
        // Load g0, g1 and g2 via two-word LDA instructions, then run one REG op.
        emit(0x8c80'3000); emit(a);
        emit(0x8c88'3000); emit(b);
        emit(0x8c90'3000); emit(length);
        emit(reg(opcode, 18, 16, 17));
        for (int i = 0; i < 4; ++i) core.cycle();
    };
    constexpr Address a = 0x10001, b = 0x20003;
    constexpr Ordinal pattern = 0xff80'0041;
    for (Ordinal n = 0; n < 4; ++n) {
        core.store<Ordinal>(a + 64, 0);
        stringOp(0x617, a, pattern, 64 + n); // FILL
        check(core.load<Ordinal>(a) == pattern, "unaligned pattern");
        check(core.load<Ordinal>(a + 64) == (pattern & ((1u << (8 * n)) - 1)), "fill tail");
    }
    stringOp(0x605, a + 3, a, 67); // MOVSTR, reverse overlap
    check(core.load<Ordinal>(a + 3) == pattern, "MOVSTR overlap");
    check(core.load<ByteOrdinal>(a + 69) == 0x80, "MOVSTR tail");
    stringOp(0x604, b, a + 3, 67); // MOVQSTR, separate ranges
    check(core.load<Ordinal>(b + 60) == pattern, "MOVQSTR non-overlap");
    core.store<ByteOrdinal>(b + 66, 0x7f);
    stringOp(0x603, b, a + 3, 67); // CMPSTR must compare past embedded zero bytes.
    emit(0x2498'0000); // testl g3
    emit(0x9298'0800); // st g3, 0x800
    core.cycle();
    core.cycle();
    check(core.load<Ordinal>(0x800) == 1, "CMPSTR unsigned result");
    stringOp(0x604, b + 1, b, 66); // MOVQSTR propagates in forward order.
    check(core.load<Ordinal>(b + 63) == 0x4141'4141, "MOVQSTR forward overlap");
}
