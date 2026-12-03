/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "drivers/GPIO/gpio_hrc7000.h"
#include <miosix.h>

using namespace miosix;

void gpio_setMode(const void *port, const uint8_t pin, const uint16_t mode)
{
    GPIO_TypeDef *g = (GPIO_TypeDef *)port;

    switch (mode & 0xFF) {
        case OUTPUT:
        case OPEN_DRAIN:
            g->DDR |= (1u << pin); /* output direction */
            break;

        /*
         * ALTERNATE*: the HR_C7000 selects pin functions through the SOCSYS
         * pad-mux, not a per-GPIO alternate register, so there is no per-pin
         * alternate direction here.  Leave the pad configured as an input and
         * let the pad-mux own the function.
         */
        case INPUT:
        case INPUT_PULL_UP:
        case INPUT_PULL_DOWN:
        case ANALOG:
        default:
            g->DDR &= ~(1u << pin); /* input direction */
            break;
    }
}

/*
 * GlobalIrqLock rather than FastGlobalIrqLock: it nests, so these remain safe
 * to call with interrupts already disabled (from an IRQ handler, inside another
 * critical section, or during early boot before the kernel starts).
 */
void gpio_setPin(const void *port, const uint8_t pin)
{
    GlobalIrqLock lock;
    ((GPIO_TypeDef *)port)->DR |= (1u << pin);
}

void gpio_clearPin(const void *port, const uint8_t pin)
{
    GlobalIrqLock lock;
    ((GPIO_TypeDef *)port)->DR &= ~(1u << pin);
}
