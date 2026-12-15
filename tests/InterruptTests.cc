// Instruction-boundary IRQ tests using the simulator's public interface.
#include "Core.h"
#include <iostream>
#include <sstream>
#include <string>

namespace {
constexpr Ordinal ip = 0x100, handler = 0x200;
constexpr Ordinal sat = 0x1000, prcb = 0x1100, table = 0x701, stack = 0x3000;
constexpr Ordinal console = 0xfe00'0008;

void put(Address address, Ordinal word) {
    char bytes[4];
    for (unsigned i = 0; i < 4; ++i) {
        bytes[i] = static_cast<char>(word >> (8 * i));
    }
    installToMainMemory(address, bytes, sizeof(bytes));
}

void run(Core& core, unsigned count, bool batch) {
    if (batch) {
        core.runFor(count);
    } else {
        for (unsigned i = 0; i < count; ++i) core.cycle();
    }
}

bool check(bool batch) {
    Core core{};
    core.begin();
    clearMainMemory(0, 0x4000);
    put(0, sat);
    put(4, prcb);
    put(12, ip);
    put(28, 0u - (sat + prcb + ip));
    put(prcb + 20, console);
    put(prcb + 24, stack);
    put(ip, 0x0800'0000); // b .
    if (core.start() != BootResult::Success) return false;

    // While the priority word is mapped to the console, each retiring
    // instruction must consume exactly one byte, even if it reads zero.
    std::istringstream input(std::string(8, '\0'));
    auto* oldInput = std::cin.rdbuf(input.rdbuf());
    run(core, 0, batch);
    run(core, 3, batch);
    const auto firstPolls = input.tellg();

    // The first instruction still polls the console. The store must switch
    // the poll to an unaligned RAM table immediately, inside the same batch.
    put(ip, 0x8c80'0000 | table);                 // lda table, g0
    put(ip + 4, 0x9280'3000);                     // st g0, PRCB + 20
    put(ip + 8, prcb + 20);
    put(ip + 12, 0x0800'0000);                    // b .
    run(core, 3, batch);
    std::cin.rdbuf(oldInput);
    if (firstPolls != 3 || input.tellg() != 4) return false;

    constexpr Address resume = ip + 12;
    put(table + 32, 1u << 24);                 // vector 248
    put(table + 36 + (248 - 8) * 4, handler);
    put(resume, 0x8c80'0080);                     // lda 128, g0
    put(resume + 4, 0x8280'0000 | (table + 3));   // stob g0, pending priorities + 3
    put(resume + 8, 0x8280'3000);                 // must be preempted before this store
    put(resume + 12, console);
    put(handler, 0x8c80'0000 | 'I');          // lda 'I', g0
    put(handler + 4, 0x8280'3000);            // stob g0, console
    put(handler + 8, console);
    put(handler + 12, 0x0800'0000);           // b .

    std::ostringstream output;
    auto* oldOutput = std::cout.rdbuf(output.rdbuf());
    run(core, 4, batch);
    std::cout.rdbuf(oldOutput);
    return output.str() == "I";
}
}

int main() {
    if (!check(false) || !check(true)) {
        std::cerr << "Interrupt poll timing or MMIO access count changed\n";
        return 1;
    }
    return 0;
}
