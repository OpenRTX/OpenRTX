/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Register values are the vendor V2.1.3 DMR-TX backend (hrc7000 DMR start,
 * app image @ 0x0300d000) minus the Layer-2 slot-engine start, with the
 * physical-layer arm of the vendor RF-align / BER-test path
 * (wire_cmd03_rf_align @ 0x030429e8). Timeslot mode (WORK_MODE 0x22) left
 * the engine idle on hardware; continuous mode (0x02) streams the banks.
 * On air, 2026-06-20: m17-demod decoded a full LSF sent through this path.
 */

#include "drivers/baseband/fsk4Hrc7000.h"
#include "registers.h"

/* Two-point modulation backend (vendor DMR-TX values). */
#define FSK4_SIG_CENTER 0x6868e7e7u
#define FSK4_TX_IF_FREQ 0x000bb800u
#define FSK4_DEV_LIMITER 0x0000ff00u /* reset default: no deviation limit */
#define FSK4_MOD_BIAS_BASE 0x01e70000u

/* SYS_SOFT_RSTN: release the modem blocks [8:5] and [2], keeping the codec
 * [4:3] state owned by audio_init(). */
#define FSK4_SOFT_RSTN_KEEP 0x18u
#define FSK4_SOFT_RSTN_RELEASE 0x1e4u

/* Audio-interface mode the vendor DMR-TX path sets alongside the modulator. */
#define FSK4_AUDIO_CONTROL 0x13u
#define FSK4_AUDIO_BUFFER_CLR 0x03u

/* Analog-FM modem state overridden by fsk4Hrc7000_setup(). */
static struct {
    uint32_t workMode;
    uint32_t audioControl;
    uint32_t audioBufferClr;
    uint32_t sigCenter;
    uint32_t txIfFreq;
    uint32_t rfModBias;
    uint32_t devLimiter;
} saved;

void fsk4Hrc7000_setup(const uint8_t devReduce)
{
    saved.workMode = SOCSYS->WORK_MODE;
    saved.audioControl = SOCSYS->AUDIO_CONTROL;
    saved.audioBufferClr = SOCSYS->AUDIO_BUFFER_CLR;
    saved.sigCenter = SOCSYS->SIG_CENTER;
    saved.txIfFreq = SOCSYS->TX_IF_FREQ;
    saved.rfModBias = SOCSYS->RF_MOD_BIAS;
    saved.devLimiter = SOCSYS->DEV_LIMITER;

    SOCSYS->SYS_SOFT_RSTN = (SOCSYS->SYS_SOFT_RSTN & FSK4_SOFT_RSTN_KEEP)
                          | FSK4_SOFT_RSTN_RELEASE;
    SOCSYS->LAYER2_CONTROL = 0u;
    SOCSYS->LAYER2_SLOTON = 0u;
    SOCSYS->LAYER2_TXRX_CTRL = 0u;

    /*
     * RF_MODE, RF_CONTROL, BB_ADC_CTRL, CLK_MGR_REG2C and SYS_INTERP_MASK
     * already hold the values this mode needs: radio_init() programs them for
     * analog FM, and the vendor DMR-TX path uses the same ones.
     */
    SOCSYS->AUDIO_CONTROL = FSK4_AUDIO_CONTROL;
    SOCSYS->AUDIO_BUFFER_CLR = FSK4_AUDIO_BUFFER_CLR;
    SOCSYS->TX_IF_FREQ = FSK4_TX_IF_FREQ;
    SOCSYS->SIG_CENTER = FSK4_SIG_CENTER;
    SOCSYS->RF_MOD_BIAS = FSK4_MOD_BIAS_BASE | ((uint32_t)devReduce << 8)
                        | devReduce;
    SOCSYS->DEV_LIMITER = FSK4_DEV_LIMITER;
}

void fsk4Hrc7000_release()
{
    SOCSYS->DEV_LIMITER = saved.devLimiter;
    SOCSYS->RF_MOD_BIAS = saved.rfModBias;
    SOCSYS->SIG_CENTER = saved.sigCenter;
    SOCSYS->TX_IF_FREQ = saved.txIfFreq;
    SOCSYS->AUDIO_BUFFER_CLR = saved.audioBufferClr;
    SOCSYS->AUDIO_CONTROL = saved.audioControl;
    SOCSYS->WORK_MODE = saved.workMode;
}

void fsk4Hrc7000_loadBank(const uint8_t bank, const uint8_t *data)
{
    volatile uint8_t *dst = MODEM_TX_RAM;

    if (bank != 0)
        dst += MODEM_TX_BANK1_OFFSET;

    // Modem TX RAM is byte-addressed: copy byte by byte
    for (size_t i = 0; i < FSK4_HRC7000_BANK_BYTES; i++)
        dst[i] = data[i];
}

void fsk4Hrc7000_start()
{
    SOCSYS->WORK_MODE = WORK_MODE_PHY_CONTINUOUS;
    SOCSYS->LAYER2_CONTROL = LAYER2_CONTROL_TX_MASTER;
    SOCSYS->LAYER2_TXRX_CTRL = LAYER2_TXRX_CTRL_PHY_TX;
}

void fsk4Hrc7000_stop()
{
    SOCSYS->LAYER2_SLOTON = 0u;
    SOCSYS->LAYER2_TXRX_CTRL = 0u;
    SOCSYS->LAYER2_CONTROL = 0u;
    SOCSYS->WORK_MODE = saved.workMode;
}
