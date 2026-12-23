/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <pthread.h>
#include "core/threads.h"
#include "interfaces/delays.h"
#include "interfaces/vcom.h"
#include "tusb.h"
#include "usb.h"

/*
 * Virtual serial port on TinyUSB's CDC-ACM class, for any MCU whose USB
 * controller usb_init() brings up. TinyUSB's device stack runs in its own
 * thread, which sleeps until the USB interrupt queues an event. TinyUSB
 * locks its FIFOs and endpoints itself, so other threads read and write the
 * port directly.
 *
 * Its locks leave one gap: a received packet's buffer is marked free before
 * the packet is copied out of it, and a read may then offer it to the host
 * again. The USB thread therefore has a higher priority than any reader.
 */

/**
 * How long a write waits for the host to read something, in milliseconds.
 */
static constexpr uint32_t WRITE_TIMEOUT_MS = 500;

/** Held for a whole write, so data from two threads never mixes. */
static pthread_mutex_t writeMutex = PTHREAD_MUTEX_INITIALIZER;

/**
 * The host has sent data since it configured the radio. Some CAT software
 * keeps DTR low, which it uses for PTT, and still expects answers.
 */
static std::atomic<bool> hostSpoke(false);

/** A write timed out, and the host has read nothing since. */
static std::atomic<bool> txStalled(false);

/** Last state of DTR, high while the host has the port open. */
static bool portOpen = false;

/**
 * Whether a host is using the port. Without VBUS sensing an unplugged cable
 * looks like a suspended bus, on which the port is not ready.
 */
static bool hostPresent()
{
    return tud_cdc_ready() && (tud_cdc_connected() || hostSpoke);
}

/**
 * Forget the host that was using the port and the output meant for it.
 */
static void releasePort()
{
    hostSpoke = false;
    txStalled = false;
    tud_cdc_write_clear();
}

/**
 * Called as a host starts to use the port, in the USB thread: drop what a
 * write interrupted by the last host's departure has queued since.
 */
static void welcomeHost()
{
    if ((portOpen == false) && (hostSpoke == false))
        tud_cdc_write_clear();
}

/**
 * Tell the host the line has carrier (DCD and DSR), as a modem would.
 */
static void reportCarrier()
{
    cdc_notify_uart_state_t state = {};
    state.dcd = 1;
    state.dsr = 1;

    tud_cdc_notify_uart_state(&state);
}

/**
 * Write data to the port. The caller holds the write mutex.
 *
 * @return 0 when all of it is on its way to the host, or a negative error
 * code.
 */
static int writeAll(const uint8_t *data, size_t len)
{
    uint32_t idleMs = 0;

    while (len > 0) {
        if (hostPresent() == false)
            return -ENOTCONN;

        if (txStalled)
            return -ETIMEDOUT;

        const size_t chunk = std::min<size_t>(len, CFG_TUD_CDC_TX_BUFSIZE);
        const size_t accepted = tud_cdc_write(data, chunk);
        tud_cdc_write_flush();

        if (accepted > 0) {
            data += accepted;
            len -= accepted;
            idleMs = 0;
            continue;
        }

        if (idleMs >= WRITE_TIMEOUT_MS) {
            // Without DTR nothing else tells that this host has left, so
            // keep none of its output for the next one
            if (tud_cdc_connected())
                txStalled = true;
            else
                releasePort();

            return -ETIMEDOUT;
        }

        sleepFor(0, 1);
        idleMs++;
    }

    return 0;
}

static void *usbThread(void *arg)
{
    (void)arg;

    for (;;)
        tud_task();

    return nullptr;
}

int vcom_init()
{
    // Never keep output for a host that is not there: the next one to open
    // the port would receive the tail of it
    tud_cdc_configure_t config = {};
    config.tx_overwritabe_if_not_connected = false;
    tud_cdc_configure(&config);

    int ret = usb_init();
    if (ret < 0)
        return ret;

    pthread_attr_t attr;
    pthread_t thread;

    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, USB_THREAD_STKSIZE);

#ifdef _MIOSIX
    struct sched_param param = {};
    param.sched_priority = THREAD_PRIO_HIGH;
    pthread_attr_setschedparam(&attr, &param);
#endif

    ret = pthread_create(&thread, &attr, usbThread, nullptr);
    pthread_attr_destroy(&attr);

    return -ret;
}

ssize_t vcom_writeBlock(const void *buf, size_t len)
{
    pthread_mutex_lock(&writeMutex);
    const int ret = writeAll(static_cast<const uint8_t *>(buf), len);
    pthread_mutex_unlock(&writeMutex);

    return (ret < 0) ? ret : static_cast<ssize_t>(len);
}

ssize_t vcom_readBlock(void *buf, size_t len)
{
    // Until the host has configured the radio the port has no endpoints, and
    // TinyUSB would take the read for one on the control endpoint.
    // tud_mounted() is not enough: it is true before the endpoints are open.
    if (tud_cdc_ready() == false)
        return 0;

    return static_cast<ssize_t>(tud_cdc_read(buf, len));
}

/*
 * TinyUSB callbacks, run by tud_task() in the USB thread.
 */

void tud_mount_cb()
{
    // Follows a bus reset, which closes the port without a callback
    portOpen = false;
    releasePort();
    reportCarrier();
}

void tud_umount_cb()
{
    releasePort();
}

void tud_suspend_cb(bool remote_wakeup_en)
{
    (void)remote_wakeup_en;

    releasePort();
}

void tud_cdc_line_state_cb(uint8_t itf, bool dtr, bool rts)
{
    (void)itf;
    (void)rts;

    // The host reads the modem status when it opens the port. Changes of
    // RTS alone are not a host leaving.
    if (dtr) {
        welcomeHost();
        reportCarrier();
    } else if (portOpen) {
        releasePort();
    }

    portOpen = dtr;
}

void tud_cdc_rx_cb(uint8_t itf)
{
    (void)itf;

    welcomeHost();
    hostSpoke = true;
}

void tud_cdc_tx_complete_cb(uint8_t itf)
{
    (void)itf;

    txStalled = false;
}
