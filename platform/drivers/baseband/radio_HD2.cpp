/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * OpenRTX radio.h driver for the Ailunce HD2 (HR_C7000 / CSKY V2 ck803s).
 *
 * SCOPE: analog-FM RX control path + FM voice TX (2026-06-11).
 *   - tune (radio_setVcoFrequency-equivalent via radio_enableRx)
 *   - RSSI read (AT1846S reg 0x1B)
 *   - CTCSS/DCS digital squelch (AT1846S reg 0x3A/0x1C)
 *   - opmode / opstatus bookkeeping
 *
 * The RF squelch decision lives in the OpenRTX core (OpMode_FM); this driver
 * surfaces the AT1846S hardware squelch comparator through
 * radio_checkRxRfSquelch() (CONFIG_RTX_RF_SQUELCH, steadier than an RSSI
 * threshold), plus the RSSI and the tone-squelch flag.
 *
 * Modeled on platform/drivers/baseband/radio_GDx.cpp (the other
 * AT1846S-direct OpenRTX target).  This FM-only bring-up build strips the DMR
 * modem path (HR_C7000 Layer-2) and the diagnostic/loader helper surface; only
 * the FM RX + FM voice-TX entry points remain.
 *
 * Vendor V2.1.3 references (app image @ 0x0300d000):
 *   - at1846s_rx_path_open   @ 0x030405a0 : reg0x30 |= 0x20 ; gpio_out_set(0x24)
 *   - at1846s_rx_path_close  @ 0x03040564 : reg0x30 &= ~0x20 ; spkr unmute
 *   - rx_squelch_monitor_tick@ 0x03040a6c : reads reg 0x1C bit0 = carrier/sql
 *   - FUN_03040994           @ 0x03040994 : reads reg 0x1B, (v & 0x7FFF) >> 8 = RSSI
 *   - at1846s_set_freq       @ 0x03058e24 : ported in AT1846S_HD2.cpp
 */

#include "interfaces/radio.h"
#include "interfaces/delays.h"
#include "drivers/baseband/AT1846S.h"
#include "drivers/baseband/fsk4Hrc7000.h"
#include "hwconfig.h" /* i2c1 device instance (radio bus) */
#include "pinmap.h"   /* BAND_SEL / MIC_PATH */
#include "drivers/GPIO/gpio_hrc7000.h"
#include "radioUtils.h"

static const rtxStatus_t *config;              // Radio configuration pointer
static enum opstatus radioStatus;              // Current operating status
static Band currRxBand = BND_NONE;             // Current RX band
static AT1846S &at1846s = AT1846S::instance(); // AT1846S driver (singleton)
static bool fsk4Keyed = false; // TX keyed on the 4FSK modulator (M17)

/*
 * HR_C7000 4FSK modulator deviation for M17: RF_MOD_BIAS reduce byte, lower
 * is more deviation. M17's +/-2.4 kHz outer deviation is about 1.235x DMR's;
 * 12 decoded on air (2026-06-20), the vendor DMR value is 0x19.
 */
static constexpr uint8_t M17_DEV_REDUCE = 12;

static void hd2_at1846s_rx_audio_config();
static void hd2_modem_fm_boot_init();

/*
 * Map a TX power (mW) to the two hardware drive controls: APC DAC level (ch B,
 * 12-bit) and the AT1846S PA drive (reg 0x0a padrv).  Four discrete levels
 * matching the UI (Extra Low / Low / Medium / High).  Values are conservative:
 * even "High" sits well below the DAC ceiling (the PA runs hot near full
 * drive).  The vendor firmware uses a per-band power calibration table instead
 * (not parsed yet).
 */
static void hd2_txpower_levels(const uint32_t power, uint16_t *apc,
                               uint16_t *padrv)
{
    if (power <= 100u) {
        *apc = 0x060u;
        *padrv = 0x08u;
    } /* Extra Low */
    else if (power <= 1000u) {
        *apc = 0x100u;
        *padrv = 0x08u;
    } /* Low       */
    else if (power <= 2500u) {
        *apc = 0x200u;
        *padrv = 0x0Fu;
    } /* Medium    */
    else {
        *apc = 0x400u;
        *padrv = 0x0Fu;
    } /* High      */
}

void radio_init(const rtxStatus_t *rtxState)
{
    config = rtxState;
    radioStatus = OFF;

    /*
     * Bring up the AT1846S.  init() runs the full vendor V2.1.3
     * chip-init + VCO calibration dance and leaves the chip configured
     * for the FM (25 kHz) audio bank with RX and TX both off.
     *
     * The I2C transport (I2C1, SCL=PTA7 / SDA=PTA8, slave 0x71) is brought up
     * by the AT1846S constructor via i2c_init(&i2c1); no extra wiring is
     * needed here.
     */
    at1846s.init();

    // ONE-TIME HR_C7000 modem RX + baseband-IF-ADC + codec bring-up, here at init
    // (before any RX, on the rtx thread at startup).  This is the ONLY place the
    // modem SYS_SOFT_RSTN reset + modem FM gate config happen -- doing them per RX
    // entry (radio_enableRx) hung the bus.  The reset is narrowed to
    // spare the CPU/volume ADC the UI is already using.
    hd2_modem_fm_boot_init();

    // Keep AF output muted until the core opens the squelch.
    radio_disableAfOutput();
}

void radio_terminate()
{
    radioStatus = OFF;
    radio_disableRtx();
}

void radio_setOpmode(const enum opmode mode)
{
    switch (mode) {
        case OPMODE_FM:
        case OPMODE_M17:
            // M17 goes through the AT1846S FM bank: the HR_C7000 4FSK
            // modulator drives the varactors, as for analog FM
            at1846s.setOpMode(AT1846S_OpMode::FM);
            break;

        default:
            /* DMR and broadcast FM are not supported; leave the transceiver
             * as-is. */
            break;
    }
}

bool radio_checkRxDigitalSquelch()
{
    // CTCSS tone detection via AT1846S reg 0x3A/0x1C.  The upstream rtxStatus_t
    // carries only a CTC/DCS tone value (rxTone), not a tone TYPE field, so this
    // FM build follows radio_GDx.cpp and treats the sub-audio squelch as CTCSS.
    return at1846s.rxCtcssDetected();
}

void radio_enableAfOutput()
{
    /*
     * Unmute the AT1846S RX audio output (reg 0x30 bit 7).  The actual speaker
     * amp / audio routing on the HD2 is a board-level concern owned by
     * audio_HD2.c (PTB4/PTB10/PTB17); here we only release the chip-side mute.
     */
    at1846s.unmuteRxOutput();
}

void radio_disableAfOutput()
{
    at1846s.muteRxOutput();
}

void radio_enableRx()
{
    if (currRxBand == BND_NONE)
        return;

    // Tune the AT1846S VCO to the RX frequency and enable the RX path.
    at1846s.setFrequency(config->rxFrequency);
    at1846s.setFuncMode(AT1846S_FuncMode::RX);

    // Enable RX-side CTCSS detection if the channel requests it (CTCSS only --
    // the upstream config has no tone-type field; see radio_GDx.cpp).
    if (config->rxToneEn)
        at1846s.enableRxCtcss(config->rxTone);

    // Apply the AT1846S RX-audio (AF-DSP) config ONCE here -- the heavy I2C
    // burst belongs at RX entry, not on every squelch crossing.  Then release
    // the chip-side AF mute (reg 0x30 bit7) so the board speaker-amp (PTB4),
    // toggled by the audio matrix, is the only per-squelch gate.
    hd2_at1846s_rx_audio_config();
    at1846s.unmuteRxOutput();

    // The HR_C7000 modem RX + codec FM bring-up is done ONCE in radio_init
    // (hd2_modem_fm_boot_init), NOT here -- per-RX-entry modem writes/resets hung
    // the bus.  radio_enableRx is AT1846S-only: tune + AF-DSP config
    // + chip unmute; the board speaker-amp (PTB4) is the per-squelch gate.

    radioStatus = RX;
}

/* ---------------------------------------------------------------------- *
 *  Canonical analog-FM TX key / unkey -- the SINGLE register recipe.
 *
 *  Does NOT select the modulator source: the OpMode path leaves the FM engine
 *  on the mic ADC (mic -> codec ADC -> C7000 FM modulator -> MOD1/MOD2 ->
 *  AT1846S varactors).  `narrow` picks the reg-0x59 deviation bank (true =
 *  12.5 kHz).  Do NOT touch SIG_CENTER/RF_MOD_BIAS -- the boot cal modulates
 *  cleanest (mid-scale guesses audibly degraded the audio).
 * ---------------------------------------------------------------------- */
static void hd2_fm_tx_key(const uint32_t txFreq, const uint32_t txPower,
                          const bool narrow, const uint8_t txToneEn,
                          const uint16_t txTone)
{
    // Tune the VCO to the TX frequency -- RAW (2026-06-18).  Residual synth
    // error becomes a proper per-band/per-radio CALIBRATION (shared FM + DMR)
    // once nvm_readCalibData has an HD2 backend -- not a magic constant here.
    at1846s.setFrequency(txFreq);

    // Arm the C7000 FM-TX engine.  SYS_INTERP_MASK must hold the vendor FM value:
    // with the boot 0x7f mask the engine wedges on its first unserviced
    // FM_TX_INTERP and the carrier stays dead-quiet.  Masking (bit16) or acking
    // 0x3b0 works; we mask (no service thread).
    SOCSYS->SYS_INTERP_MASK = SYS_INTERP_MASK_FM_VENDOR;
    SOCSYS->WORK_MODE |= WORK_MODE_FM_MOD;
    SOCSYS->FM_PTT = 1u;

    // Band-select switch (PTB19, from the vendor spkr/mic_path_set_by_freq: high
    // band -> set, low band -> clear).  Steers the RF path / PA chain.
    if (txFreq >= 300000000u)
        gpio_setPin(BAND_SEL);
    else
        gpio_clearPin(BAND_SEL);

    // TX power level -> APC DAC drive (ch B) + AT1846S reg 0x0a padrv.
    uint16_t apc, padrv;
    hd2_txpower_levels(txPower, &apc, &padrv);

    DAC_HW->PD_MODE_EN &= ~0x2u; // ch B low-power mode off
    DAC_HW->PD_CTRL &= ~0x2u;    // ch B power up
    DAC_HW->DATA_B = apc;

    // Vendor TX parity: mic-path gate PTB3 high (vendor mic_path_set_by_freq).
    gpio_setPin(MIC_PATH);

    at1846s.setPaDrive(padrv);

    // TX FM deviation (reg 0x59 -- shared with the RX mixer gain, restored in
    // hd2_fm_tx_unkey), picked by bandwidth and whether a sub-audio tone is
    // active.  Values are the vendor's (0x0B11/0x0C90 narrow, 0x0C62/0x0C50
    // wide, with/without tone).
    if (narrow) {
        at1846s.setTxDeviation(txToneEn ? 0x2C : 0x32);
        at1846s.setSubAudioDeviation(txToneEn ? 0x11 : 0x10);
    } else {
        at1846s.setTxDeviation(0x31);
        at1846s.setSubAudioDeviation(txToneEn ? 0x22 : 0x10);
    }

    // AT1846S: TX-side AF-DSP ctrl, then key the carrier (exact words from the
    // verified bring-up), then the vendor tx_pa_enable (reg 0x30 |= 0x80 -- the
    // datasheet calls bit7 "mute", but the vendor sets it on every key-up and
    // clears it on every dekey: it is the PA-stage gate in TX context).
    at1846s.i2c_writeReg16(0x40, 0x0030u);
    at1846s.i2c_writeReg16(0x30, 0x4006u);
    at1846s.i2c_writeReg16(0x30, 0x4046u); // tx_on
    at1846s.i2c_writeReg16(0x30, 0x40c6u); // + bit7: PA on

    // Sub-audio encode: the AT1846S sums its own CTCSS generator into the TX
    // modulation; disableCtcss() in radio_disableRtx() clears it.  CTCSS only --
    // the upstream config carries no tone-type/tail-elim fields (see the port
    // notes); DCS-TX + reverse-burst tail elimination from the vendor path are
    // not wired in this build.
    if (txToneEn)
        at1846s.enableTxCtcss(txTone);
}

static void hd2_fm_tx_unkey()
{
    DAC_HW->DATA_B = 0u;                   // APC drive to zero first
    at1846s.i2c_writeReg16(0x30, 0x4046u); // PA off (bit7 clear) first...
    at1846s.i2c_writeReg16(0x30, 0x4006u); // ...then tx_on off (dekey)
    at1846s.setPaDrive(0x09);              // restore chip-init padrv
    DAC_HW->PD_CTRL |= 0x2u;               // APC DAC ch B power down
    gpio_clearPin(MIC_PATH);               // mic gate off
    SOCSYS->FM_PTT = 0u;
    SOCSYS->WORK_MODE &= ~WORK_MODE_FM_MOD;
    at1846s.i2c_writeReg16(0x40, 0x0031u); // RX-side AF-DSP ctrl value
    at1846s.i2c_writeReg16(0x59, 0x0b90u); // restore RX mixer gain (chip init)
}

/* ---------------------------------------------------------------------- *
 *  M17 TX key / unkey: the HR_C7000 4FSK modulator drives the AT1846S
 *  digital modulation path.  The modulator itself streams symbols once
 *  M17::Modulator starts it; here only the RF chain is set up.  AT1846S
 *  values are the vendor V2.1.3 DMR-TX recipe, verified on air for M17.
 * ---------------------------------------------------------------------- */
static void hd2_m17_tx_key(const uint32_t txFreq, const uint32_t txPower)
{
    // 12.5 kHz channel: the 25 kHz bank over-deviates 4FSK about 2x and
    // m17-demod cannot recover the symbols.  0x0C90 = narrow FM, no tone.
    at1846s.setBandwidth(AT1846S_BW::_12P5);
    at1846s.setFrequency(txFreq);
    at1846s.setTxDeviation(0x32);
    at1846s.setSubAudioDeviation(0x10);

    if (txFreq >= 300000000u)
        gpio_setPin(BAND_SEL);
    else
        gpio_clearPin(BAND_SEL);

    fsk4Hrc7000_setup(M17_DEV_REDUCE);

    uint16_t apc, padrv;
    hd2_txpower_levels(txPower, &apc, &padrv);

    DAC_HW->PD_MODE_EN &= ~0x2u; // ch B low-power mode off
    DAC_HW->PD_CTRL &= ~0x2u;    // ch B power up
    DAC_HW->DATA_B = apc;
    at1846s.setPaDrive(padrv);

    at1846s.i2c_writeReg16(0x40, 0x0031u); // digital modulation path
    at1846s.i2c_writeReg16(0x58, 0xbcfdu);
    at1846s.i2c_writeReg16(0x44, 0x0ad1u);
    at1846s.i2c_writeReg16(0x33, 0x45f5u);
    at1846s.i2c_writeReg16(0x3a, 0x00c9u);
    at1846s.i2c_writeReg16(0x30, 0x4006u);
    at1846s.i2c_writeReg16(0x30, 0x4046u); // tx_on

    fsk4Keyed = true;
}

static void hd2_m17_tx_unkey()
{
    DAC_HW->DATA_B = 0u;                   // APC drive to zero first
    at1846s.i2c_writeReg16(0x30, 0x4006u); // tx_on off (dekey)
    at1846s.setPaDrive(0x09);              // restore chip-init padrv
    DAC_HW->PD_CTRL |= 0x2u;               // APC DAC ch B power down
    fsk4Hrc7000_release();
    at1846s.i2c_writeReg16(0x59, 0x0b90u); // restore RX mixer gain (chip init)

    // 0x58/0x44/0x33/0x3a and the bandwidth are rewritten by the next
    // radio_enableRx() (hd2_at1846s_rx_audio_config)
    fsk4Keyed = false;
}

void radio_enableTx()
{
    /*
     * FM voice TX -- HW-verified 2026-06-11 (voice received on a second
     * radio; brought up via diag op 'Y').
     *
     * Architecture: mic -> codec ADC -> C7000 FM modulator engine ->
     * MOD1/MOD2 pins (two-point modulation) -> AT1846S varactors.  The
     * AT1846S only keys the carrier (its FM bank parks voice_sel=000);
     * the mic feed into the engine is pure hardware -- no CPU sample
     * pumping.  Do NOT touch SIG_CENTER/RF_MOD_BIAS: the boot/reset cal
     * modulates cleanest.
     */
    if (config->txDisable == 1)
        return;

    // AT1846S hardware band sanity (134-174 / 400-527 MHz).
    if (getBandFromFrequency(config->txFrequency) == BND_NONE)
        return;

    if (config->opMode == OPMODE_M17) {
        hd2_m17_tx_key(config->txFrequency, config->txPower);
    } else {
        // Key the analog-FM TX path via the shared canonical recipe (the
        // SINGLE register sequence -- see hd2_fm_tx_key).
        hd2_fm_tx_key(config->txFrequency, config->txPower,
                      config->bandwidth == BW_12_5, config->txToneEn,
                      config->txTone);
    }

    radioStatus = TX;
}

void radio_disableRtx()
{
    /*
     * TX teardown first (no-op when not transmitting): dekey the AT1846S
     * carrier, then stop the C7000 FM-TX engine and drop back to the
     * RX-side work_mode.  Order mirrors the verified bring-up: carrier
     * off before the modulator so we don't radiate an unmodulated blip.
     */
    if (fsk4Keyed)
        hd2_m17_tx_unkey();
    else if (radioStatus == TX)
        hd2_fm_tx_unkey(); // shared canonical FM-TX teardown

    // Drop both RX and TX on the chip side and silence any tone output.
    at1846s.disableTone();
    at1846s.disableCtcss();
    at1846s.setFuncMode(AT1846S_FuncMode::OFF);
    radioStatus = OFF;
}

void radio_updateConfiguration()
{
    currRxBand = getBandFromFrequency(config->rxFrequency);

    if (currRxBand == BND_NONE)
        return;

    /*
     * Analog-FM bandwidth select.  No flash calibration backend yet, so the
     * per-band noise/RSSI/squelch threshold tuning that GDx pulls from calData
     * is left at the AT1846S init defaults.
     */
    if (config->opMode == OPMODE_FM) {
        switch (config->bandwidth) {
            case BW_12_5:
                at1846s.setBandwidth(AT1846S_BW::_12P5);
                break;

            case BW_25:
                at1846s.setBandwidth(AT1846S_BW::_25);
                break;

            default:
                break;
        }

        /*
         * RF squelch comes from the AT1846S squelch comparator (see
         * radio_checkRxRfSquelch()); its thresholds (reg 0x49) stay at the
         * init value rather than following config->sqlLevel.
         */
    }

    /*
     * Re-apply the VCO frequency / RX path if we are already receiving, so a
     * config change (e.g. a new RX frequency) takes effect without the core
     * having to cycle the op-status.  Mirrors radio_GDx.cpp.
     */
    if (radioStatus == RX)
        radio_enableRx();
}

rssi_t radio_getRssi()
{
    return static_cast<rssi_t>(at1846s.readRSSI());
}

bool radio_checkRxRfSquelch()
{
    return at1846s.rxSquelchOpen();
}

enum opstatus radio_getStatus()
{
    return radioStatus;
}

/* ============================================================== *
 *  AT1846S live register access + analog-FM audio/modem bring-up *
 * ============================================================== */
/*
 * AT1846S RX-audio (AF-DSP) config -- the chip-side half of the proven listen
 * sequence, WITHOUT the codec/socsys gate and WITHOUT any board GPIO.  Call
 * ONCE per RX entry (radio_enableRx); it's a ~12-write I2C burst + a
 * setBandwidth filter-bank load, far too heavy to run on every squelch
 * crossing.
 */
static void hd2_at1846s_rx_audio_config()
{
    at1846s.i2c_writeReg16(0x40,
                           0x0030); /* RX AF-DSP LISTEN (NOT 0x11 scan-mute) */

    at1846s.i2c_writeReg16(0x41, 0x471e);
    at1846s.i2c_writeReg16(0x44, 0x0900u | 0x3fu); // RX audio volume
    at1846s.i2c_writeReg16(0x33, 0x44a5);
    at1846s.i2c_writeReg16(0x54, 0x2a3c);
    at1846s.i2c_writeReg16(0x63, 0x16ad);
    at1846s.i2c_writeReg16(0x58, 0x8405);
    at1846s.i2c_writeReg16(0x4e, 0x6002);

    at1846s.i2c_writeReg16(0x7a, 0xa00a);
    at1846s.setBandwidth(AT1846S_BW::_25); /* FM bank 0 (vendor-confirmed) */

    /* 0x3a (voice-channel/audio-path select) MUST come AFTER setBandwidth: the
     * FM bank table includes 0x3a=0x00c3 and silently clobbers the vendor FM-RX
     * value. */
    at1846s.i2c_writeReg16(0x3a, 0x80e1);

    /* Vendor FM-RX reg-0x30 enable (rf_apply_channel_to_pll FM branch does
     * 0x4806 then 0x4826).  0x4826 = band(0x4000)+RX-side(0x800)+RX_ON(0x20)+0x06. */
    at1846s.i2c_writeReg16(0x30, 0x4806);
    at1846s.i2c_writeReg16(0x30, 0x4826);
}

/*
 * Complete analog-FM RX audio bring-up on the HR_C7000 side: the modem
 * analog-FM audio gate (socsys).  This is what lets the AT1846S-IF FM demod
 * reach the codec DAC -> lineout -> speaker.  Called ONCE from radio_init.  The
 * codec itself is brought up earlier by audio_init() at platform_init time.
 *
 * Every value here was verified live against a vendor radio playing FM out the
 * speaker.
 */
static void hd2_modem_fm_boot_init()
{
    /* ONE-TIME modem RX + baseband-IF-ADC gate.  Call ONCE from radio_init (rtx
     * thread startup), BEFORE any RX.
     *
     * The masked SYS_SOFT_RSTN write below (active-low, auto-releasing) resets
     * protocol[0]+phy[1]+fm[2]+adc[5] and releases adc_ctrl[6]+sys[7]+cpu[8],
     * while PRESERVING the codec[4]/audio-if[3] bits via RMW -- audio_init()
     * already owns the codec.  Bit6 (adc_ctrl) is released, NOT reset: we must
     * not reset the CPU/volume ADC at 0x140d0000 -- the UI/main threads are
     * already polling it.  bit5 (the baseband IF ADC) IS reset -- that's the one
     * the modem demod needs. */
    /* FM-RX CLOCK GATE (2026-06-10).  CLK_MGR @0x2c boot value 0xfff0ff3c leaves
     * [7]modem_clk_fmrx_en + [6]modem_clk_fmtx_en OFF -- so the analog-FM-RX
     * baseband datapath has NO CLOCK.  Blind write of boot-value|0xC0 (enable
     * both FM clocks): no read (modem-MMIO reads wedge our loader) and no clock
     * gets disabled, so safe from the rtx thread.  Must precede the reset +
     * datapath config below. */
    SOCSYS->CLK_MGR_REG2C = 0xfff0fffcu;

    /* Reset the modem blocks (baseband ADC[5], FM[2], PHY[1], protocol[0]) and
     * release CPU/sys/adc_ctrl (8/7/6), but PRESERVE the codec[4]/audio-if[3]
     * reset bits -- audio_init() owns the codec bring-up and has already run at
     * platform_init time. RMW keeps its state. */
    SOCSYS->SYS_SOFT_RSTN = (SOCSYS->SYS_SOFT_RSTN & 0x18u) | 0x1c0u;

    /* AF-RECEIVE BIAS: in AF mode (RF_MODE[24]=1) the
     * AT1846S audio enters the baseband ADC's VINP, and the ADC's VINM/VCM must
     * be biased by the CPU-bus DAC (manual §8.2.3.1).  Vendor dac_controller_init
     * @0x0305960C: route the DAC analog-out pins (DIPLEX2 PTC-mux bits 28/29
     * clear), power up DAC channels B+C, and drive channel C to the AF bias 0x6E2. */
    SOCSYS->IO_DIPLEX2 &=
        0xCFFFFFFFu; /* route DAC out pins (clear PTC mux bits 28-29) */
    DAC_HW->PD_MODE_EN = 0x00000001u;
    DAC_HW->DATA_A = 0x00000000u;
    DAC_HW->DATA_B = 0x00000000u;
    DAC_HW->DATA_C = 0x00000000u;
    DAC_HW->PD_CTRL = 0x00000001u; /* power-down A (bit0=1), power-up B+C */
    DAC_HW->DATA_C =
        0x000006E2u; /* AF-receive single-point bias (vendor value) */

    /* Modem analog-FM datapath gate + RF/IF/AGC -- written ONCE here, after the
     * reset.  Values verified live against a vendor radio playing FM. */
    SOCSYS->BB_DAC_CTRL = 0x8000001fu;
    SOCSYS->BB_ADC_CTRL =
        0x000041c3u; /* enadc0[8]+enadc1[7]+adc_enref[6] (baseband IF ADC) */
    /* AUDIO_CONTROL / AUDIO_BUFFER_CLR / LINEOUT_CTRL (the codec audio-output
     * gate) are owned by audio_init(), see audio_HD2.c. */
    SOCSYS->WORK_MODE = 0x0000006eu;   /* FM-analog (vendor live) */
    SOCSYS->RF_MODE = 0x034c9060u;     /* RF_MODE: AF-receive (vendor live) */
    SOCSYS->RF_CONTROL = 0x00041f1au;  /* RF_CONTROL (vendor live) */
    SOCSYS->RF_MOD_BIAS = 0x01e80000u; /* RF/IF reg (vendor live) */
    SOCSYS->THRESHOLD_VALUE =
        0x0978786fu; /* arrival/timing-sync detect (vendor live) */
    SOCSYS->SLOT_GUARD = 0x00000014u; /* slot_guard (vendor live) */
    SOCSYS->RX_IF_FREQ = 0x000bb800u; /* RX_IF_FREQ = 768 kHz */
    SOCSYS->RX_AGC = 0x000036b0u;     /* RX_AGC (vendor live) */
    SOCSYS->SYS_INTERP_MASK =
        SYS_INTERP_MASK_FM_VENDOR; /* modem/L2 interrupt mask (vendor live) */
    /* No LAYER2_CONTROL/LAYER2_TXRX_CTRL: those are DMR TDMA slot-sync (datasheet
     * §9/§10) with no analog-FM role -- verbatim vendor-snapshot cruft, and the
     * Layer-2 engine is held in reset by SYS_SOFT_RSTN in an FM-only build. */
}
