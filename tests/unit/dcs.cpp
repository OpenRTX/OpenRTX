/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdint>
#include <set>

#include "core/dcs.h"

static constexpr uint32_t WORD_MASK = 0x7FFFFF;
static constexpr uint32_t GOLAY_POLY = 0xC75;

/*
 * Reference Golay(23,12) encoder written as a plain polynomial division of the
 * 12 data bits, most significant first, so it does not share anything with the
 * shift register form used by the driver. The word is [check bits, data].
 */
static uint32_t referenceGolay(uint16_t data)
{
    uint32_t rem = static_cast<uint32_t>(data) << 11;

    for (int bit = 22; bit >= 11; bit--) {
        if (rem & (1u << bit))
            rem ^= GOLAY_POLY << (bit - 11);
    }

    return (rem << 12) | data;
}

static uint32_t encode(uint16_t code, bool inverted)
{
    uint32_t word = 0;

    REQUIRE(dcs_encode(code, inverted, &word) == 0);
    return word;
}

static uint32_t rotate(uint32_t word, int n)
{
    return ((word << n) | (word >> (23 - n))) & WORD_MASK;
}

static std::set<uint32_t> allCodewords()
{
    std::set<uint32_t> words;

    for (uint32_t data = 0; data < 4096; data++)
        words.insert(referenceGolay(data));

    return words;
}

TEST_CASE("DCS code table", "[dcs]")
{
    SECTION("holds the 83 standard codes, ascending and unique")
    {
        REQUIRE(DCS_CODE_NUM == 83);
        REQUIRE(std::is_sorted(dcs_code, dcs_code + DCS_CODE_NUM));

        std::set<uint16_t> unique(dcs_code, dcs_code + DCS_CODE_NUM);
        REQUIRE(unique.size() == DCS_CODE_NUM);
    }

    SECTION("uses nine bit codes written with octal digits 0 to 7")
    {
        for (uint16_t code : dcs_code) {
            REQUIRE(code <= 0777);
            REQUIRE(code >= 0023);
        }
    }

    SECTION("has the first and last entries of the standard")
    {
        REQUIRE(dcs_code[0] == 0023);
        REQUIRE(dcs_code[DCS_CODE_NUM - 1] == 0754);
    }
}

TEST_CASE("DCS word of a code", "[dcs]")
{
    /*
     * Words worked out with two independent implementations (Hank Wallace's
     * golay() in the OpenGD77 DCS branch and the UV-K5 custom firmware's
     * dcs.c), which agree on all 83 codes.
     */
    SECTION("matches the known words")
    {
        REQUIRE(encode(0023, false) == 0x763813);
        REQUIRE(encode(0025, false) == 0x6B7815);
        REQUIRE(encode(0026, false) == 0x65D816);
        REQUIRE(encode(0031, false) == 0x51F819);
        REQUIRE(encode(0032, false) == 0x5F581A);
        REQUIRE(encode(0732, false) == 0x10E9DA);
        REQUIRE(encode(0754, false) == 0x20F9EC);
    }

    SECTION("carries the code and the fixed bits 100 in its low 12 bits")
    {
        for (uint16_t code : dcs_code)
            REQUIRE((encode(code, false) & 0xFFF) == (0x800u | code));
    }

    SECTION("equals the reference polynomial division")
    {
        for (uint16_t code = 0; code < 512; code++)
            REQUIRE(encode(code, false) == referenceGolay(0x800 | code));
    }

    SECTION("fits in 23 bits")
    {
        for (uint16_t code : dcs_code) {
            REQUIRE((encode(code, false) & ~WORD_MASK) == 0);
            REQUIRE((encode(code, true) & ~WORD_MASK) == 0);
        }
    }
}

TEST_CASE("DCS inverted word", "[dcs]")
{
    SECTION("is the complement of all 23 bits")
    {
        for (uint16_t code : dcs_code) {
            REQUIRE(encode(code, true) == (encode(code, false) ^ WORD_MASK));
        }

        REQUIRE(encode(0023, true) == 0x09C7EC);
        REQUIRE(encode(0754, true) == 0x5F0613);
    }

    /*
     * The words are continuous with no sync: a receiver locks to the right
     * bit of the repeating word, so a rotation of the word is the same signal.
     * Tables of DCS codes pair each code with the code a radio of the opposite
     * polarity decodes it as, for example D023N and D047I (WAVECOM DCS SELCAL
     * code table, https://cartoonman.github.io/WAVECOM/wavecomhtm/dcsselcal.htm).
     */
    SECTION("is read as the paired code by a receiver of the other polarity")
    {
        struct pair {
            uint16_t normal;
            uint16_t inverse;
        };
        static constexpr std::array<pair, 6> PAIRS = { {
            { 0023, 0047 },
            { 0025, 0244 },
            { 0026, 0464 },
            { 0031, 0627 },
            { 0032, 0051 },
            { 0754, 0116 },
        } };

        for (const pair &p : PAIRS) {
            uint32_t inverted = encode(p.normal, true);
            uint32_t expected = encode(p.inverse, false);
            bool found = false;

            for (int n = 0; n < 23; n++)
                found = found || (rotate(inverted, n) == expected);

            REQUIRE(found);
        }
    }

    SECTION("is never the normal word of the same code")
    {
        for (uint16_t code : dcs_code)
            REQUIRE(encode(code, true) != encode(code, false));
    }
}

TEST_CASE("DCS words are Golay(23,12) codewords", "[dcs]")
{
    const std::set<uint32_t> codewords = allCodewords();

    SECTION("the code has 4096 words and minimum distance 7")
    {
        REQUIRE(codewords.size() == 4096);

        int minWeight = 23;
        for (uint32_t word : codewords) {
            if (word != 0)
                minWeight = std::min(minWeight, __builtin_popcount(word));
        }

        REQUIRE(minWeight == 7);
    }

    SECTION("every word, normal or inverted, is a codeword in every rotation")
    {
        for (uint16_t code : dcs_code) {
            for (bool inverted : { false, true }) {
                uint32_t word = encode(code, inverted);

                for (int n = 0; n < 23; n++)
                    REQUIRE(codewords.count(rotate(word, n)) == 1);
            }
        }
    }

    /*
     * The reason for the list being 83 codes out of 512: a receiver that locks
     * onto the wrong bit of the repeating word must not read it as another
     * standard code.
     */
    SECTION("no standard code is read as another when the word is rotated")
    {
        for (uint16_t a : dcs_code) {
            for (uint16_t b : dcs_code) {
                for (int n = 1; n < 23; n++) {
                    REQUIRE(rotate(encode(a, false), n) != encode(b, false));
                }
            }
        }
    }
}

TEST_CASE("DCS encode rejects a code that does not fit in 9 bits", "[dcs]")
{
    uint32_t word = 0x123456;

    REQUIRE(dcs_encode(0x200, false, &word) == -EINVAL);
    REQUIRE(dcs_encode(0xFFFF, true, &word) == -EINVAL);
    REQUIRE(word == 0x123456);
    REQUIRE(dcs_encode(0x1FF, false, &word) == 0);
}
