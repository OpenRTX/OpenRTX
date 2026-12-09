/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * M17 modulator for targets using the HR_C7000 hardware 4FSK modulator
 * (CONFIG_M17_HW_MODULATOR). M17 frames are already dibit-packed symbols, so
 * they go to the modem as-is: no baseband generation, no RRC filter.
 *
 * The modem plays 36-byte banks (30 ms) while M17 frames are 48 bytes
 * (40 ms), so frames go through a byte FIFO. A refill thread moves the next
 * 36 bytes into the idle bank every 30 ms, on absolute deadlines: the modem
 * gives no "bank consumed" event in this mode. sendFrame() blocks while two
 * frames are queued, which paces the caller at the frame rate, as
 * outputStream_sync() does for the baseband modulator.
 */

#include "protocols/M17/Modulator.hpp"
#include "drivers/baseband/fsk4Hrc7000.h"
#include "core/threads.h"
#include <pthread.h>
#include <cstring>
#include <ctime>

using namespace M17;

static constexpr size_t BANK_BYTES = FSK4_HRC7000_BANK_BYTES;
static constexpr size_t FIFO_BYTES = 4 * FRAME_BYTES;
// Three frames (120 ms) of margin before the producer waits: an encoder
// delay shorter than that does not empty the FIFO and pad the stream
static constexpr size_t FIFO_HIGH_WATER = 3 * FRAME_BYTES;
static constexpr size_t PREAMBLE_FRAMES = 4;   // 160 ms, as Modulator.cpp
static constexpr uint8_t PREAMBLE_BYTE = 0x77; // +3, -3, +3, -3
static constexpr uint8_t PHASE_INVERT = 0xAA;  // flips the sign of each dibit
static constexpr size_t REFILL_STKSIZE = 1024;
static constexpr int64_t NS_PER_S = 1000000000LL;

/*
 * Offset of the refill inside each 30 ms bank window. The bank switch glitch
 * tears frames at most offsets; on air, 3 ms and 9 ms locked the LSF
 * (docs/hd2-guide/08-m17-tx.md in the HD2 bring-up notes).
 */
static constexpr int64_t REFILL_PHASE_NS = 3000000LL;

/* Symbol FIFO shared by the caller (rtx thread) and the refill thread. */
static std::array<uint8_t, FIFO_BYTES> fifo;
static size_t fifoRead;
static size_t fifoCount;
static uint8_t phaseMask;
static bool stopRefill;
static int64_t startTime;
static pthread_t refillThread;
static pthread_mutex_t fifoMutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t fifoCond = PTHREAD_COND_INITIALIZER;

static int64_t timeNs()
{
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (static_cast<int64_t>(ts.tv_sec) * NS_PER_S) + ts.tv_nsec;
}

static void sleepUntil(const int64_t deadline)
{
    struct timespec ts;

    ts.tv_sec = deadline / NS_PER_S;
    ts.tv_nsec = deadline % NS_PER_S;
    clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, NULL);
}

/*
 * Take the next bank worth of symbols from the FIFO. On underrun the bank is
 * padded with preamble symbols rather than replaying stale data.
 *
 * @return false when the refill thread has to stop.
 */
static bool fifoPopBank(uint8_t *bank)
{
    pthread_mutex_lock(&fifoMutex);

    if (stopRefill) {
        pthread_mutex_unlock(&fifoMutex);
        return false;
    }

    size_t i = 0;
    for (; (i < BANK_BYTES) && (fifoCount > 0); i++) {
        bank[i] = fifo[fifoRead];
        fifoRead = (fifoRead + 1) % FIFO_BYTES;
        fifoCount -= 1;
    }

    for (; i < BANK_BYTES; i++)
        bank[i] = PREAMBLE_BYTE ^ phaseMask;

    pthread_cond_broadcast(&fifoCond);
    pthread_mutex_unlock(&fifoMutex);

    return true;
}

static void fifoPush(const uint8_t *data, const size_t len)
{
    pthread_mutex_lock(&fifoMutex);

    while ((fifoCount > FIFO_HIGH_WATER) && (stopRefill == false))
        pthread_cond_wait(&fifoCond, &fifoMutex);

    size_t pos = (fifoRead + fifoCount) % FIFO_BYTES;
    for (size_t i = 0; i < len; i++) {
        fifo[pos] = data[i] ^ phaseMask;
        pos = (pos + 1) % FIFO_BYTES;
    }

    fifoCount += len;
    pthread_mutex_unlock(&fifoMutex);
}

/*
 * The modem plays bank 0 from startTime, bank 1 30 ms later, and so on. Bank
 * n is reloaded just after it finishes playing, while the other one is on air.
 */
static void *refillFunc(void *arg)
{
    (void)arg;

    uint8_t bank[BANK_BYTES];
    uint8_t index = 0;

    for (int64_t n = 1;; n++) {
        sleepUntil(startTime + (n * FSK4_HRC7000_BANK_NS) + REFILL_PHASE_NS);

        if (fifoPopBank(bank) == false)
            break;

        fsk4Hrc7000_loadBank(index, bank);
        index ^= 1;
    }

    return NULL;
}

static void stopRefillThread()
{
    pthread_mutex_lock(&fifoMutex);
    stopRefill = true;
    pthread_cond_broadcast(&fifoCond);
    pthread_mutex_unlock(&fifoMutex);

    pthread_join(refillThread, NULL);
    fsk4Hrc7000_stop();
}

Modulator::Modulator()
{
}

Modulator::~Modulator()
{
    terminate();
}

void Modulator::init()
{
    txRunning = false;
    invPhase = false;
}

void Modulator::terminate()
{
    if (txRunning == false)
        return;

    stopRefillThread();
    txRunning = false;
}

bool Modulator::start()
{
    if (txRunning)
        return true;

    phaseMask = invPhase ? PHASE_INVERT : 0;
    fifoRead = 0;
    fifoCount = 0;
    stopRefill = false;

    // Both banks go on air back to back from the start: prime them with
    // preamble symbols
    uint8_t bank[BANK_BYTES];
    memset(bank, PREAMBLE_BYTE ^ phaseMask, sizeof(bank));
    fsk4Hrc7000_loadBank(0, bank);
    fsk4Hrc7000_loadBank(1, bank);

    pthread_attr_t attr;
    struct sched_param param;
#ifdef _MIOSIX
    // Miosix: the highest number is the highest priority, the opposite of
    // THREAD_PRIO_RT (0, the lowest here). The refill thread must preempt
    // everything to meet its bank deadlines. pthread_create() clamps this
    // value to the highest priority.
    param.sched_priority = 127;
#else
    param.sched_priority = THREAD_PRIO_RT;
#endif
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, REFILL_STKSIZE);
    pthread_attr_setschedparam(&attr, &param);

    fsk4Hrc7000_start();
    startTime = timeNs();

    if (pthread_create(&refillThread, &attr, refillFunc, NULL) != 0) {
        fsk4Hrc7000_stop();
        return false;
    }

    txRunning = true;
    return true;
}

void Modulator::sendPreamble()
{
    frame_t preamble;
    preamble.fill(PREAMBLE_BYTE);

    for (size_t i = 0; i < PREAMBLE_FRAMES; i++)
        sendFrame(preamble);
}

void Modulator::sendFrame(const frame_t &frame)
{
    if (txRunning == false)
        return;

    fifoPush(frame.data(), frame.size());
}

void Modulator::stop()
{
    if (txRunning == false)
        return;

    // Wait for the FIFO to drain into the banks...
    pthread_mutex_lock(&fifoMutex);
    while (fifoCount > 0)
        pthread_cond_wait(&fifoCond, &fifoMutex);
    pthread_mutex_unlock(&fifoMutex);

    // ...then for the last bank loaded to go on air
    sleepUntil(timeNs() + (2 * FSK4_HRC7000_BANK_NS));

    stopRefillThread();
    txRunning = false;
}

void Modulator::invertPhase(const bool status)
{
    invPhase = status;
}
