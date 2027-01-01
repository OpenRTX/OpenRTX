/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef TUSB_CONFIG_H
#define TUSB_CONFIG_H

/*
 * TinyUSB configuration for OpenRTX: one full-speed CDC-ACM device on root
 * hub port 0. The build defines CFG_TUSB_MCU for the MCU it builds for;
 * TinyUSB's defaults do for the rest.
 */

#ifndef CFG_TUSB_MCU
#error "CFG_TUSB_MCU must be defined by the build"
#endif

/* The OS layer in tusb_os_custom.h, so tud_task() sleeps between events */
#define CFG_TUSB_OS OPT_OS_CUSTOM
#define CFG_TUSB_RHPORT0_MODE (OPT_MODE_DEVICE | OPT_MODE_FULL_SPEED)

#define CFG_TUD_CDC 1

/*
 * Report carrier (DCD, DSR) to the host on the notification endpoint: the
 * Linux cdc-acm driver otherwise holds open() of the port for seconds.
 */
#define CFG_TUD_CDC_NOTIFY 1

/* FIFOs between the application and the 64-byte bulk endpoints */
#define CFG_TUD_CDC_RX_BUFSIZE 256
#define CFG_TUD_CDC_TX_BUFSIZE 512

#endif /* TUSB_CONFIG_H */
