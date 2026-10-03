/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

#include "drivers/baseband/BK4819_priv.h"

using namespace std;

/**
 * BK4819 emulated on its serial bus: a register file, the log of the
 * register writes and the bytes clocked while the chip select was low.
 */
struct FakeChip {
    uint16_t regs[128];                     ///< Register file.
    vector<pair<uint8_t, uint16_t>> writes; ///< Register writes, in order.
    vector<uint8_t> frame; ///< Bytes of the current transaction.
    bool selected;         ///< Chip select asserted (low).
    int badFrames;         ///< Transactions that weren't 3 bytes.
};

static FakeChip chip;

static int fakeTransfer(const struct spiBus *bus, const void *txBuf,
                        void *rxBuf, const size_t size)
{
    (void)bus;

    for (size_t i = 0; i < size; i++) {
        const size_t pos = chip.frame.size();
        uint8_t byte = 0;

        if (txBuf != NULL)
            byte = static_cast<const uint8_t *>(txBuf)[i];

        if ((rxBuf != NULL) && (pos >= 1)) {
            const uint8_t reg = chip.frame[0] & ~BK4819_REG_READ;
            const uint16_t value = chip.regs[reg];
            byte = (pos == 1) ? (value >> 8) : (value & 0xFF);
            static_cast<uint8_t *>(rxBuf)[i] = byte;
        }

        chip.frame.push_back(byte);
    }

    return 0;
}

static int fakeSend(const struct spiBus *bus, const void *txBuf,
                    const size_t size)
{
    return fakeTransfer(bus, txBuf, NULL, size);
}

static int fakeReceive(const struct spiBus *bus, void *rxBuf, const size_t size)
{
    return fakeTransfer(bus, NULL, rxBuf, size);
}

static int fakePinMode(const struct gpioDev *dev, const uint8_t pin,
                       const uint16_t mode)
{
    (void)dev;
    (void)pin;
    (void)mode;
    return 0;
}

static void fakePinClear(const struct gpioDev *dev, const uint8_t pin)
{
    (void)dev;
    (void)pin;
    chip.selected = true;
    chip.frame.clear();
}

static void fakePinSet(const struct gpioDev *dev, const uint8_t pin)
{
    (void)dev;
    (void)pin;

    if (chip.selected) {
        if (chip.frame.size() != 3) {
            chip.badFrames++;
        } else if ((chip.frame[0] & BK4819_REG_READ) == 0) {
            const uint8_t reg = chip.frame[0];
            const uint16_t value = (chip.frame[1] << 8) | chip.frame[2];
            chip.regs[reg] = value;
            chip.writes.push_back({ reg, value });
        }
    }

    chip.selected = false;
}

static bool fakePinRead(const struct gpioDev *dev, const uint8_t pin)
{
    (void)dev;
    (void)pin;
    return !chip.selected;
}

// C++14 has no designated initializers: fields in declaration order
static const struct gpioApi fakePinApi = {
    fakePinMode,  // mode
    fakePinSet,   // set
    fakePinClear, // clear
    fakePinRead,  // read
};

static const struct gpioDev fakePort = {
    &fakePinApi, // api
    NULL,        // priv
};

static const struct spiOps fakeSpiOps = {
    fakeTransfer, // transfer
    fakeSend,     // send
    fakeReceive,  // receive
};

static const struct spiBus fakeSpi = {
    NULL,        // priv
    &fakeSpiOps, // ops
    NULL,        // mutex
};

static const struct BK4819 dev = {
    &fakeSpi,         // spi
    { &fakePort, 0 }, // scn
};

/**
 * Reset the emulated chip: every register at the given value, no writes.
 */
static void resetChip(uint16_t fill = 0)
{
    for (size_t i = 0; i < 128; i++)
        chip.regs[i] = fill;

    chip.writes.clear();
    chip.frame.clear();
    chip.selected = false;
    chip.badFrames = 0;
}

TEST_CASE("BK4819 register writes are a command byte and two data bytes",
          "[bk4819]")
{
    resetChip();
    bk4819_writeReg(&dev, 0x38, 0x04d0);

    REQUIRE(chip.badFrames == 0);
    REQUIRE(chip.writes.size() == 1);
    REQUIRE(chip.writes[0].first == 0x38);
    REQUIRE(chip.writes[0].second == 0x04d0);
    REQUIRE_FALSE(chip.selected);
}

TEST_CASE("BK4819 register reads set the read bit and return MSB first",
          "[bk4819]")
{
    resetChip();
    chip.regs[0x67] = 0x1234;

    REQUIRE(bk4819_readReg(&dev, 0x67) == 0x1234);
    REQUIRE(chip.badFrames == 0);
    REQUIRE(chip.writes.empty());
}

TEST_CASE("BK4819 masked writes keep the other bits", "[bk4819]")
{
    resetChip();
    chip.regs[0x43] = 0xffff;

    bk4819_maskSetRegister(&dev, 0x43, 0x00f0, 0x0050);

    REQUIRE(chip.regs[0x43] == 0xff5f);
    REQUIRE(chip.badFrames == 0);
}

TEST_CASE("BK4819 TX deviation sets REG_40", "[bk4819]")
{
    resetChip();
    bk4819_setTxDeviation(&dev, true, 0x4d2);
    REQUIRE(chip.regs[0x40] == 0x14d2);

    bk4819_setTxDeviation(&dev, false, 0x582);
    REQUIRE(chip.regs[0x40] == 0x0582);
}

TEST_CASE("BK4819 channel bandwidths match the vendor firmwares", "[bk4819]")
{
    // REG_43 values of the stock C62 and UV-K5 firmwares
    resetChip();
    bk4819_setBandwidth(&dev, BK4819_BW_12K5);
    REQUIRE(chip.regs[0x43] == 0x4048);

    bk4819_setBandwidth(&dev, BK4819_BW_25K);
    REQUIRE(chip.regs[0x43] == 0x3028);

    // and of the UV-K5 custom firmware
    bk4819_setBandwidth(&dev, BK4819_BW_6K25);
    REQUIRE(chip.regs[0x43] == 0x3658);
}

TEST_CASE("BK4819 filter and gain setters change only their fields", "[bk4819]")
{
    resetChip(0xffff);
    bk4819_setRfFilter(&dev, 2, 1);
    REQUIRE(chip.regs[0x43] == 0xa3ff);

    bk4819_setTxAudioFilter(&dev, 0);
    REQUIRE(chip.regs[0x43] == 0xa23f);

    bk4819_setRxAudioGain(&dev, 1, 0x3c);
    REQUIRE(chip.regs[0x48] == 0xf7cf);

    bk4819_setMicGain(&dev, 0x0a);
    REQUIRE(chip.regs[0x7d] == 0xffea);
}
