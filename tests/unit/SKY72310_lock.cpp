/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <catch2/catch_test_macros.hpp>

#include <cerrno>
#include <chrono>
#include <cstdint>

#include "drivers/baseband/SKY72310.h"
#include "peripherals/gpio.h"
#include "peripherals/spi.h"

/*
 * Fake gpio port: the lock detect pin reads low for a programmable number of
 * reads, then high. A negative count keeps it low forever, and lowEvery makes
 * every n-th read low to emulate the pulses of a loop that is out of lock.
 */
static constexpr uint8_t CS_PIN = 1;
static constexpr uint8_t LD_PIN = 2;

static constexpr int STABLE_POLLS = 10; // LD_STABLE_POLLS of the driver

static int readsBeforeLock = 0;
static int lowEvery = 0;
static int ldReads = 0;
static uint16_t pinMode[16] = { 0 };
static int spiWrites = 0;

static int fakeMode(const struct gpioDev *dev, const uint8_t pin,
                    const uint16_t mode)
{
    (void)dev;
    pinMode[pin] = mode;
    return 0;
}

static void fakeSet(const struct gpioDev *dev, const uint8_t pin)
{
    (void)dev;
    (void)pin;
}

static void fakeClear(const struct gpioDev *dev, const uint8_t pin)
{
    (void)dev;
    (void)pin;
}

static bool fakeRead(const struct gpioDev *dev, const uint8_t pin)
{
    (void)dev;
    REQUIRE(pin == LD_PIN);

    ldReads += 1;
    if (readsBeforeLock < 0)
        return false;

    // Out-of-lock pulse: one read out of lowEvery is low
    if ((lowEvery > 0) && ((ldReads % lowEvery) == 0))
        return false;

    return (ldReads > readsBeforeLock);
}

static int fakeSpiTransfer(const struct spiDevice *dev, const void *txBuf,
                           void *rxBuf, const size_t size)
{
    (void)dev;
    (void)txBuf;
    (void)rxBuf;
    (void)size;
    spiWrites += 1;
    return 0;
}

static const struct gpioApi fakeApi = { fakeMode, fakeSet, fakeClear,
                                        fakeRead };
static const struct gpioDev fakePort = { &fakeApi, nullptr };
static const struct spiDevice fakeSpi = { fakeSpiTransfer, nullptr, nullptr };

static const struct sky73210 pllWithLd = { &fakeSpi,
                                           { &fakePort, CS_PIN },
                                           { &fakePort, LD_PIN },
                                           16800000 };

static const struct sky73210 pllNoLd = { &fakeSpi,
                                         { &fakePort, CS_PIN },
                                         { nullptr, 0 },
                                         16800000 };

static void reset(int lockAfter)
{
    readsBeforeLock = lockAfter;
    lowEvery = 0;
    ldReads = 0;
    spiWrites = 0;
    for (auto &m : pinMode)
        m = 0xFF;
}

TEST_CASE("SKY72310 init configures the lock detect pin as pulled-up input",
          "[sky72310][pll]")
{
    reset(0);
    SKY73210_init(&pllWithLd, 16);

    REQUIRE(pinMode[CS_PIN] == OUTPUT);
    REQUIRE(pinMode[LD_PIN] == INPUT_PULL_UP);
    REQUIRE(spiWrites == 4);
}

TEST_CASE("SKY72310 init without lock detect pin touches only chip select",
          "[sky72310][pll]")
{
    reset(0);
    SKY73210_init(&pllNoLd, 16);

    REQUIRE(pinMode[CS_PIN] == OUTPUT);
    REQUIRE(pinMode[LD_PIN] == 0xFF);
    REQUIRE(spiWrites == 4);
}

TEST_CASE("SKY72310 lock wait returns once LD has been high for ten polls",
          "[sky72310][pll]")
{
    reset(3);

    REQUIRE(SKY73210_waitLock(&pllWithLd, 5000) == 0);
    REQUIRE(ldReads == 3 + STABLE_POLLS);
}

TEST_CASE("SKY72310 lock wait confirms a loop which is already locked",
          "[sky72310][pll]")
{
    reset(0);
    REQUIRE(SKY73210_waitLock(&pllWithLd, 5000) == 0);
    REQUIRE(ldReads == STABLE_POLLS);
}

TEST_CASE("SKY72310 lock wait ignores an LD output that keeps pulsing low",
          "[sky72310][pll]")
{
    // High for nine polls out of ten: never stable for the whole window
    reset(0);
    lowEvery = STABLE_POLLS;

    REQUIRE(SKY73210_waitLock(&pllWithLd, 5000) == -ETIMEDOUT);
    REQUIRE(ldReads == 51);
}

TEST_CASE("SKY72310 lock wait times out while LD stays low", "[sky72310][pll]")
{
    reset(-1);
    auto start = std::chrono::steady_clock::now();
    REQUIRE(SKY73210_waitLock(&pllWithLd, 5000) == -ETIMEDOUT);
    auto elapsed = std::chrono::steady_clock::now() - start;

    // One read before each 100us poll interval, plus the final one
    REQUIRE(ldReads == 51);
    REQUIRE(elapsed >= std::chrono::microseconds(5000));
}

TEST_CASE("SKY72310 lock wait with zero timeout samples LD once and expires",
          "[sky72310][pll]")
{
    reset(-1);
    REQUIRE(SKY73210_waitLock(&pllWithLd, 0) == -ETIMEDOUT);
    REQUIRE(ldReads == 1);

    // One sample is not enough to confirm the lock
    reset(0);
    REQUIRE(SKY73210_waitLock(&pllWithLd, 0) == -ETIMEDOUT);
    REQUIRE(ldReads == 1);
}
