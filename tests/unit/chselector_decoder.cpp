/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <catch2/catch_test_macros.hpp>

#include <vector>

#include "chSelector_decoder.h"
#include "knob_recordings.hpp"

/**
 * Feed the decoder with a sequence of pin states, written as a string of
 * digits (B << 1 | A). Any other character is ignored.
 *
 * @param initial: pin state the knob is resting in.
 * @param seq: sequence of pin states.
 * @return the ticks generated, 1 for clockwise and -1 for counter-clockwise.
 */
static std::vector<int> feed(uint8_t initial, const char *seq)
{
    struct chSelectorDecoder dec;
    std::vector<int> ticks;

    chSelector_decoderInit(&dec, initial);

    for (const char *c = seq; *c != '\0'; c++) {
        if ((*c < '0') || (*c > '3'))
            continue;

        int8_t tick = chSelector_decoderUpdate(&dec, *c - '0');
        if (tick != 0)
            ticks.push_back(tick);
    }

    return ticks;
}

/**
 * Decode a recording and count the ticks between the ENTER marks. The first
 * element is what happened before the first mark.
 */
static std::vector<int> ticksPerInterval(const KnobRecording &rec)
{
    struct chSelectorDecoder dec;
    std::vector<int> intervals;
    int count = 0;

    chSelector_decoderInit(&dec, rec.initial);

    for (const char *c = rec.sequence; *c != '\0'; c++) {
        if (*c == '|') {
            intervals.push_back(count);
            count = 0;
        } else {
            count += chSelector_decoderUpdate(&dec, *c - '0');
        }
    }

    return intervals;
}

static int sum(const std::vector<int> &values)
{
    int total = 0;
    for (int v : values)
        total += v;

    return total;
}

TEST_CASE("Channel knob: a tick for each transition of pin B", "[chselector]")
{
    // Clockwise order of the states: 3, 1, 0, 2
    SECTION("Clockwise")
    {
        auto ticks = feed(1, "02310231");

        REQUIRE(sum(ticks) == 4);
        REQUIRE(ticks.size() == 4);
    }

    SECTION("Counter-clockwise")
    {
        auto ticks = feed(1, "3201320");

        REQUIRE(sum(ticks) == -4);
        REQUIRE(ticks.size() == 4);
    }

    SECTION("The direction is given by pin A")
    {
        // B rising with A low and B falling with A high are clockwise
        REQUIRE(feed(0, "2") == std::vector<int>{ 1 });
        REQUIRE(feed(3, "1") == std::vector<int>{ 1 });
        REQUIRE(feed(1, "3") == std::vector<int>{ -1 });
        REQUIRE(feed(2, "0") == std::vector<int>{ -1 });
    }
}

TEST_CASE("Channel knob: pin A alone does not generate ticks", "[chselector]")
{
    REQUIRE(feed(1, "0101010101").empty());
    REQUIRE(feed(2, "3232323232").empty());
    REQUIRE(feed(0, "1010").empty());
}

TEST_CASE("Channel knob: going back over a transition cancels the tick",
          "[chselector]")
{
    auto ticks = feed(1, "020202");

    REQUIRE(sum(ticks) == 1);

    // Moving away from the seat and back
    REQUIRE(sum(feed(1, "02")) == 1);
    REQUIRE(sum(feed(1, "0220")) == 0);
    REQUIRE(sum(feed(1, "31")) == 0);
}

TEST_CASE("Channel knob: a missed state keeps the direction", "[chselector]")
{
    // 0 -> 2 is a tick clockwise, 2 -> 1 skips a state and keeps the direction
    REQUIRE(feed(0, "21") == std::vector<int>{ 1, 1 });
    REQUIRE(feed(1, "30") == std::vector<int>{ -1, -1 });

    // The direction is not known until the first tick
    REQUIRE(feed(1, "2").empty());
}

/*
 * Recordings of a real knob. The ENTER marks are where the knob rested in a
 * detent, so there must be one tick between each pair of marks.
 */
TEST_CASE("Channel knob: recorded clicks give one tick each", "[chselector]")
{
    SECTION("Slow clockwise")
    {
        // The last click was done after the last mark, so 75 clicks give 74
        // intervals
        auto ticks = ticksPerInterval(slowCw);

        REQUIRE(sum(ticks) == 74);
        REQUIRE(ticks == std::vector<int>(74, 1));
    }

    SECTION("Slow counter-clockwise")
    {
        // Three marks are missing, where two clicks were done before the mark
        std::vector<int> expected(78, -1);
        expected[0] = -2;
        expected[8] = -2;
        expected[51] = -2;

        auto ticks = ticksPerInterval(slowCcw);

        REQUIRE(sum(ticks) == -81);
        REQUIRE(ticks == expected);
    }

    SECTION("Direction changes")
    {
        // Three clicks each way, seven times. At the end there is a mark
        // without a click and one with two clicks, which are mistakes.
        std::vector<int> expected;
        for (int i = 0; i < 6; i++) {
            expected.insert(expected.end(), { 1, 1, 1, -1, -1, -1 });
        }
        expected.insert(expected.end(), { 1, 1, 1, -2, -1, 0 });

        auto ticks = ticksPerInterval(reversal);

        REQUIRE(sum(ticks) == 0);
        REQUIRE(ticks == expected);
    }

    SECTION("Slight pushes do not leave a tick")
    {
        // The marks are the start and end of a group of pushes, with a click
        // between two groups
        auto ticks = ticksPerInterval(pushes);

        REQUIRE(ticks.size() == 47);
        for (size_t i = 0; i < ticks.size(); i++) {
            if ((i % 2) == 0)
                REQUIRE(ticks[i] == ((i == 0) ? 0 : 1));
            else
                REQUIRE(ticks[i] == 0);
        }
    }

    SECTION("Fast revolutions")
    {
        // A revolution is 20 clicks. The second and third are not precise.
        std::vector<int> expected = { 1, 20, 31, 22 };
        expected.insert(expected.end(), 9, 20);

        auto ticks = ticksPerInterval(fastCw);

        REQUIRE(sum(ticks) == 254);
        REQUIRE(ticks == expected);
    }
}
