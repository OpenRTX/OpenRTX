/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 * 
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef USB_H
#define USB_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * USB device controller of an MCU, for TinyUSB. Each MCU that runs TinyUSB
 * implements these functions; the virtual serial port calls them.
 */

/** Size of an MCU's unique ID, in 32-bit words. */
#define USB_UNIQUE_ID_WORDS 3

/**
 * Bring up the MCU's USB device controller and start TinyUSB on it.
 *
 * @return 0 on success, a negative error code when the controller does not
 * start.
 */
int usb_init();

/**
 * Read the unique ID the MCU's manufacturer gave it, from which the radio's
 * USB serial number is made.
 *
 * @param id: filled with the ID, most significant word first.
 */
void usb_getUniqueId(uint32_t id[USB_UNIQUE_ID_WORDS]);

#ifdef __cplusplus
}
#endif

#endif /* USB_H */
