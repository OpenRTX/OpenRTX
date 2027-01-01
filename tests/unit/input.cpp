/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <catch2/catch_test_macros.hpp>

#include "core/input.h"

extern "C" keyboard_t input_test_keys;
extern "C" long long input_test_tick;

static constexpr long long POLL_PERIOD = 10;

/**
 * Run one keyboard poll with the given keys, as the UI thread does.
 *
 * @param keys: keys reported by the driver in this poll.
 * @param msg: message filled by the poll.
 * @return true if the poll produced a keyboard event.
 */
static bool poll(keyboard_t keys, kbd_msg_t &msg)
{
    input_test_keys = keys;
    input_test_tick += POLL_PERIOD;

    return input_scanKeyboard(&msg);
}

/** Bring the input module back to the idle state. */
static void release()
{
    kbd_msg_t msg;
    poll(0, msg);
}

TEST_CASE("Every knob tick is a keyboard event", "[input]")
{
    kbd_msg_t msg;
    release();

    SECTION("A single tick")
    {
        REQUIRE(poll(KNOB_RIGHT, msg));
        REQUIRE(msg.keys == KNOB_RIGHT);
        REQUIRE(msg.long_press == 0);
    }

    SECTION("Ticks in consecutive polls are not dropped")
    {
        for (int i = 0; i < 5; i++) {
            REQUIRE(poll(KNOB_RIGHT, msg));
            REQUIRE(msg.keys == KNOB_RIGHT);
        }
    }

    SECTION("Ticks in both directions")
    {
        REQUIRE(poll(KNOB_RIGHT, msg));
        REQUIRE(msg.keys == KNOB_RIGHT);
        REQUIRE(poll(KNOB_LEFT, msg));
        REQUIRE(msg.keys == KNOB_LEFT);
        REQUIRE(poll(KNOB_LEFT, msg));
        REQUIRE(msg.keys == KNOB_LEFT);
    }

    SECTION("No event is generated after the last tick")
    {
        REQUIRE(poll(KNOB_RIGHT, msg));
        REQUIRE_FALSE(poll(0, msg));
    }

    SECTION("Continuous turning never becomes a long press")
    {
        long long polls = (input_longPressTimeout / POLL_PERIOD) * 2;

        for (long long i = 0; i < polls; i++) {
            REQUIRE(poll(KNOB_RIGHT, msg));
            REQUIRE(msg.long_press == 0);
        }
    }
}

TEST_CASE("The knob does not disturb the other keys", "[input]")
{
    kbd_msg_t msg;
    release();

    SECTION("A key press is reported once, with the knob ticks on top")
    {
        REQUIRE(poll(KEY_ENTER, msg));
        REQUIRE(msg.keys == KEY_ENTER);

        REQUIRE(poll(KEY_ENTER | KNOB_RIGHT, msg));
        REQUIRE(msg.keys == (KEY_ENTER | KNOB_RIGHT));

        REQUIRE_FALSE(poll(KEY_ENTER, msg));
    }

    SECTION("A key pressed while turning the knob is not lost")
    {
        REQUIRE(poll(KNOB_RIGHT, msg));
        REQUIRE(poll(KEY_ENTER | KNOB_RIGHT, msg));
        REQUIRE(msg.keys == (KEY_ENTER | KNOB_RIGHT));

        // The press has already been reported together with the tick
        REQUIRE_FALSE(poll(KEY_ENTER, msg));
    }

    SECTION("A long press is still reported once")
    {
        int longPresses = 0;
        long long polls = (input_longPressTimeout / POLL_PERIOD) * 3;

        REQUIRE(poll(KEY_ENTER, msg));

        for (long long i = 0; i < polls; i++) {
            if (poll(KEY_ENTER, msg) && (msg.long_press == 1)) {
                REQUIRE(msg.keys == KEY_ENTER);
                longPresses++;
            }
        }

        REQUIRE(longPresses == 1);
    }

    release();
}
