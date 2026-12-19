/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <catch2/catch_test_macros.hpp>

#include <cerrno>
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

static const struct BK4819Cfg testCfg = {
    BK4819_XTAL_26M, // xtal
    0xdf,            // paBias
    7,               // paGain1
    5,               // paGain2
    1,               // afDacGain
    0x19,            // micGain
};

static const struct BK4819 dev = {
    &fakeSpi,         // spi
    { &fakePort, 0 }, // scn
    &testCfg,         // cfg
};

static const struct BK4819Cfg cfg25M6 = {
    BK4819_XTAL_25M6, // xtal
    0xdf,             // paBias
    7,                // paGain1
    5,                // paGain2
    1,                // afDacGain
    0x19,             // micGain
};

/** A board with a 25.6 MHz reference, of the other family of constants. */
static const struct BK4819 dev25M6 = {
    &fakeSpi,         // spi
    { &fakePort, 0 }, // scn
    &cfg25M6,         // cfg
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

TEST_CASE("BK4819 AF output selects only the output field", "[bk4819]")
{
    resetChip(0x6040);
    bk4819_setAfOutput(&dev, BK4819_AF_FM);
    REQUIRE(chip.regs[0x47] == 0x6140);

    bk4819_setAfOutput(&dev, BK4819_AF_BYPASS);
    REQUIRE(chip.regs[0x47] == 0x6940);
}

TEST_CASE("BK4819 bypass audio turns the audio processing off", "[bk4819]")
{
    resetChip();
    bk4819_setAudioMode(&dev, BK4819_AUDIO_BYPASS);

    REQUIRE(chip.regs[0x2b] == 0x0707);            // AF filters off
    REQUIRE((chip.regs[0x47] & 0x0003) == 0x0003); // TX filter bypassed
    REQUIRE((chip.regs[0x4b] & 0x0020) != 0);      // ALC off
    REQUIRE(chip.regs[0x40] == 0);                 // deviation left alone
}

TEST_CASE("BK4819 voice audio restores the init values", "[bk4819]")
{
    resetChip();
    bk4819_setAudioMode(&dev, BK4819_AUDIO_BYPASS);
    bk4819_setAudioMode(&dev, BK4819_AUDIO_VOICE);

    REQUIRE(chip.regs[0x2b] == 0);
    REQUIRE((chip.regs[0x47] & 0x0003) == 0);
    REQUIRE(chip.regs[0x40] == 0x14d2);
    REQUIRE(chip.regs[0x43] == 0x4048);
    REQUIRE((chip.regs[0x48] & 0x0ff0) == 0x03c0);
    REQUIRE((chip.regs[0x7d] & 0x001f) == testCfg.micGain);
}

TEST_CASE("BK4819 init resets the chip and applies the board values",
          "[bk4819]")
{
    resetChip();
    chip.regs[0x30] = 0x1234;

    REQUIRE(bk4819_init(&dev) == 0);
    REQUIRE(chip.badFrames == 0);

    // Soft reset first, then back to normal operation
    REQUIRE(chip.writes.size() > 2);
    REQUIRE(chip.writes[0] == make_pair<uint8_t, uint16_t>(0x00, 0x8000));
    REQUIRE(chip.writes[1] == make_pair<uint8_t, uint16_t>(0x00, 0x0000));

    // PA bias and gains, PACTL on
    REQUIRE(chip.regs[0x36] == 0xdfbd);
    REQUIRE((chip.regs[0x48] & 0x000f) == testCfg.afDacGain);
    REQUIRE((chip.regs[0x7d] & 0x001f) == testCfg.micGain);

    // The power-up paths are put back after the microphone settles
    REQUIRE(chip.regs[0x30] == 0x1234);
}

TEST_CASE("BK4819 init refuses a reference it can't select", "[bk4819]")
{
    resetChip();
    REQUIRE(bk4819_init(&dev25M6) == -ENOTSUP);
    REQUIRE(chip.writes.empty());
}

TEST_CASE("BK4819 frequencies are set in 10 Hz units", "[bk4819]")
{
    resetChip();
    bk4819_setFrequency(&dev, 145500000);

    REQUIRE(chip.regs[0x39] == 0x00de);
    REQUIRE(chip.regs[0x38] == 0x03f0);
}

TEST_CASE("BK4819 RX and TX power up their paths", "[bk4819]")
{
    resetChip();
    bk4819_enableRx(&dev);
    REQUIRE((chip.regs[0x30] & 0x0020) != 0); // RX link
    REQUIRE((chip.regs[0x30] & 0x0002) == 0); // no TX DSP

    bk4819_enableTx(&dev);
    REQUIRE((chip.regs[0x30] & 0x0002) != 0); // TX DSP
    REQUIRE((chip.regs[0x30] & 0x0004) != 0); // microphone ADC

    bk4819_disableRtx(&dev);
    REQUIRE(chip.regs[0x30] == 0x0200); // only the AF DAC
}

TEST_CASE("BK4819 RSSI is converted to dBm", "[bk4819]")
{
    resetChip();
    chip.regs[0x67] = 0x0100; // 256 half-dB steps
    REQUIRE(bk4819_getRssi(&dev) == -32);

    chip.regs[0x67] = 0xfe00 | 0x0050; // reserved bits ignored
    REQUIRE(bk4819_getRssi(&dev) == -120);
}

TEST_CASE("BK4819 CTCSS words follow the reference", "[bk4819]")
{
    // freq * 20.64888, or 20.97152 for 12.8/19.2/25.6/38.4 MHz, per Hz
    const uint16_t tones[] = { 670, 1000, 1318, 2503, 2541 };
    const uint16_t words26[] = { 1383, 2064, 2721, 5168, 5246 };
    const uint16_t words25[] = { 1405, 2097, 2764, 5249, 5328 };

    for (size_t i = 0; i < 5; i++) {
        resetChip();
        bk4819_enableRxCtcss(&dev, tones[i]);
        REQUIRE(chip.regs[0x07] == words26[i]);

        bk4819_enableRxCtcss(&dev25M6, tones[i]);
        REQUIRE(chip.regs[0x07] == words25[i]);
    }
}

TEST_CASE("BK4819 TX CTCSS sets its gain", "[bk4819]")
{
    resetChip();
    bk4819_enableTxCtcss(&dev, 1000, 65);

    REQUIRE(chip.regs[0x51] == 0x9041); // enable, CTCSS mode, gain 65
    REQUIRE(chip.regs[0x07] == 2064);

    bk4819_disableTxCtcss(&dev);
    REQUIRE(chip.regs[0x51] == 0x1041);
}

TEST_CASE("BK4819 reports CTCSS detection", "[bk4819]")
{
    resetChip();
    REQUIRE_FALSE(bk4819_getCtcss(&dev));
    chip.regs[0x0c] = 0x0400;
    REQUIRE(bk4819_getCtcss(&dev));
}

TEST_CASE("BK4819 tone words follow the reference", "[bk4819]")
{
    // freq * 10.32444, or 10.48576 for 12.8/19.2/25.6/38.4 MHz, rounded
    resetChip();
    bk4819_enableTxTone(&dev, 1750, 40);
    REQUIRE(chip.regs[0x71] == 18068);
    REQUIRE(chip.regs[0x70] == (0x8000 | (40 << 8)));
    REQUIRE((chip.regs[0x30] & 0x0004) == 0); // microphone muted

    bk4819_enableTxTone(&dev25M6, 1750, 40);
    REQUIRE(chip.regs[0x71] == 18350);

    bk4819_disableTxTone(&dev);
    REQUIRE((chip.regs[0x70] & 0x8000) == 0);
    REQUIRE((chip.regs[0x30] & 0x0004) != 0); // microphone back
}

extern "C" const struct gpioApi gpioBK4819_ops;

static const struct gpioDev bkGpio = {
    &gpioBK4819_ops, // api
    &dev,            // priv
};

TEST_CASE("BK4819 GPIO outputs drive their REG_33 latch", "[bk4819][gpio]")
{
    resetChip(0xffff);

    // Pin 4: direction bit 10, output bit 2
    REQUIRE(gpioDev_setMode(&bkGpio, 4, OUTPUT) == 0);
    REQUIRE(chip.regs[0x33] == 0xfbfb);

    gpioDev_set(&bkGpio, 4);
    REQUIRE(chip.regs[0x33] == 0xfbff);

    gpioDev_clear(&bkGpio, 4);
    REQUIRE(chip.regs[0x33] == 0xfbfb);
}

TEST_CASE("BK4819 GPIO inputs keep the output latch", "[bk4819][gpio]")
{
    resetChip(0x0040);

    REQUIRE(gpioDev_setMode(&bkGpio, 0, INPUT) == 0);
    REQUIRE(chip.regs[0x33] == 0x4040);

    chip.regs[0x0a] = 0x0040;
    REQUIRE(gpioDev_read(&bkGpio, 0));
    chip.regs[0x0a] = 0;
    REQUIRE_FALSE(gpioDev_read(&bkGpio, 0));
}

TEST_CASE("BK4819 GPIO rejects bad pins and modes", "[bk4819][gpio]")
{
    resetChip();
    REQUIRE(gpioDev_setMode(&bkGpio, 7, OUTPUT) == -EINVAL);
    REQUIRE(gpioDev_setMode(&bkGpio, 0, ANALOG) == -ENOTSUP);
    REQUIRE(chip.writes.empty());
}
