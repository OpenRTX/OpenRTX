/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef VCOM_H
#define VCOM_H

#include <stdint.h>
#include <unistd.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Virtual serial port to a host computer, such as a USB CDC-ACM port: a
 * byte stream for the console, data logs and host protocols. Each MCU or
 * target with such a port implements this interface.
 */

/**
 * Initialise the virtual serial port.
 *
 * @return 0 on success, a negative error code on failure.
 */
int vcom_init();

/**
 * Write a block of data, waiting for room while the host reads. Data from
 * two threads does not mix. A block cut short by a timeout leaves its first
 * part with the host.
 *
 * @param buf: data to write.
 * @param len: number of bytes to write.
 * @return the number of bytes written, or a negative error code:
 * -ENOTCONN when no host is using the port, -ETIMEDOUT when the host
 * stopped reading. After a timeout writes fail at once until it reads again
 * or, if it keeps DTR low, sends something.
 */
ssize_t vcom_writeBlock(const void *buf, size_t len);

/**
 * Read the data received from the host so far, without waiting. Only for
 * threads of normal or low priority: a USB port loses data to a reader that
 * preempts the thread receiving it.
 *
 * @param buf: buffer for the data.
 * @param len: size of the buffer, in bytes.
 * @return the number of bytes read, possibly fewer than asked or zero, or
 * a negative error code on failure.
 */
ssize_t vcom_readBlock(void *buf, size_t len);

#ifdef __cplusplus
}
#endif

#endif /* VCOM_H */
