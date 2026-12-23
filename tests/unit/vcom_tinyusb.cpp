/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "interfaces/platform.h"
#include "interfaces/vcom.h"
#include "tusb.h"
#include "device/dcd.h"
#include "usb.h"

/*
 * The virtual serial port on the real TinyUSB device stack. This file stands
 * in for what lies around the two: the operating system layer, on Linux
 * threads, and the USB controller, driven by a simulated host.
 */

using Bytes = std::vector<uint8_t>;
using Clock = std::chrono::steady_clock;

static constexpr uint8_t EP_OUT = 0x02;
static constexpr uint8_t EP_IN = 0x82;
static constexpr size_t PACKET_SIZE = 64;
static constexpr std::chrono::milliseconds HOST_PATIENCE(2000);
static constexpr std::chrono::milliseconds QUIET_TIME(50);

/*
 * Operating system layer
 */

static std::recursive_mutex irqMutex;

// Not C++ objects: the USB thread still waits on them when the program ends
static pthread_mutex_t queueMutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t queueCond = PTHREAD_COND_INITIALIZER;
static pthread_cond_t idleCond = PTHREAD_COND_INITIALIZER;
static bool usbIdle = false;

/** Held to raise an interrupt, and by a reader the USB thread must preempt. */
static std::mutex cpuMutex;

void osal_spin_init(osal_spinlock_t *)
{
}

void osal_spin_lock(osal_spinlock_t *, bool)
{
    irqMutex.lock();
}

void osal_spin_unlock(osal_spinlock_t *, bool)
{
    irqMutex.unlock();
}

bool osal_queue_receive(osal_queue_t queue, void *item, uint32_t)
{
    pthread_mutex_lock(&queueMutex);
    while (queue->count == 0) {
        usbIdle = true;
        pthread_cond_broadcast(&idleCond);
        pthread_cond_wait(&queueCond, &queueMutex);
    }

    usbIdle = false;
    memcpy(item, queue->data + queue->head * queue->itemSize, queue->itemSize);
    queue->head = (queue->head + 1) % queue->depth;
    queue->count--;
    pthread_mutex_unlock(&queueMutex);

    return true;
}

bool osal_queue_send(osal_queue_t queue, const void *item, bool)
{
    pthread_mutex_lock(&queueMutex);
    const bool room = queue->count < queue->depth;
    if (room) {
        const size_t tail = (queue->head + queue->count) % queue->depth;
        memcpy(queue->data + tail * queue->itemSize, item, queue->itemSize);
        queue->count++;
        usbIdle = false;
        pthread_cond_signal(&queueCond);
    }
    pthread_mutex_unlock(&queueMutex);

    return room;
}

bool osal_queue_empty(osal_queue_t queue)
{
    pthread_mutex_lock(&queueMutex);
    const bool empty = queue->count == 0;
    pthread_mutex_unlock(&queueMutex);

    return empty;
}

void osal_task_delay(uint32_t msec)
{
    std::this_thread::sleep_for(std::chrono::milliseconds(msec));
}

/** Run once by the next write, just before it queues its data. */
static std::function<void()> beforeQueueing;

// The linker sends calls of tud_cdc_n_write() here (--wrap)
extern "C" uint32_t __real_tud_cdc_n_write(uint8_t itf, const void *data,
                                           uint32_t len);
extern "C" uint32_t __wrap_tud_cdc_n_write(uint8_t itf, const void *data,
                                           uint32_t len)
{
    std::function<void()> action;
    action.swap(beforeQueueing);
    if (action)
        action();

    return __real_tud_cdc_n_write(itf, data, len);
}

uint32_t tusb_time_millis_api()
{
    const auto now = Clock::now().time_since_epoch();
    return std::chrono::duration_cast<std::chrono::milliseconds>(now).count();
}

/*
 * USB controller: transfers wait here until the host performs them
 */

struct Transfer {
    uint8_t *buffer;
    size_t len;
    bool pending;
};

static std::mutex busMutex;
static std::condition_variable busCond;
static Transfer transfers[2][16];
static bool controlStalled;

static Transfer &transferOf(uint8_t ep)
{
    return transfers[tu_edpt_dir(ep)][tu_edpt_number(ep)];
}

bool dcd_init(uint8_t, const tusb_rhport_init_t *)
{
    return true;
}

void dcd_int_enable(uint8_t)
{
}

void dcd_int_disable(uint8_t)
{
}

void dcd_int_handler(uint8_t)
{
}

void dcd_set_address(uint8_t rhport, uint8_t)
{
    dcd_edpt_xfer(rhport, 0x80, nullptr, 0);
}

void dcd_remote_wakeup(uint8_t)
{
}

void dcd_connect(uint8_t)
{
}

void dcd_disconnect(uint8_t)
{
}

void dcd_sof_enable(uint8_t, bool)
{
}

bool dcd_edpt_open(uint8_t, const tusb_desc_endpoint_t *)
{
    return true;
}

void dcd_edpt_close_all(uint8_t)
{
}

bool dcd_edpt_xfer(uint8_t, uint8_t ep, uint8_t *buffer, uint16_t len)
{
    std::lock_guard<std::mutex> lock(busMutex);
    transferOf(ep) = { buffer, len, true };
    busCond.notify_all();
    return true;
}

void dcd_edpt_stall(uint8_t, uint8_t ep)
{
    std::lock_guard<std::mutex> lock(busMutex);
    if (tu_edpt_number(ep) == 0)
        controlStalled = true;
    busCond.notify_all();
}

void dcd_edpt_clear_stall(uint8_t, uint8_t)
{
}

/*
 * The radio around the port
 */

static hwInfo_t hwInfo = [] {
    hwInfo_t info = {};
    strcpy(info.name, "TEST-1");
    return info;
}();

const hwInfo_t *platform_getHwInfo()
{
    return &hwInfo;
}

int usb_init()
{
    return tusb_init() ? 0 : -EIO;
}

void usb_getUniqueId(uint32_t id[USB_UNIQUE_ID_WORDS])
{
    id[0] = 0x00112233;
    id[1] = 0x44556677;
    id[2] = 0x89ABCDEF;
}

/*
 * Simulated host
 */

/**
 * Perform one transfer the radio has prepared, if it does so in time.
 *
 * @param ep: endpoint address.
 * @param data: received data for an IN endpoint, data to send for an OUT one.
 * @param patience: how long to wait for the radio.
 * @return false when the radio prepared none.
 */
static bool transact(uint8_t ep, Bytes &data,
                     std::chrono::milliseconds patience = HOST_PATIENCE)
{
    std::unique_lock<std::mutex> lock(busMutex);
    Transfer &transfer = transferOf(ep);
    if (busCond.wait_for(lock, patience, [&] { return transfer.pending; })
        == false)
        return false;

    size_t len = transfer.len;
    if (tu_edpt_dir(ep) == TUSB_DIR_IN) {
        data.assign(transfer.buffer, transfer.buffer + len);
    } else {
        len = std::min(len, data.size());
        std::copy_n(data.begin(), len, transfer.buffer);
        data.erase(data.begin(), data.begin() + len);
    }

    transfer.pending = false;
    lock.unlock();

    std::lock_guard<std::mutex> cpu(cpuMutex);
    dcd_event_xfer_complete(0, ep, len, XFER_RESULT_SUCCESS, true);

    return true;
}

/**
 * Perform a control request.
 *
 * @return the data of an IN request.
 */
static Bytes control(uint8_t type, uint8_t request, uint16_t value,
                     uint16_t index, uint16_t len = 0)
{
    const uint8_t setup[8] = {
        type,
        request,
        static_cast<uint8_t>(value),
        static_cast<uint8_t>(value >> 8),
        static_cast<uint8_t>(index),
        static_cast<uint8_t>(index >> 8),
        static_cast<uint8_t>(len),
        static_cast<uint8_t>(len >> 8),
    };
    Bytes reply;
    Bytes packet;

    dcd_event_setup_received(0, setup, true);

    if (len > 0) {
        do {
            REQUIRE(transact(0x80, packet));
            reply.insert(reply.end(), packet.begin(), packet.end());
        } while ((packet.size() == PACKET_SIZE) && (reply.size() < len));

        packet.clear();
        REQUIRE(transact(0x00, packet));
    } else {
        REQUIRE(transact(0x80, packet));
    }

    return reply;
}

static void busReset()
{
    {
        std::lock_guard<std::mutex> lock(busMutex);
        memset(transfers, 0, sizeof(transfers));
        controlStalled = false;
    }

    dcd_event_bus_reset(0, TUSB_SPEED_FULL, true);
}

static void setDtr(bool dtr)
{
    control(0x21, CDC_REQUEST_SET_CONTROL_LINE_STATE, dtr ? 1 : 0, 0);
    std::this_thread::sleep_for(QUIET_TIME);
}

/**
 * Plug the radio into a host that configures it but does not open the port.
 */
static void plugIn()
{
    static const int initialised = vcom_init();
    REQUIRE(initialised == 0);

    busReset();
    control(0x00, TUSB_REQ_SET_ADDRESS, 5, 0);
    control(0x00, TUSB_REQ_SET_CONFIGURATION, 1, 0);
    std::this_thread::sleep_for(QUIET_TIME);
}

static void hostSend(const char *text)
{
    Bytes data(text, text + strlen(text));
    REQUIRE(transact(EP_OUT, data));
    std::this_thread::sleep_for(QUIET_TIME);
}

/**
 * Read all the radio sends, until it has been quiet for a while.
 */
static Bytes hostRead()
{
    Bytes all;
    Bytes packet;

    while (transact(EP_IN, packet, QUIET_TIME))
        all.insert(all.end(), packet.begin(), packet.end());

    return all;
}

/**
 * Read the port as a thread on the radio does: it runs only while the USB
 * thread, whose priority is higher, has nothing to do.
 */
static ssize_t radioRead(uint8_t *data, size_t len)
{
    std::lock_guard<std::mutex> cpu(cpuMutex);

    pthread_mutex_lock(&queueMutex);
    while (usbIdle == false)
        pthread_cond_wait(&idleCond, &queueMutex);
    pthread_mutex_unlock(&queueMutex);

    return vcom_readBlock(data, len);
}

static Bytes bytesOf(const char *text)
{
    return Bytes(text, text + strlen(text));
}

static Bytes pattern(size_t len)
{
    Bytes data(len);
    for (size_t i = 0; i < len; i++)
        data[i] = (i * 7 + i / 256) & 0xFF;

    return data;
}

static std::string stringDescriptor(uint8_t index)
{
    const Bytes raw = control(0x80, TUSB_REQ_GET_DESCRIPTOR,
                              (TUSB_DESC_STRING << 8) | index, 0x0409, 255);
    std::string text;
    REQUIRE(raw.size() == raw[0]);
    for (size_t i = 2; i < raw.size(); i += 2)
        text += static_cast<char>(raw[i]);

    return text;
}

/** Milliseconds a write takes, whose result goes to ret. */
static long timedWrite(const Bytes &data, ssize_t &ret)
{
    const auto start = Clock::now();
    ret = vcom_writeBlock(data.data(), data.size());
    const auto elapsed = Clock::now() - start;

    return std::chrono::duration_cast<std::chrono::milliseconds>(elapsed)
        .count();
}

TEST_CASE("The radio describes itself to the host", "[vcom][usb]")
{
    plugIn();

    const Bytes device = control(0x80, TUSB_REQ_GET_DESCRIPTOR,
                                 TUSB_DESC_DEVICE << 8, 0, 18);
    REQUIRE(device.size() == 18);
    REQUIRE(device[4] == TUSB_CLASS_MISC);
    REQUIRE(device[5] == MISC_SUBCLASS_COMMON);
    REQUIRE(device[6] == MISC_PROTOCOL_IAD);
    REQUIRE((device[8] | (device[9] << 8)) == 0x0483);
    REQUIRE((device[10] | (device[11] << 8)) == 0x5740);

    REQUIRE(stringDescriptor(device[14]) == "OpenRTX");
    REQUIRE(stringDescriptor(device[15]) == "TEST-1");
    REQUIRE(stringDescriptor(device[16]) == "001122334455667789ABCDEF");

    const Bytes config = control(0x80, TUSB_REQ_GET_DESCRIPTOR,
                                 TUSB_DESC_CONFIGURATION << 8, 0, 255);
    const size_t totalLength = config[2] | (config[3] << 8);
    REQUIRE(config.size() == totalLength);
    REQUIRE(stringDescriptor(4) == "OpenRTX CAT");

    // Until the radio knows its name
    const hwInfo_t known = hwInfo;
    hwInfo.name[0] = 0;
    REQUIRE(stringDescriptor(device[15]) == "OpenRTX");
    hwInfo = known;
}

TEST_CASE("Output is dropped while no host has the port open", "[vcom][usb]")
{
    const Bytes data = pattern(100);
    ssize_t ret;

    plugIn();
    REQUIRE(timedWrite(data, ret) < 20);
    REQUIRE(ret == -ENOTCONN);

    // Whoever opens the port next receives none of it
    setDtr(true);
    REQUIRE(hostRead().empty());
}

TEST_CASE("A host with DTR high receives all data in order", "[vcom][usb]")
{
    const Bytes data = pattern(5000);
    ssize_t ret = 0;

    plugIn();
    setDtr(true);

    std::thread writer(
        [&] { ret = vcom_writeBlock(data.data(), data.size()); });
    const Bytes received = hostRead();
    writer.join();

    REQUIRE(ret == static_cast<ssize_t>(data.size()));
    REQUIRE(received == data);
}

TEST_CASE("A host that keeps DTR low is answered once it speaks", "[vcom][usb]")
{
    uint8_t command[16];

    plugIn();
    REQUIRE(vcom_writeBlock("IF;", 3) == -ENOTCONN);

    hostSend("FA;");
    REQUIRE(radioRead(command, sizeof(command)) == 3);
    REQUIRE(memcmp(command, "FA;", 3) == 0);

    REQUIRE(vcom_writeBlock("FA00145500000;", 14) == 14);
    REQUIRE(hostRead() == bytesOf("FA00145500000;"));

    SECTION("until it is plugged in again")
    {
        plugIn();
        REQUIRE(vcom_writeBlock("IF;", 3) == -ENOTCONN);
    }

    SECTION("even when it toggles RTS")
    {
        control(0x21, CDC_REQUEST_SET_CONTROL_LINE_STATE, 2, 0);
        control(0x21, CDC_REQUEST_SET_CONTROL_LINE_STATE, 0, 0);
        REQUIRE(vcom_writeBlock("IF;", 3) == 3);
    }
}

TEST_CASE("A host that stops reading costs one timeout", "[vcom][usb]")
{
    const Bytes data = pattern(1000);
    ssize_t ret;

    plugIn();

    SECTION("with DTR high, until it reads again")
    {
        setDtr(true);

        const long waited = timedWrite(data, ret);
        REQUIRE(ret == -ETIMEDOUT);
        REQUIRE(waited >= 500);
        REQUIRE(waited < 1500);

        for (int i = 0; i < 5; i++) {
            REQUIRE(timedWrite(data, ret) < 20);
            REQUIRE(ret == -ETIMEDOUT);
        }

        // What was queued is intact, and the port works again
        const Bytes queued = hostRead();
        REQUIRE(queued.size() >= CFG_TUD_CDC_TX_BUFSIZE);
        REQUIRE(std::equal(queued.begin(), queued.end(), data.begin()));

        REQUIRE(vcom_writeBlock("back", 4) == 4);
        REQUIRE(hostRead() == bytesOf("back"));
    }

    SECTION("with DTR low, after which it counts as gone")
    {
        hostSend("FA;");
        timedWrite(data, ret);
        REQUIRE(ret == -ETIMEDOUT);
        REQUIRE(timedWrite(data, ret) < 20);
        REQUIRE(ret == -ENOTCONN);

        // Whoever opens the port next receives none of what it left unread
        setDtr(true);
        REQUIRE(hostRead().size() <= PACKET_SIZE);
    }
}

TEST_CASE("Closing the port ends a write and drops its data", "[vcom][usb]")
{
    const Bytes data = pattern(1000);
    ssize_t ret = 0;

    plugIn();
    setDtr(true);

    std::thread writer(
        [&] { ret = vcom_writeBlock(data.data(), data.size()); });
    std::this_thread::sleep_for(QUIET_TIME);
    setDtr(false);
    writer.join();
    REQUIRE(ret == -ENOTCONN);

    // Only the packet already in the controller remains
    setDtr(true);
    REQUIRE(hostRead().size() <= PACKET_SIZE);
    REQUIRE(vcom_writeBlock("new", 3) == 3);
    REQUIRE(hostRead() == bytesOf("new"));
}

TEST_CASE("A write overtaken by the port closing leaves nothing behind",
          "[vcom][usb]")
{
    const Bytes data = pattern(1000);

    plugIn();
    setDtr(true);
    beforeQueueing = [] { setDtr(false); };
    vcom_writeBlock(data.data(), data.size());

    // Only the packet already in the controller remains
    SECTION("for a host that opens the port")
    {
        setDtr(true);
        REQUIRE(hostRead().size() <= PACKET_SIZE);
    }

    SECTION("for a host that keeps DTR low")
    {
        hostSend("FA;");
        REQUIRE(hostRead().size() <= PACKET_SIZE);
    }
}

TEST_CASE("Unplugging the cable ends a write", "[vcom][usb]")
{
    const Bytes data = pattern(1000);
    ssize_t ret = 0;

    plugIn();
    setDtr(true);

    // Without VBUS sensing the bus just goes quiet
    std::thread writer(
        [&] { ret = vcom_writeBlock(data.data(), data.size()); });
    std::this_thread::sleep_for(QUIET_TIME);
    dcd_event_bus_signal(0, DCD_EVENT_SUSPEND, true);
    writer.join();
    REQUIRE(ret == -ENOTCONN);

    plugIn();
    setDtr(true);
    REQUIRE(hostRead().empty());
    REQUIRE(vcom_writeBlock("new", 3) == 3);
    REQUIRE(hostRead() == bytesOf("new"));
}

TEST_CASE("Data from two threads does not mix", "[vcom][usb]")
{
    static constexpr size_t RECORD_SIZE = 300;
    static constexpr size_t RECORDS = 20;

    plugIn();
    setDtr(true);

    const auto writeRecords = [](uint8_t value) {
        const Bytes record(RECORD_SIZE, value);
        for (size_t i = 0; i < RECORDS; i++)
            vcom_writeBlock(record.data(), record.size());
    };
    std::thread first(writeRecords, 'A');
    std::thread second(writeRecords, 'B');
    const Bytes received = hostRead();
    first.join();
    second.join();

    REQUIRE(received.size() == 2 * RECORDS * RECORD_SIZE);
    for (size_t i = 0; i < received.size(); i++)
        REQUIRE(received[i] == received[i - (i % RECORD_SIZE)]);
}

TEST_CASE("A slow reader loses nothing the host sends", "[vcom][usb]")
{
    const Bytes data = pattern(2000);
    Bytes received;

    plugIn();
    setDtr(true);

    std::thread host([&] {
        for (size_t pos = 0; pos < data.size(); pos += PACKET_SIZE) {
            const size_t end = std::min(pos + PACKET_SIZE, data.size());
            Bytes packet(data.begin() + pos, data.begin() + end);
            transact(EP_OUT, packet);
        }
    });

    const auto deadline = Clock::now() + HOST_PATIENCE;
    while ((received.size() < data.size()) && (Clock::now() < deadline)) {
        uint8_t chunk[50];
        const ssize_t count = radioRead(chunk, sizeof(chunk));
        received.insert(received.end(), chunk, chunk + count);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    host.join();

    REQUIRE(received == data);
}

TEST_CASE("Reading before the host configures the radio is harmless",
          "[vcom][usb]")
{
    uint8_t byte;

    plugIn();
    busReset();
    std::this_thread::sleep_for(QUIET_TIME);

    std::atomic<bool> done(false);
    std::thread reader([&] {
        while (done == false)
            vcom_readBlock(&byte, 1);
    });
    control(0x00, TUSB_REQ_SET_ADDRESS, 5, 0);
    control(0x00, TUSB_REQ_SET_CONFIGURATION, 1, 0);
    done = true;
    reader.join();

    REQUIRE(controlStalled == false);
    setDtr(true);
    REQUIRE(vcom_writeBlock("up", 2) == 2);
    REQUIRE(hostRead() == bytesOf("up"));
}
