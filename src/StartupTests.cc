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
//
// Created by jwscoggins on 6/8/23.
//
#include "Types.h"
#include "Core.h"
#include "BinaryOperations.h"
#include <stdexcept>

bool
Core::performSelfTest() noexcept {
    auto clearRegisters = [this]() {
        for (int i = 0; i < 32; ++i) {
            getGPR(i).clear();
        }
    };
    // test different instructions to see if they are working correctly
    auto testRegisters = [this]() {
        for (int i = 0; i < 32; ++i) {
            auto& temporary = getGPR(i);
            auto randomValue = static_cast<Ordinal>(random());
            auto randomInteger = static_cast<Integer>(random());
            temporary.template setValue<Ordinal>(randomValue);
            if (temporary.template getValue<Ordinal>() != randomValue) {
                return false;
            }
            temporary.template setValue<Integer>(randomInteger);
            if (temporary.template getValue<Integer>() != randomInteger) {
                return false;
            }
        }
        return true;
    };
    // test move operations
    // first mov
    auto testMoveOperations = [this]() {
        auto& g0 = getGPR(GlobalRegisterBase + 0);
        auto& g1 = getGPR(GlobalRegisterBase + 1);
        auto randomSourceValue = static_cast<Ordinal>(random());
        g0.template setValue<Ordinal>(randomSourceValue);
        g1.template setValue<Ordinal>(0xFFFF'FFFF);
        g1.template setValue<Ordinal>(g0.template getValue<Ordinal>());
        if (g1.template getValue<Ordinal>() != g0.template getValue<Ordinal>()) {
            return false;
        }
        auto randomSourceValue2 = static_cast<Ordinal>(random());
        auto& gl0 = getGPR(GlobalRegisterBase + 0, TreatAsLongRegister{});
        auto& gl1 = getGPR(GlobalRegisterBase + 2, TreatAsLongRegister{});
        gl0[0] = randomSourceValue;
        gl0[1] = randomSourceValue2;
        if (static_cast<Ordinal>(gl0[0]) != randomSourceValue) {
            return false;
        }
        if (static_cast<Ordinal>(gl0[1]) != randomSourceValue2) {
            return false;
        }
        gl1 = gl0;
        if (static_cast<Ordinal>(gl1[0]) != randomSourceValue) {
            return false;
        }
        if (static_cast<Ordinal>(gl1[1]) != randomSourceValue2) {
            return false;
        }
        return true;
    };
    auto testScanbyteOperation = [this]() {
        auto scanbyte_reference = [](Ordinal src1, Ordinal src2) noexcept {
            return ((src1 & 0x000000FF) == (src2 & 0x000000FF)) ||
                   ((src1 & 0x0000FF00) == (src2 & 0x0000FF00)) ||
                   ((src1 & 0x00FF0000) == (src2 & 0x00FF0000)) ||
                   ((src1 & 0xFF000000) == (src2 & 0xFF000000));
        };
        auto exec = [this, scanbyte_reference](Ordinal a0, Ordinal a1) noexcept {
            ac_.arith.conditionCode = 0;
            auto r0 = scanbyte_reference(a0, a1);
            scanbyte(a0, a1);
            switch(ac_.getConditionCode()) {
                case 0b000:
                    return !r0;
                case 0b010:
                    return r0;
                default: // we got something else
                    return false;
            }
        };
        auto rand0 = static_cast<Ordinal>(random());
        return exec(0, 0) &&
               exec(0x11AB1100, 0x00AB0011) &&
               exec(0x00AB0011, 0x11AB1100) &&
               exec(rand0, rand0) &&
               exec(random(), random()) &&
               exec(0xFFFF'FFFF, 0xFFFF'FF00) &&
               exec(0x01010101, 0x02020202) &&
               exec(0, random()) &&
               exec(random(), 0);

    };
    auto testCompares = [this]() {
        auto compareReference = [](auto src1, auto src2) {
            if (src1 < src2) {
                return 0b100;
            } else if (src1 == src2) {
                return 0b010;
            } else {
                // src1 > src2
                return 0b001;
            }
        };
        auto execOrdinal = [this, op = compareReference](auto a0, auto a1) noexcept {
            ac_.arith.conditionCode = 0;
            auto r0 = op(a0, a1);
            cmpo(a0, a1);
            return ac_.getConditionCode() == r0;
        };
        auto execInteger = [this, op = compareReference](Integer a0, Integer a1) noexcept {
            ac_.arith.conditionCode = 0;
            auto r0 = op(a0, a1);
            cmpi(a0, a1);
            return ac_.getConditionCode() == r0;
        };
        auto testEqualityOrd = static_cast<Ordinal>(random());
        auto testEqualityInt = static_cast<Integer>(random());
        return execOrdinal(static_cast<Ordinal>(random()), static_cast<Ordinal>(random())) &&
               execInteger(static_cast<Integer>(random()), static_cast<Integer>(random())) &&
               execOrdinal(testEqualityOrd, testEqualityOrd) &&
               execInteger(testEqualityInt, testEqualityInt) &&
               execOrdinal(0, 0) &&
               execInteger(0, 0);

    };
    auto makeGenericOperation = [this](auto maker, auto doIt, auto converter, auto name, auto genSrc1, auto genSrc2) {
        return [this, maker, doIt, converter, genSrc1, genSrc2, name](ByteOrdinal gpr0 = random() & 0b11111,
                                                                ByteOrdinal gpr1 = random() & 0b11111,
                                                                ByteOrdinal gpr2 = random() & 0b11111) -> bool {
            // The two generators may require different values (e.g. INT_MIN / -1).
            // Don't overwrite the first input if both random draws picked the same GPR.
            if (gpr0 == gpr1) {
                gpr1 = (gpr1 + 1) & 0b11111;
            }
            auto rs0 = converter(genSrc1());
            auto rs1 = converter(genSrc2());
            auto& src1 = getGPR(gpr0);
            src1 = rs0;
            auto& src2 = getGPR(gpr1);
            src2 = rs1;
            auto& dest = getGPR(gpr2);
            auto rs2 = maker(converter(src1), converter(src2), converter(dest));
            doIt(dest, converter(src1), converter(src2));
            if (converter(dest) != rs2) {
                throw std::runtime_error(name);
            }
            return true;
        };
    };
    auto genericIntegerOperation = [makeGenericOperation](auto maker, auto doIt, auto name, auto genSrc1, auto genSrc2) {
        return makeGenericOperation(maker, doIt, [](auto value) { return static_cast<Integer>(value); }, name, genSrc1, genSrc2);
    };
    auto genericOrdinalOperation = [makeGenericOperation](auto maker, auto doIt, auto name, auto genSrc1, auto genSrc2) {
        return makeGenericOperation(maker, doIt, [](auto value) { return static_cast<Ordinal>(value); }, name, genSrc1, genSrc2);
    };
    auto makeIntegerOperation = [genericIntegerOperation](auto maker, auto doIt, auto name) {
        return genericIntegerOperation(maker, doIt, name, doRandom, doRandom);
    };
    auto makeOrdinalOperation = [genericOrdinalOperation](auto maker, auto doIt, auto name) {
        return genericOrdinalOperation(maker, doIt, name, doRandom, doRandom);
    };
    // doRandom only gives 31 bits, so it never produces a negative value
    auto doRandomFull = []() {
        return static_cast<Ordinal>((static_cast<Ordinal>(rand()) << 17) ^ (static_cast<Ordinal>(rand()) << 1) ^ (rand() & 1));
    };
    auto doRandomFullDisallow0 = [doRandomFull]() {
        while (true) {
            if (auto r = doRandomFull(); r != 0) {
                return r;
            }
        }
    };
    // counts from 0 to 39 go through the in range and out of range cases evenly
    auto doRandomCount = []() { return static_cast<Integer>(rand() % 40); };
    auto testScanbitOperations = [this, doRandomFull]() {
        // scanbit finds the most significant set bit, spanbit the most significant clear bit
        auto exec = [this](Ordinal value) noexcept {
            auto& dest = getGPR(GlobalRegisterBase + 0);
            auto check = [this, &dest, value](bool span) noexcept {
                auto searched = span ? ~value : value;
                ac_.arith.conditionCode = 0b101;
                if (span) {
                    spanbit(dest, value);
                } else {
                    scanbit(dest, value);
                }
                if (searched == 0) {
                    return static_cast<Ordinal>(dest) == 0xFFFF'FFFF && ac_.getConditionCode() == 0b000;
                }
                Ordinal expected = 0;
                for (Ordinal i = 0; i < 32; ++i) {
                    if ((searched >> i) & 1) {
                        expected = i;
                    }
                }
                return static_cast<Ordinal>(dest) == expected && ac_.getConditionCode() == 0b010;
            };
            return check(false) && check(true);
        };
        return exec(0) && exec(0xFFFF'FFFF) && exec(1) && exec(0x8000'0000) && exec(0x8000'0001) &&
               exec(0x0000'F000) && exec(0x7FFF'FFFF) && exec(doRandomFull()) && exec(doRandomFull()) && exec(doRandomFull());
    };
    auto testChkbitOperation = [this, doRandomFull]() {
        auto exec = [this](Ordinal bitpos, Ordinal value) noexcept {
            ac_.arith.conditionCode = 0b101;
            chkbit(bitpos, value);
            // only the low five bits of the position count
            auto set = ((static_cast<uint64_t>(value) >> (bitpos % 32)) & 1) != 0;
            return ac_.getConditionCode() == (set ? 0b010 : 0b000);
        };
        auto value = doRandomFull();
        return exec(0, 1) && exec(0, 0) && exec(1, 1) && exec(31, 0x8000'0000) && exec(31, 0x7FFF'FFFF) &&
               exec(32, 1) && exec(33, 2) && exec(255, 0x8000'0000) && exec(256, 1) && exec(0xFFFF'FFFF, 0x8000'0000) &&
               exec(doRandomFull(), value) && exec(doRandomFull(), ~value) && exec(doRandomFull(), doRandomFull());
    };
    auto testSubcOperation = [this, doRandomFull]() {
        auto exec = [this](Ordinal src1, Ordinal src2, bool carryIn) noexcept {
            auto& dest = getGPR(GlobalRegisterBase + 0);
            ac_.arith.conditionCode = carryIn ? 0b010 : 0b000;
            subc(dest, src1, src2);
            auto expected = static_cast<Ordinal>(src2 - src1 - 1 + (carryIn ? 1 : 0));
            // no borrow means carry
            auto carryOut = src2 > src1 || (carryIn && src2 == src1);
            auto overflow = ((src2 >> 31) != (src1 >> 31)) && ((expected >> 31) != (src2 >> 31));
            return static_cast<Ordinal>(dest) == expected &&
                   ac_.getConditionCode() == ((carryOut ? 0b010 : 0) | (overflow ? 0b001 : 0));
        };
        auto exec2 = [exec](Ordinal src1, Ordinal src2) noexcept { return exec(src1, src2, false) && exec(src1, src2, true); };
        return exec2(0, 0) && exec2(1, 0) && exec2(0, 1) && exec2(5, 5) && exec2(0x8000'0000, 0x7FFF'FFFF) &&
               exec2(0x7FFF'FFFF, 0x8000'0000) && exec2(0xFFFF'FFFF, 0) && exec2(0, 0xFFFF'FFFF) &&
               exec2(doRandomFull(), doRandomFull()) && exec2(doRandomFull(), doRandomFull()) && exec2(doRandomFull(), doRandomFull());
    };
    auto testExtractOperation = [this, doRandomFull]() {
        auto exec = [this](Ordinal bitpos, Ordinal len, Ordinal value) noexcept {
            auto& dest = getGPR(GlobalRegisterBase + 0);
            dest.setValue<Ordinal>(value);
            extract(dest, bitpos, len);
            // 64 bit arithmetic makes shifts by 32 and more well defined
            auto shifted = static_cast<uint64_t>(value) >> std::min<Ordinal>(bitpos, 32);
            auto mask = (uint64_t{1} << std::min<Ordinal>(len, 32)) - 1;
            return static_cast<Ordinal>(dest) == static_cast<Ordinal>(shifted & mask);
        };
        constexpr Ordinal edges[] { 0, 1, 31, 32, 33, 255, 256, 0xFFFF'FFFF };
        for (auto bitpos : edges) {
            for (auto len : edges) {
                if (!exec(bitpos, len, 0xB3F6'9794) || !exec(bitpos, len, 0xFFFF'FFFF) || !exec(bitpos, len, doRandomFull())) {
                    return false;
                }
            }
        }
        return exec(doRandomFull() % 40, doRandomFull() % 40, doRandomFull());
    };
    auto runTest = [clearRegisters](auto fn) {
        return makeTestRunner(fn, clearRegisters, clearRegisters);
    };
    return runTestCases(runTest,
                        testMoveOperations,
                        testRegisters,
                        testScanbyteOperation,
                        testCompares,
                        testScanbitOperations,
                        testChkbitOperation,
                        testSubcOperation,
                        testExtractOperation,
                        (makeOrdinalOperation([this](Ordinal bitpos, Ordinal src, Ordinal) {
                                                  // implement it separately for comparison purposes
                                                  ac_.arith.conditionCode = random() & 0b111;
                                                  if ((ac_.getConditionCode() & 0b010) == 0) {
                                                      return src & (~computeBitPosition(bitpos & 0b11111));
                                                  } else {
                                                      return src | computeBitPosition(bitpos & 0b11111);
                                                  }
                                              },
                                              [this](auto& dest, auto src1, auto src2) { alterbit(dest, src1, src2); },
                                              "alterbit")),
                        (makeIntegerOperation([](Integer src1, Integer src2, Integer) { return src2 + src1; },
                                              [this](auto& dest, auto src1, auto src2) { addi(dest, src1, src2); },
                                              "addi")),
                        (makeOrdinalOperation([](Ordinal src1, Ordinal src2, Ordinal) { return src2 + src1; },
                                              [this](auto& dest, auto src1, auto src2) { addo(dest, src1, src2); },
                                              ("addo"))),
                        (makeIntegerOperation([](Integer src1, Integer src2, Integer) { return src2 - src1; },
                                              [this](auto& dest, auto src1, auto src2) { subi(dest, src1, src2); },
                                              ("subi"))),
                        (makeOrdinalOperation([](Ordinal src1, Ordinal src2, Ordinal) { return src2 - src1; },
                                              [this](auto& dest, auto src1, auto src2) { subo(dest, src1, src2); },
                                              ("subo"))),
                        (genericIntegerOperation([](Integer src1, Integer src2, Integer) { return src2 / src1; },
                                                 [this](auto& dest, auto src1, auto src2) { divi(dest, src1, src2); },
                                                 ("divi"),
                                                 doRandomDisallow0, doRandom)),
                        // INT_MIN / -1 must not trap the host
                        (genericIntegerOperation([](Integer, Integer src2, Integer) { return static_cast<Integer>(0u - static_cast<Ordinal>(src2)); },
                                                 [this](auto& dest, auto src1, auto src2) { divi(dest, src1, src2); },
                                                 ("divi INT_MIN / -1"),
                                                 []() { return -1; }, []() { return static_cast<Integer>(0x8000'0000u); })),
                        (genericIntegerOperation([](Integer, Integer, Integer) { return 0; },
                                                 [this](auto& dest, auto src1, auto src2) { remi(dest, src1, src2); },
                                                 ("remi INT_MIN % -1"),
                                                 []() { return -1; }, []() { return static_cast<Integer>(0x8000'0000u); })),
                        (genericIntegerOperation([](Integer, Integer, Integer) { return 0; },
                                                 [this](auto& dest, auto src1, auto src2) { modi(dest, src1, src2); },
                                                 ("modi INT_MIN mod -1"),
                                                 []() { return -1; }, []() { return static_cast<Integer>(0x8000'0000u); })),
                        (genericIntegerOperation([](Integer src1, Integer src2, Integer) {
                                                     int64_t denominator = src1, numerator = src2;
                                                     int64_t result = numerator % denominator;
                                                     if (result != 0 && ((numerator < 0) != (denominator < 0))) {
                                                         result += denominator;
                                                     }
                                                     return static_cast<Integer>(result);
                                                 },
                                                 [this](auto& dest, auto src1, auto src2) { modi(dest, src1, src2); },
                                                 ("modi"),
                                                 doRandomFullDisallow0, doRandomFull)),
                        (genericOrdinalOperation([](Ordinal src1, Ordinal src2, Ordinal) { return src2 / src1; },
                                                 [this](auto& dest, auto src1, auto src2) { divo(dest, src1, src2); },
                                                 ("divo"),
                                                 doRandomDisallow0, doRandom)),
                        (genericIntegerOperation([](Integer src1, Integer src2, Integer) { return src2 % src1; },
                                                 [this](auto& dest, auto src1, auto src2) { remi(dest, src1, src2); },
                                                 ("remi"),
                                                 doRandomDisallow0, doRandom)),
                        (genericOrdinalOperation([](Ordinal src1, Ordinal src2, Ordinal) { return src2 % src1; },
                                                 [this](auto& dest, auto src1, auto src2) { remo(dest, src1, src2); },
                                                 ("remo"),
                                                 doRandomDisallow0, doRandom)),
                        (makeOrdinalOperation([](Ordinal src1, Ordinal src2, Ordinal) { return src2 | (~src1); },
                                              [this](auto& dest, auto src1, auto src2) { ornot(dest, src1, src2); },
                                              ("ornot"))),
                        (makeOrdinalOperation([](Ordinal src1, Ordinal src2, Ordinal) { return (~src2) | src1; },
                                              [this](auto& dest, auto src1, auto src2) { notor(dest, src1, src2); },
                                              ("notor"))),
                        (makeOrdinalOperation([](Ordinal src1, Ordinal src2, Ordinal) { return src2 & (~src1); },
                                              [this](auto& dest, auto src1, auto src2) { andnot(dest, src1, src2); },
                                              ("andnot"))),
                        (makeOrdinalOperation([](Ordinal src1, Ordinal src2, Ordinal) { return (~src2) & src1; },
                                              [this](auto& dest, auto src1, auto src2) { notand(dest, src1, src2); },
                                              ("notand"))),
                        (makeOrdinalOperation([](Ordinal src1, Ordinal src2, Ordinal) { return ~(src2 & src1); },
                                              [this](auto& dest, auto src1, auto src2) { nand(dest, src1, src2); },
                                              ("nand"))),
                        (makeOrdinalOperation([](Ordinal src1, Ordinal src2, Ordinal) { return ~(src2 | src1); },
                                              [this](auto& dest, auto src1, auto src2) { nor(dest, src1, src2); },
                                              ("nor"))),
                        (makeOrdinalOperation([](Ordinal src1, Ordinal src2, Ordinal) { return (src2 | src1); },
                                              [this](auto& dest, auto src1, auto src2) { microcodedBitwiseOperation<OrOperation>(dest, src1, src2); },
                                              ("or"))),
                        (makeOrdinalOperation([](Ordinal src1, Ordinal src2, Ordinal) { return (src2 & src1); },
                                              [this](auto& dest, auto src1, auto src2) { microcodedBitwiseOperation<AndOperation>(dest, src1, src2); },
                                              ("and"))),
                        (makeOrdinalOperation([](Ordinal src1, Ordinal src2, Ordinal) { return (src2 ^ src1); },
                                              [this](auto& dest, auto src1, auto src2) { microcodedBitwiseOperation<XorOperation>(dest, src1, src2); },
                                              ("xor"))),
                        (makeOrdinalOperation([](Ordinal src1, Ordinal src2, Ordinal) { return ~(src2 ^ src1); },
                                              [this](auto& dest, auto src1, auto src2) { xnor(dest, src1, src2); },
                                              ("xnor"))),
                        (makeOrdinalOperation([](Ordinal src1, Ordinal src2, Ordinal) { return rotateOperation(src2, src1); },
                                              [this](auto& dest, auto src1, auto src2) { rotate(dest, src1, src2); },
                                              ("rotate"))),
                        (genericIntegerOperation([](Integer src1, Integer src2, Integer) { return src2 >> std::min<Ordinal>(static_cast<Ordinal>(src1), 31); },
                                                 [this](auto& dest, auto src1, auto src2) { shri(dest, src1, src2); },
                                                 ("shri"),
                                                 doRandomFull, doRandomFull)),
                        (genericIntegerOperation([](Integer src1, Integer src2, Integer) { return src2 >> std::min<Ordinal>(static_cast<Ordinal>(src1), 31); },
                                                 [this](auto& dest, auto src1, auto src2) { shri(dest, src1, src2); },
                                                 ("shri small counts"),
                                                 doRandomCount, doRandomFull)),
                        (genericIntegerOperation([](Integer src1, Integer src2, Integer) -> Integer {
                                                     auto count = static_cast<Ordinal>(src1);
                                                     if (count >= 32) {
                                                         return 0;
                                                     }
                                                     // round toward zero by working on the magnitude
                                                     Ordinal magnitude = src2 < 0 ? 0u - static_cast<Ordinal>(src2) : static_cast<Ordinal>(src2);
                                                     Ordinal quotient = magnitude >> count;
                                                     return static_cast<Integer>(src2 < 0 ? 0u - quotient : quotient);
                                                 },
                                                 [this](auto& dest, auto src1, auto src2) { shrdi(dest, src1, src2); },
                                                 ("shrdi"),
                                                 doRandomCount, doRandomFull)),
                        (genericIntegerOperation([](Integer, Integer, Integer) { return -1; },
                                                 [this](auto& dest, auto src1, auto src2) { shrdi(dest, src1, src2); },
                                                 ("shrdi INT_MIN by 31"),
                                                 []() { return 31; }, []() { return static_cast<Integer>(0x8000'0000u); })),
                        (makeOrdinalOperation([](Ordinal src1, Ordinal src2, Ordinal) { return src1 < 32 ? (src2 << src1) : 0; },
                                              [this](auto& dest, auto src1, auto src2) { shlo(dest, src1, src2); },
                                              ("shlo"))),
                        (makeOrdinalOperation([](Ordinal src1, Ordinal src2, Ordinal) { return src1 < 32 ? (src2 >> src1) : 0; },
                                              [this](auto& dest, auto src1, auto src2) { shro(dest, src1, src2); },
                                              ("shro"))),
                        (makeIntegerOperation([](Integer src1, Integer src2, Integer) { return (src2 << src1); },
                                              [this](auto& dest, auto src1, auto src2) { shli(dest, src1, src2); },
                                              ("shli"))),
                        (makeIntegerOperation([](Integer src1, Integer src2, Integer) { return src2 * src1; },
                                              [this](auto& dest, auto src1, auto src2) { muli(dest, src1, src2); },
                                              ("muli"))),
                        (makeOrdinalOperation([](Ordinal src1, Ordinal src2, Ordinal) { return src2 * src1; },
                                              [this](auto& dest, auto src1, auto src2) { mulo(dest, src1, src2); },
                                              ("mulo"))),
                        (makeOrdinalOperation([](Ordinal src1, Ordinal src2, Ordinal dest) { return ::modify(src1, src2, dest); },
                                              [this](auto& dest, auto src1, auto src2) { modify(dest, src1, src2); },
                                              ("modify"))),
                        (makeOrdinalOperation([](Ordinal bitpos, Ordinal src, Ordinal) { return (src & (~(computeBitPosition(bitpos)))); },
                                              [this](auto& dest, auto src1, auto src2) { clrbit(dest, src1, src2); },
                                              "clrbit")),
                        (makeOrdinalOperation([](Ordinal bitpos, Ordinal src, Ordinal) { return (src | ((computeBitPosition(bitpos)))); },
                                              [this](auto& dest, auto src1, auto src2) { setbit(dest, src1, src2); },
                                              "setbit"))
    ) && runNonPortableSelfTests();
}
