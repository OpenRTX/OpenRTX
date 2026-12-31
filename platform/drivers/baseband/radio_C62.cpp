/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <hwconfig.h>
#include <interfaces/nvmem.h>
#include <interfaces/radio.h>
#include <interfaces/delays.h>

#include <algorithm>

#include "calibration/calib_C62.h"
#include "drivers/baseband/BK4819.h"
#include "radioUtils.h"

#include <zephyr/drivers/pwm.h>
#include <zephyr/kernel.h>

static const rtxStatus_t
    *config; // Pointer to data structure with radio configuration

static enum opstatus radioStatus; // Current operating status
static enum opmode radioMode;     // Current operating mode
static enum Band txBand;          // Band of the PA in use, during TX
static bool rxCtcss;              // RX CTCSS detector set up
static bool cwKeyDown;            // CW key down, while transmitting
static bool usbRx;                // Receiver set up for USB
static bool afOn;                 // AF output on, for the speaker

/*
 * Time for the RF switches and the PLL to settle before RX or TX. Not from a
 * datasheet: the value of the first C62 port.
 */
static constexpr uint32_t RF_SETTLE_MS = 5;

/*
 * APC PWM period: 100 kHz, as in the stock firmware. At 1 kHz the APC voltage
 * follows the ripple and the output power stops tracking the duty cycle.
 */
static constexpr uint32_t APC_PWM_PERIOD_NS = 10000;

/* TX powers of the low and high calibration settings, in mW */
static constexpr uint32_t TX_POWER_LOW = 1000;
static constexpr uint32_t TX_POWER_HIGH = 5000;

/*
 * CTCSS TX gain of the stock C62 firmware, REG_51 <6:0> "CTCSS/CDCSS Tx Gain1
 * Tuning" (0 = min, 127 = max) in the BK4819 notes of
 * https://github.com/egzumer/uv-k5-firmware-custom/blob/7607f0a4bd6203d1f06b70556fc1ce0d7399d6b3/driver/bk4819.c#L463-L471
 */
static constexpr uint8_t CTCSS_TX_GAIN = 65;

// Use the same gain as the CTCSS tone for the tone burst
static constexpr uint16_t TONE_BURST_FREQ = 1750;
static constexpr uint8_t TONE_BURST_GAIN = 65;

// CW keyed tone in F2A. A1A is received in USB this much below the channel,
// to beat at the same pitch.
static constexpr uint16_t CW_TONE_FREQ = 700;
// Gain of its own: the TX pre-emphasis gives a 700 Hz tone less deviation
// than the 1750 Hz burst. CW always transmits at 12.5 kHz, where 30 deviates
// 1.6 kHz, measured off air with an RTL-SDR.
static constexpr uint8_t CW_TONE_GAIN = 30;

/*
 * CW key edges, against key clicks: a raised cosine over 4 ms, the level in
 * 1/256 of full scale at each 500 us step, applied to the APC in A1A and to
 * the tone gain in F2A.
 */
static constexpr uint16_t KEY_RAMP[] = {
    0, 10, 37, 79, 128, 177, 219, 246, 256,
};
static constexpr uint16_t KEY_RAMP_FULL = 256;
static constexpr int32_t KEY_RAMP_STEP_US = 500;

/*
 * C62 BK4819 settings for M17, on top of the audio bypass mode, from the
 * A36Plus profile: https://wiki.m17foundation.org/index.php?title=A36Plus
 */
// Raw deviation tuning (not Hz), set for the TX DAC gain in hwconfig.c
static constexpr uint16_t M17_TX_DEVIATION = 0x582;
static constexpr uint8_t M17_RF_BW = 7;          // 4.5 kHz
static constexpr uint8_t M17_RF_BW_WEAK = 4;     // 3.75 kHz
static constexpr uint8_t M17_TX_LPF2_BW = 0;     // 3 kHz
static constexpr uint8_t M17_RX_AUDIO_GAIN1 = 1; // -6 dB
static constexpr uint8_t M17_RX_AUDIO_GAIN2 = 0x3f;
static constexpr uint8_t M17_MIC_GAIN = 0;

/*
 * M17_TX_DEVIATION was set on a radio whose 12.5 kHz deviation calibration
 * was M17_TX_DEV_REF; each radio scales it by its own. Every C2 and C62
 * dumped so far carries that factory default at every point.
 */
static constexpr uint32_t M17_TX_DEV_REF = 1250;
// REG_40 deviation tuning range
static constexpr uint32_t TX_DEV_MAX = 4095;

static struct C62Calib calData;  // TX calibration
static struct C62CalPoint txCal; // TX calibration at the TX frequency
static uint32_t txApcPulse;      // APC pulse of the TX power, in ns

/**
 * Set the TX power control (APC) voltage through the PWM on pin A03.
 *
 * @param pulse: PWM pulse width, in ns, up to APC_PWM_PERIOD_NS; zero turns
 * the PWM output off.
 */
static void setApcPulse(const uint32_t pulse)
{
    int ret = pwm_set_dt(&pwm_rf_apc, APC_PWM_PERIOD_NS, pulse);

    if (ret < 0)
        printk("Failed to set TX power PWM: %d\n", ret);
}

/**
 * Set the TX power control (APC) voltage through the PWM on pin A03.
 *
 * @param duty: duty cycle, in percent; zero turns the PWM output off.
 */
static void setApc(const uint32_t duty)
{
    setApcPulse((APC_PWM_PERIOD_NS * duty) / 100);
}

/**
 * Check whether the transmission is CW with the carrier keyed (A1A).
 */
static bool cwA1a()
{
    return (radioMode == OPMODE_CW) && (config->cwEmission == CW_A1A);
}

/**
 * Set the TX power. The TX calibration gives the APC duty cycles of the low
 * and high power settings at the TX frequency; the power is interpolated
 * linearly between them, as on the MD-3x0 and MD-UV3x0.
 *
 * @param power: TX power, in mW.
 */
static void setTxPower(const uint32_t power)
{
    const float span = TX_POWER_HIGH - TX_POWER_LOW;
    const uint32_t pwr = std::min(std::max(power, TX_POWER_LOW), TX_POWER_HIGH);
    const float lo = txCal.loPwr;
    const float hi = txCal.hiPwr;
    const float duty = lo + ((hi - lo) * (pwr - TX_POWER_LOW) / span);

    // Rounded to the nearest percent
    txApcPulse = (APC_PWM_PERIOD_NS * static_cast<uint32_t>(duty + 0.5f)) / 100;

    // A1A with the key up: no carrier until the key goes down
    if (cwA1a() && !cwKeyDown)
        setApcPulse(0);
    else
        setApcPulse(txApcPulse);
}

/**
 * M17 TX deviation for the radio's 12.5 kHz deviation calibration at the TX
 * frequency.
 *
 * @return REG_40 deviation tuning.
 */
static uint16_t m17TxDeviation()
{
    uint32_t dev = M17_TX_DEVIATION * txCal.txDevNarrow;

    dev /= M17_TX_DEV_REF;

    return std::min(dev, TX_DEV_MAX);
}

/**
 * Turn the LNAs, the PAs, the APC voltage and the TX LED off. The LNA enables
 * are active low.
 */
static void rfSwitchesOff()
{
    gpioDev_set(LNA_VHF_EN);
    gpioDev_set(LNA_UHF_EN);
    gpioDev_clear(PA_VHF_EN);
    gpioDev_clear(PA_UHF_EN);
    setApc(0);
    gpioDev_clear(ALC_TX_LED_EN);
}

void radio_init(const rtxStatus_t *rtxState)
{
    config = rtxState;
    radioStatus = OFF;
    radioMode = OPMODE_FM;

    nvm_readCalibData(&calData);

    bk4819_setAfOutput(&c62_bk4819, BK4819_AF_MUTE);

    gpioDev_setMode(LNA_VHF_EN, OUTPUT);
    gpioDev_setMode(LNA_UHF_EN, OUTPUT);
    gpioDev_setMode(PA_VHF_EN, OUTPUT);
    gpioDev_setMode(PA_UHF_EN, OUTPUT);
    gpioDev_setMode(ALC_TX_LED_EN, OUTPUT);
    rfSwitchesOff();
}

void radio_terminate()
{
    radio_disableRtx();
}

void radio_setOpmode(const enum opmode mode)
{
    // The core calls this before disabling the old mode: unkey first
    radio_disableRtx();

    if (mode == OPMODE_M17) {
        bk4819_setAudioMode(&c62_bk4819, BK4819_AUDIO_BYPASS);
        // 12.5 kHz bandwidth mode; the M17 filters then replace its filters
        bk4819_setBandwidth(&c62_bk4819, BK4819_BW_12K5);
        bk4819_setRfFilter(&c62_bk4819, M17_RF_BW, M17_RF_BW_WEAK);
        bk4819_setTxAudioFilter(&c62_bk4819, M17_TX_LPF2_BW);
        bk4819_setRxAudioGain(&c62_bk4819, M17_RX_AUDIO_GAIN1,
                              M17_RX_AUDIO_GAIN2);
        bk4819_setMicGain(&c62_bk4819, M17_MIC_GAIN);
    } else {
        bk4819_setAudioMode(&c62_bk4819, BK4819_AUDIO_VOICE);
    }

    radioMode = mode;
}

bool radio_checkRxDigitalSquelch()
{
    // The detector flag follows the last tone set, used or not
    if (!rxCtcss)
        return false;

    return bk4819_getCtcss(&c62_bk4819);
}

void radio_enableAfOutput()
{
    // Only the RTX to speaker path opens it: FM, and CW in FM or USB
    bk4819_setAfOutput(&c62_bk4819, cwA1a() ? BK4819_AF_USB : BK4819_AF_FM);
    afOn = true;
}

void radio_disableAfOutput()
{
    bk4819_setAfOutput(&c62_bk4819, BK4819_AF_MUTE);
    afOn = false;
}

void radio_enableRx()
{
    const enum Band band = getBandFromFrequency(config->rxFrequency);
    if (band == BND_NONE) {
        radio_disableRtx();
        return;
    }

    rfSwitchesOff();
    delayMs(RF_SETTLE_MS);

    // The LNA enables are active low
    if (band == BND_VHF)
        gpioDev_clear(LNA_VHF_EN);
    else
        gpioDev_clear(LNA_UHF_EN);

    // A1A beats at the CW pitch in USB, tuned below the channel
    freq_t rxFrequency = config->rxFrequency;
    if (cwA1a())
        rxFrequency -= CW_TONE_FREQ;

    bk4819_setFrequency(&c62_bk4819, rxFrequency);

    // Only on a change, so that the other modes keep the receiver set-up
    if (cwA1a() != usbRx) {
        usbRx = cwA1a();
        bk4819_setUsb(&c62_bk4819, usbRx);
        if (afOn)
            radio_enableAfOutput();
    }

    rxCtcss = (radioMode != OPMODE_M17) && (config->rxToneEn == 1);
    if (radioMode == OPMODE_M17) {
        // The DSP takes the baseband from the AF output for the whole
        // reception. M17 sets its bandwidth on the mode change and has no
        // CTCSS.
        bk4819_setAfOutput(&c62_bk4819, BK4819_AF_BYPASS);
    } else if (rxCtcss) {
        bk4819_enableRxCtcss(&c62_bk4819, config->rxTone);
    }

    bk4819_enableRx(&c62_bk4819);
    radioStatus = RX;
}

/**
 * Key the transmitter on a band: PA, power and TX paths. Done only when TX
 * starts or changes band, as it drops the carrier for RF_SETTLE_MS.
 *
 * @param band: band of the TX frequency.
 */
static void keyUp(const enum Band band)
{
    rfSwitchesOff();
    delayMs(RF_SETTLE_MS);

    bk4819_setFrequency(&c62_bk4819, config->txFrequency);

    // Set the power before the PA starts, at the previous TX's APC voltage
    setTxPower(config->txPower);
    if (band == BND_VHF)
        gpioDev_set(PA_VHF_EN);
    else
        gpioDev_set(PA_UHF_EN);

    gpioDev_set(ALC_TX_LED_EN);
    bk4819_enableTx(&c62_bk4819);

    txBand = band;
}

void radio_enableTx()
{
    if (config->txDisable == 1)
        return;

    const enum Band band = getBandFromFrequency(config->txFrequency);
    if (band == BND_NONE) {
        radio_disableRtx();
        return;
    }

    // Once on air, a new configuration only retunes and sets power and tones
    if ((radioStatus != TX) || (band != txBand)) {
        keyUp(band);
    } else {
        bk4819_setFrequency(&c62_bk4819, config->txFrequency);
        setTxPower(config->txPower);
    }

    // A1A with the key up: the PA output off too, as the APC alone leaks
    if (cwA1a() && !cwKeyDown)
        bk4819_enablePa(&c62_bk4819, false);

    if ((radioMode != OPMODE_M17) && (radioMode != OPMODE_CW)
        && (config->txToneEn == 1))
        bk4819_enableTxCtcss(&c62_bk4819, config->txTone, CTCSS_TX_GAIN);
    else
        bk4819_disableTxCtcss(&c62_bk4819);

    // CW keyed tone, silent with the key up, and tone burst while the UI
    // asks for it, both in place of the microphone
    if (radioMode == OPMODE_CW) {
        bk4819_enableTxTone(&c62_bk4819, CW_TONE_FREQ, 0);
        if (cwKeyDown && !cwA1a())
            bk4819_setTxToneGain(&c62_bk4819, CW_TONE_GAIN);
    } else if ((radioMode == OPMODE_FM) && (config->toneEn == 1)) {
        bk4819_enableTxTone(&c62_bk4819, TONE_BURST_FREQ, TONE_BURST_GAIN);
    } else {
        bk4819_disableTxTone(&c62_bk4819);
    }

    radioStatus = TX;
}

void radio_disableRtx()
{
    if (radioStatus == TX) {
        bk4819_disableTxCtcss(&c62_bk4819);
        bk4819_disableTxTone(&c62_bk4819);
    }

    rfSwitchesOff();

    // Leaving RX closes the AF output: M17 opened it in radio_enableRx(),
    // FM's audio path closes it too
    if (radioStatus == RX)
        radio_disableAfOutput();

    bk4819_disableRtx(&c62_bk4819);
    rxCtcss = false;
    cwKeyDown = false;
    radioStatus = OFF;
}

void radio_setCwKey(const bool down)
{
    // radio_enableTx() may have refused to transmit
    if ((radioStatus != TX) || (down == cwKeyDown))
        return;

    const bool a1a = cwA1a();
    if (a1a && down)
        bk4819_enablePa(&c62_bk4819, true);

    for (size_t i = 1; i < ARRAY_SIZE(KEY_RAMP); i++) {
        size_t step = down ? i : (ARRAY_SIZE(KEY_RAMP) - 1 - i);
        uint16_t level = KEY_RAMP[step];

        if (a1a)
            setApcPulse((txApcPulse * level) / KEY_RAMP_FULL);
        else
            bk4819_setTxToneGain(&c62_bk4819,
                                 (CW_TONE_GAIN * level) / KEY_RAMP_FULL);

        k_usleep(KEY_RAMP_STEP_US);
    }

    if (a1a && !down)
        bk4819_enablePa(&c62_bk4819, false);

    cwKeyDown = down;
}

void radio_updateConfiguration()
{
    // TX calibration at the TX frequency, from the band its PA is in
    switch (getBandFromFrequency(config->txFrequency)) {
        case BND_VHF:
            txCal = calibC62_interp(&calData.vhf, config->txFrequency);
            break;

        case BND_UHF:
            txCal = calibC62_interp(&calData.uhf, config->txFrequency);
            break;

        default:
            break;
    }

    // Bandwidth and deviation: M17 sets its bandwidth on the mode change
    if (config->opMode == OPMODE_M17)
        bk4819_setTxDeviation(&c62_bk4819, true, m17TxDeviation());

    // CW is always narrow, so that F2A fits a 12.5 kHz channel
    if ((config->opMode == OPMODE_FM) || (config->opMode == OPMODE_CW)) {
        uint8_t bandwidth = config->bandwidth;
        if (config->opMode == OPMODE_CW)
            bandwidth = BW_12_5;

        switch (bandwidth) {
            case BW_12_5:
                bk4819_setBandwidth(&c62_bk4819, BK4819_BW_12K5);
                bk4819_setTxDeviation(&c62_bk4819, true, txCal.txDevNarrow);
                break;

            case BW_25:
                bk4819_setBandwidth(&c62_bk4819, BK4819_BW_25K);
                bk4819_setTxDeviation(&c62_bk4819, true, txCal.txDevWide);
                break;

            default:
                break;
        }
    }

    /*
     * Update VCO frequency and tuning parameters if current operating status
     * is different from OFF.
     * This is done by calling again the corresponding functions, which is safe
     * to do and avoids code duplication.
     */
    if (radioStatus == RX)
        radio_enableRx();
    if (radioStatus == TX)
        radio_enableTx();
}

rssi_t radio_getRssi()
{
    return bk4819_getRssi(&c62_bk4819);
}

enum opstatus radio_getStatus()
{
    return radioStatus;
}
