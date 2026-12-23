/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <cerrno>
#include "MK22F51212.h"
#include "tusb.h"
#include "usb.h"

/*
 * MK22FN512 USB full-speed controller, on its dedicated pins, for TinyUSB's
 * ChipIdea full-speed driver. Register references are to K22P121M120SF7RM,
 * "K22 Sub-Family Reference Manual":
 * https://www.nxp.com/products/K22_120
 */

/**
 * Interrupt priority: Miosix runs without interrupt nesting, and 14 is near
 * the lowest, as for the other peripherals.
 */
#define USB0_IRQ_PRIORITY 14

int usb_init()
{
    // USB clock from the internal 48 MHz oscillator (SIM_SOPT2 USBSRC = 1,
    // PLLFLLSEL = 11), undivided: the PLL runs at 119.8 MHz for the core
    SIM->CLKDIV2 = SIM_CLKDIV2_USBDIV(0) | SIM_CLKDIV2_USBFRAC(0);
    SIM->SOPT2 |= SIM_SOPT2_USBSRC(1) | SIM_SOPT2_PLLFLLSEL(3);
    SIM->SCGC4 |= SIM_SCGC4_USBOTG(1);

    // Trim the oscillator to the host's 1 kHz start-of-frame. TinyUSB keeps
    // both settings when it resets the controller.
    USB0->CLK_RECOVER_IRC_EN = USB_CLK_RECOVER_IRC_EN_REG_EN_MASK
                             | USB_CLK_RECOVER_IRC_EN_IRC_EN_MASK;
    USB0->CLK_RECOVER_CTRL |= USB_CLK_RECOVER_CTRL_CLOCK_RECOVER_EN_MASK;

    // TinyUSB enables the interrupt itself once its state is set up
    NVIC_SetPriority(USB0_IRQn, USB0_IRQ_PRIORITY);

    return tusb_init() ? 0 : -EIO;
}

void usb_getUniqueId(uint32_t id[USB_UNIQUE_ID_WORDS])
{
    // The K22's ID is 128 bits long; its low 96 are used, as many as an
    // STM32 has
    id[0] = SIM->UIDMH;
    id[1] = SIM->UIDML;
    id[2] = SIM->UIDL;
}
