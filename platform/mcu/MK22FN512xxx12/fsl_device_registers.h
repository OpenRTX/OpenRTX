/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef FSL_DEVICE_REGISTERS_H
#define FSL_DEVICE_REGISTERS_H

/*
 * Name under which TinyUSB's Kinetis driver includes the MCU's registers, as
 * in NXP's SDK, along with the one SDK feature macro the driver reads.
 */

#include "MK22F51212.h"

/**
 * The USB module has a 48 MHz oscillator of its own: the driver restores its
 * settings after resetting the module.
 */
#define FSL_FEATURE_USB_KHCI_IRC48M_MODULE_CLOCK_ENABLED (1)

#endif /* FSL_DEVICE_REGISTERS_H */
