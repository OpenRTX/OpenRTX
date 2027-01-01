/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "interfaces/delays.h"
#include "interfaces/keyboard.h"

/*
 * Stand-ins for the hardware dependencies of core/input.c, driven by the
 * input unit test.
 */
keyboard_t input_test_keys = 0;
long long input_test_tick = 0;

keyboard_t kbd_getKeys()
{
    return input_test_keys;
}

long long getTick()
{
    return input_test_tick;
}
