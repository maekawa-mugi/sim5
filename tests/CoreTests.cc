// Execute short, self-contained i960 programs without a cross assembler.
#include "Core.h"
#include <cstdio>
#include <cstdlib>

namespace {
using Op = RawOpcodes;
constexpr Address ip = 0x100, sat = 0x1000, prcb = 0x1100, table = 0x1200;
constexpr Address out = 0x800;

void check(bool ok, const char* label) {
    if (!ok) {
        std::fprintf(stderr, "Core test failed: %s\n", label);
        std::exit(EXIT_FAILURE);
    }
}

class TestCore : public Core {
public:
    using Core::load;
    using Core::store;

    void boot() {
        begin();
        clearMainMemory(0, 0x4000);
        store<Ordinal>(0, sat);
        store<Ordinal>(4, prcb);
        store<Ordinal>(12, ip);
        store<Ordinal>(28, 0u - (sat + prcb + ip));
        store<Ordinal>(prcb + 20, table);
        store<Ordinal>(prcb + 24, 0x3000);
        check(start() == BootResult::Success, "boot");
    }
};

constexpr Ordinal op(Op code, Ordinal dest, Ordinal rest = 0) {
    return static_cast<Ordinal>(code) | (dest << 19) | rest;
}

void testRegisters() {
    TestCore core{};
    core.boot();
    Address pc = ip;
    auto step = [&](Ordinal word) {
        core.store<Ordinal>(pc, word);
        pc += 4;
        core.cycle();
    };
    auto loadImmediate = [&](Ordinal dest, Ordinal value) {
        core.store<Ordinal>(pc + 4, value);
        step(op(Op::lda, dest, 0x3000)); // MEMB, absolute displacement
        pc += 4;
    };
    auto expect = [&](Ordinal reg, Ordinal expected, const char* test) {
        step(op(Op::st, reg, out));
        check(core.load<Ordinal>(out) == expected, test);
    };

    loadImmediate(16, 0xffff'fff0);
    step(op(Op::lda, 17, (16 << 14) | 0x2000 | 0x20)); // MEMA, base + offset
    expect(17, 0x10, "address wraparound");
    loadImmediate(18, 0x8000'0001);
    loadImmediate(19, 0xff00'0102);
    step(op(Op::movq, 4, 16)); // global to local
    step(op(Op::movq, 4, 4));  // same source and destination
    expect(4, 0xffff'fff0, "MOVQ low");
    expect(7, 0xff00'0102, "MOVQ high");
    step(op(Op::lda, 23, 42));
    step(op(Op::movt, 20, 4));
    expect(21, 0x10, "MOVT middle");
    expect(22, 0x8000'0001, "MOVT high");
    expect(23, 42, "MOVT preserves fourth register");
    constexpr Ordinal literal = 1 << 11;
    step(op(Op::movt, 20, literal | 13));
    expect(20, 13, "MOVT literal");
    expect(22, 0, "MOVT zero extension");
    expect(23, 42, "MOVT literal preserves fourth register");
    step(op(Op::movq, 20, literal | 27));
    expect(20, 27, "MOVQ literal");
    expect(23, 0, "MOVQ zero extension");
    step(op(Op::scanbit, 20, 18));
    expect(20, 31, "SCANBIT highest bit");
    step(op(Op::spanbit, 20, 16));
    expect(20, 3, "SPANBIT highest clear bit");
    step(op(Op::scanbit, 20, 23));
    expect(20, 0xffff'ffff, "SCANBIT miss");
    step(op(Op::testno, 20));
    expect(20, 1, "SCANBIT miss CC");
    step(op(Op::setbit, 20, (23 << 14) | 18));
    expect(20, 2, "SETBIT modulo 32");
}

void testInstructionFetch() {
    TestCore core{};
    core.boot();
    core.store<Ordinal>(ip, op(Op::lda, 16, 0x3000));
    core.store<Ordinal>(ip + 4, op(Op::lda, 17, 42));
    core.store<Ordinal>(ip + 8, op(Op::st, 16, ip + 12)); // rewrite next instruction
    core.store<Ordinal>(ip + 12, op(Op::lda, 17, 0));
    core.store<Ordinal>(ip + 16, op(Op::st, 17, out));
    core.runFor(4);
    check(core.load<Ordinal>(out) == 42, "self-modifying code inside runFor");
}

void testWindows() {
    TestCore core{};
    core.boot();
    // More live frames than physical windows. Each caller must see its
    // original r3 after the callee used the same local register number.
    constexpr unsigned depth = 16;
    for (unsigned i = 0; i < depth; ++i) {
        const Address address = ip + 16 * i;
        core.store<Ordinal>(address, op(Op::lda, 3, 100 + i));
        core.store<Ordinal>(address + 4, i + 1 < depth ?
            static_cast<Ordinal>(Op::call) | 12 : op(Op::lda, 4, 1));
        core.store<Ordinal>(address + 8, op(Op::st, 3, out + 4 * i));
        core.store<Ordinal>(address + 12, static_cast<Ordinal>(i ? Op::ret : Op::b));
    }
    for (unsigned i = 0; i < 4 * depth - 1; ++i) core.cycle();
    for (unsigned i = 0; i < depth; ++i) {
        check(core.load<Ordinal>(out + 4 * i) == 100 + i, "register spill or restore");
    }
}
}

int main() {
    testRegisters();
    testInstructionFetch();
    testWindows();
}
