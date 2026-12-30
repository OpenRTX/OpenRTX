/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 * 
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef HRCx000_H
#define HRCx000_H

#include <algorithm>
#include "peripherals/gpio.h"
#include "peripherals/spi.h"
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <array>
#include <bitset>

/**
 * Configuration options for analog FM mode.
 * Each option is tied to a particular bit of the Configuration register 0x34.
 */
enum class FmConfig : uint8_t
{
    BPF_EN      = 1 << 7,   ///< Enable band-pass filter.
    COMP_EN     = 1 << 6,   ///< Enable compression.
    PREEMPH_EN  = 1 << 5,   ///< Enable preemphasis on TX, de-emphasis on RX.
    BW_25kHz    = 1 << 4,   ///< 25kHz TX bandwidth.
    RX_BW_25kHz = 1 << 2,   ///< 25kHz RX bandwidth (HR_C6000)
    BW_12p5kHz  = 0,        ///< 12.5kHz TX bandwidth.
};

/**
 * Audio input selection for both DMR and FM operation.
 */
enum class TxAudioSource
{
    MIC,        ///< Audio source is microphone.
    LINE_IN     ///< Audio source is "line in", e.g. tone generator.
};

class ScopedChipSelect;

/**
 * 4FSK symbol transmission of the HR_Cx000 chips, whichever the chip: they
 * shape and modulate the symbols themselves, in their physical layer mode.
 */
class Cx000_SymbolTx
{
public:

    static constexpr size_t SYMBOL_SLOT_BYTES = 36;     ///< 144 symbols, 30 ms

    /**
     * Start sending symbols: both slot buffers hold idle symbols and the
     * chip's slot clock starts, raising the timeslot interrupt every 30 ms.
     * Set the modulation amplitudes first: the symbols use the two-point pair
     * (setModAmplitude()).
     */
    virtual void startSymbolTx() = 0;

    /**
     * Give the chip the symbols of one slot, sent in the slot after a
     * timeslot interrupt.
     *
     * @param interrupt: timeslot interrupts since startSymbolTx(), from 1.
     * @param symbols: SYMBOL_SLOT_BYTES bytes of dibits, first symbol in the
     * high bits: +1 is 00, +3 01, -1 10, -3 11.
     */
    virtual void writeSymbolSlot(const uint32_t interrupt,
                                 const uint8_t *symbols) = 0;

    /**
     * Stop sending symbols and put back the registers startSymbolTx() changed.
     */
    virtual void stopSymbolTx() = 0;

protected:

    ~Cx000_SymbolTx() = default;
};

/**
 * Scale one value of the two-point modulation pair (setModAmplitude()),
 * calibrated for DMR's outer deviation of 1944 Hz, to the 2400 Hz of M17. The
 * deviation is linear in the pair: measured on an MD-UV390 at 445.975 MHz,
 * 2400 Hz is at 1.21 times the DMR value.
 *
 * @param dmr: calibration value for DMR.
 * @return the value for M17, at most 255.
 */
static inline uint8_t scaleModToM17(const uint8_t dmr)
{
    const uint32_t m17 = (dmr * 2400u + 1944u / 2u) / 1944u;
    return (m17 > UINT8_MAX) ? UINT8_MAX : static_cast< uint8_t >(m17);
}

/**
 * Generic driver for HR_C5000/HR_C6000 "baseband" chip.
 */
template< class M >
class HR_Cx000 : public Cx000_SymbolTx
{
public:

    /**
     * Constructor.
     *
     * @param uSpi: pointer to SPI device for "user" SPI interface.
     * @param uCs: gpioPin object for "user" SPI chip select.
     */
    HR_Cx000(const struct spiBus *uSpi, const struct gpioPin uCs) : uSpi(uSpi), uCs(uCs)
    {
        // Configure chip select pin
        gpioPin_setMode(&uCs, OUTPUT);
        gpioPin_set(&uCs);
    }

    /**
     * Destructor.
     * When called it shuts down the baseband chip.
     */
    ~HR_Cx000()
    {
        terminate();
        gpioPin_setMode(&uCs, INPUT);
    }

    /**
     * Initialise the baseband chip.
     */
    void init();

    /**
     * Shutdown the baseband chip.
     */
    void terminate();

    /**
     * Set value for two-point modulation offset adjustment. This value usually
     * is stored in radio calibration data.
     *
     * @param offset: value for modulation offset adjustment.
     */
    void setModOffset(const uint16_t offset);

    /**
     * Set values for two-point modulation amplitude adjustment. These values
     * usually are stored in radio calibration data.
     *
     * @param iAmp: value for modulation offset adjustment.
     * @param qAmp: value for modulation offset adjustment.
     */
    inline void setModAmplitude(const uint8_t iAmp, const uint8_t qAmp)
    {
        writeReg(M::CONFIG, 0x45, iAmp);    // Mod2 magnitude
        writeReg(M::CONFIG, 0x46, qAmp);    // Mod1 magnitude
    }

    /**
     * Set value for FM-mode modulation factor, a value dependent on bandwidth.
     *
     * @param mf: value for FM modulation factor.
     */
    inline void setModFactor(const uint8_t mf)
    {
        writeReg(M::CONFIG, 0x35, mf);      // FM modulation factor
        writeReg(M::CONFIG, 0x3F, 0x07);    // FM Limiting modulation factor (HR_C6000)
    }

    /**
     * Set the gain of the audio DAC stage, each step corresponds to an 1.5dB
     * variation.
     *
     * @param gain: gain value. Allowed range is from -31 to +31.
     */
    void setDacGain(int8_t gain);

    /**
     * Set the gain for the incoming audio from both the microphone and line-in
     * sources. This value affects the modulation level in analog FM mode and
     * it must be correctly tuned to avoid distorsions.
     *
     * HR_C5000 gain ranges from -34.5dB to +12dB
     * HR_C6000 gain ranges from -12dB to +36dB
     *
     * @param value: gain value in dB.
     */
    void setInputGain(int8_t value);

    /**
     * Configure chipset for DMR operation.
     */
    void dmrMode();

    /**
     * Configure chipset for analog FM operation.
     */
    void fmMode();

    /**
     * Start analog FM transmission.
     *
     * @param source: audio source for TX.
     * @param cfg: TX configuration parameters, e.g. bandwidth.
     */
    void startAnalogTx(const TxAudioSource source, const FmConfig cfg);

    /**
     * Stop analog FM transmission.
     */
    void stopAnalogTx();

    /**
     * Configure analog FM reception. On the HR_C6000, register 0x34 bit 2
     * selects the RX low pass filter, 2.55kHz for 12.5kHz channels or 3kHz for
     * 25kHz ones, and bit 5 the de-emphasis. HR_C6000 datasheet, pages 56 and
     * 71-72:
     * https://github.com/OpenRTX/OpenRTX-external-docs/blob/main/Datasheets%20and%20refmans/HR_Cx000/HR_C6000_translated.pdf
     *
     * @param cfg: RX configuration parameters, e.g. bandwidth.
     */
    inline void setAnalogRxConfig(const FmConfig cfg)
    {
        writeReg(M::CONFIG, 0x34, static_cast< uint8_t >(cfg));
    }

    /**
     * Set the value of a configuration register.
     *
     * @param reg: register number.
     * @param value: new register value.
     */
    inline void writeCfgRegister(const uint8_t reg, const uint8_t value)
    {
        writeReg(M::CONFIG, reg, value);
    }

    /**
     * Get the current value of a configuration register.
     *
     * @param reg: register number.
     * \return current value of the register.
     */
    inline uint8_t readCfgRegister(const uint8_t reg)
    {
        return readReg(M::CONFIG, reg);
    }

    /**
     * Send audio to the DAC FIFO for playback via the "OpenMusic" mode.
     * This function assumes that audio chunk is composed of 64 bytes.
     *
     * @param audio: pointer to a 64 byte audio chunk.
     */
    inline void sendAudio(const uint8_t *audio)
    {
        uint8_t cmd[2];

        cmd[0] = 0x03;
        cmd[1] = 0x00;

        ScopedChipSelect cs(uSpi, uCs);
        spiBus_send(uSpi, cmd, 2);
        spiBus_send(uSpi, audio, 64);
    }

    void startSymbolTx() override;
    void writeSymbolSlot(const uint32_t interrupt,
                         const uint8_t *symbols) override;
    void stopSymbolTx() override;

private:

    /**
     * Helper function for register writing.
     *
     * @param opMode: "operating mode" specifier, see datasheet for details.
     * @param addr: register number.
     * @param value: value to be written.
     */
    void writeReg(const M opMode, const uint8_t addr, const uint8_t value)
    {
        uint8_t data[3];

        data[0] = static_cast< uint8_t >(opMode);
        data[1] = addr;
        data[2] = value;

        if(opMode == M::CONFIG)
        {
            cfgValues[addr] = value;
            cfgWritten.set(addr);
        }

        ScopedChipSelect cs(uSpi, uCs);
        spiBus_send(uSpi, data, 3);
    }

    /**
     * Helper function for register reading.
     *
     * @param opMode: "operating mode" specifier, see datasheet for details.
     * @param addr: register number.
     * @return current value of the addressed register.
     */
    uint8_t readReg(const M opMode, const uint8_t addr)
    {
        uint8_t cmd[3];
        uint8_t ret[3];

        cmd[0] = SPI_FLAGS_READ | static_cast< uint8_t >(opMode);
        cmd[1] = addr;
        cmd[2] = 0x00;

        ScopedChipSelect cs(uSpi, uCs);
        spiBus_transfer(uSpi, cmd, ret, 3);

        return ret[2];
    }

    /**
     * Send a configuration sequence to the chipset. Configuration sequences are
     * blocks of data sent contiguously.
     *
     * @param seq: pointer to the configuration sequence to be sent.
     * @param len: length of the configuration sequence.
     */
    void sendSequence(const uint8_t *seq, const size_t len)
    {
        // A sequence is a page, its first register and the values from there
        if(seq[0] == static_cast< uint8_t >(M::CONFIG))
        {
            std::copy(&seq[2], &seq[len], &cfgValues[seq[1]]);
            for(size_t i = 2; i < len; i++)
                cfgWritten.set(seq[1] + i - 2);
        }

        ScopedChipSelect cs(uSpi, uCs);
        spiBus_send(uSpi, seq, len);
    }

    /**
     * Write a block of RAM.
     *
     * @param opMode: register page.
     * @param addr: start address.
     * @param data: bytes to write.
     * @param len: number of bytes.
     */
    void writeRam(const M opMode, const uint8_t addr, const uint8_t *data,
                  const size_t len)
    {
        const uint8_t cmd[2] = { static_cast< uint8_t >(opMode), addr };

        ScopedChipSelect cs(uSpi, uCs);
        spiBus_send(uSpi, cmd, sizeof(cmd));
        spiBus_send(uSpi, data, len);
    }

    /**
     * Registers of the symbol transmission that only one of the chips needs.
     */
    void setupSymbolTx();

    /**
     * Set the FM TX soft limiter, which caps the peak deviation, for the
     * bandwidth selected in a TX configuration.
     *
     * @param cfg: TX configuration parameters, of which only the bandwidth
     * is used.
     */
    void setModLimit(const FmConfig cfg);

    /*
     * FM TX limiter values, register 0x3F (HR_C6000 datasheet, pages 54 and
     * 73). The datasheet gives no units; measured on a CS7000-PLUS, the peak
     * deviation is capped at 2.24kHz with 0x04 and 4.26kHz with 0x08, and 0x08
     * keeps a 25kHz channel within 16kHz occupied bandwidth even when
     * overdriven. Datasheet:
     * https://github.com/OpenRTX/OpenRTX-external-docs/blob/main/Datasheets%20and%20refmans/HR_Cx000/HR_C6000_translated.pdf
     */
    static constexpr uint8_t FM_LIMIT_12P5 = 0x04;
    static constexpr uint8_t FM_LIMIT_25   = 0x08;

protected:

    enum SpiFlags
    {
        SPI_FLAGS_READ = 0x80,    ///< Do a read transaction
        SPI_FLAGS_EXTD = 0x40,    ///< Use 16-bit addressing (HR_C6000 only)
    };

    /**
     * Get the value of a configuration register: the one last written to it,
     * as some registers read back otherwise (0x10, 0x34 and 0x81 on the
     * HR_C6000), or the one read if it never was.
     *
     * @param reg: register number.
     * @return value of the register.
     */
    uint8_t cfgRegister(const uint8_t reg)
    {
        return cfgWritten.test(reg) ? cfgValues[reg] : readCfgRegister(reg);
    }

    /**
     * Write a configuration register for the time of an operating mode: its
     * value from before comes back with restoreCfgRegisters().
     *
     * @param reg: register number.
     * @param value: new register value.
     */
    void changeCfgRegister(const uint8_t reg, const uint8_t value)
    {
        if(changedCount < changedRegs.size())
            changedRegs[changedCount++] = { reg, cfgRegister(reg) };

        writeReg(M::CONFIG, reg, value);
    }

    /**
     * Put back the registers written with changeCfgRegister(), last one first.
     */
    void restoreCfgRegisters()
    {
        while(changedCount > 0)
        {
            changedCount--;
            writeReg(M::CONFIG, changedRegs[changedCount].reg,
                     changedRegs[changedCount].value);
        }
    }

    const struct spiBus *uSpi;
    const struct gpioPin uCs;

private:

    struct CfgRegister
    {
        uint8_t reg;
        uint8_t value;
    };

    std::array< uint8_t, 256 >   cfgValues;     ///< Configuration registers as written
    std::bitset< 256 >           cfgWritten;    ///< Which of them were written
    std::array< CfgRegister, 8 > changedRegs;   ///< To put back after a mode
    size_t                       changedCount = 0;
};

/**
 * \internal
 * Specialisation of logical OR operator to allow composition of FmConfig fields.
 * This allows to have code like: "FmConfig::BPF_EN | FmConfig::WB_MODE"
 */
FmConfig operator |(FmConfig lhs, FmConfig rhs);

/**
 * \internal
 * RAII class for chip select management.
 */
class ScopedChipSelect
{
public:

    /**
     * Constructor.
     * When called it acquires exclusive ownership on the "user" SPI bus and
     * brings the  HR_C5000/HR_C6000 chip select to logical low.
     *
     * @param dev: pointer to device interface.
     */
    ScopedChipSelect(const struct spiBus *spi, const struct gpioPin& cs);

    /**
     * Destructor.
     * When called it brings the  HR_C5000/HR_C6000 chip select to logical high,
     * and releases exclusive ownership on the "user" SPI bus.
     */
    ~ScopedChipSelect();

private:
    const struct spiBus *spi;
    const struct gpioPin& cs;
};

#endif // HRCx000_H
