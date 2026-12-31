/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "interfaces/radio.h"
#include "hwconfig.h"
#include <string.h>
#include "rtx/rtx.h"
#include "rtx/OpMode_FM.hpp"
#include "rtx/OpMode_M17.hpp"
#ifdef CONFIG_CW
#include "rtx/OpMode_CW.hpp"
#endif

static pthread_mutex_t *cfgMutex; // Mutex for incoming config messages
static const rtxStatus_t *newCnf; // Pointer for incoming config messages
static rtxStatus_t rtxStatus;     // RTX driver status
static rssi_t rssi;               // Current RSSI in dBm
static bool reinitFilter;         // Flag for RSSI filter re-initialisation

static OpMode *currMode;          // Pointer to currently active opMode handler
static OpMode noMode;             // Empty opMode handler for opmode::NONE
static OpMode_FM fmMode;          // FM mode handler
#ifdef CONFIG_M17
static OpMode_M17 m17Mode;        // M17 mode handler
#endif
#ifdef CONFIG_CW
static OpMode_CW cwMode; // CW mode handler
#endif

void rtx_init(pthread_mutex_t *m)
{
    // Initialise mutex for configuration access
    cfgMutex = m;
    newCnf = NULL;

    /*
     * Default initialisation for rtx status
     */
    rtxStatus.opMode = OPMODE_NONE;
    rtxStatus.bandwidth = BW_25;
    rtxStatus.txDisable = 0;
    rtxStatus.opStatus = OFF;
    rtxStatus.rxFrequency = 430000000;
    rtxStatus.txFrequency = 430000000;
    rtxStatus.txPower = 0.0f;
    rtxStatus.sqlLevel = 1;
    rtxStatus.rxToneEn = 0;
    rtxStatus.rxTone = 0;
    rtxStatus.txToneEn = 0;
    rtxStatus.txTone = 0;
    rtxStatus.invertRxPhase = false;
    rtxStatus.lsfOk = false;
    rtxStatus.M17_src[0] = '\0';
    rtxStatus.M17_dst[0] = '\0';
    rtxStatus.M17_link[0] = '\0';
    rtxStatus.M17_refl[0] = '\0';
    rtxStatus.M17_meta_text[0] = '\0';
    currMode = &noMode;

    /*
     * Initialise low-level platform-specific driver
     */
    radio_init(&rtxStatus);
    radio_updateConfiguration();

    /*
     * Initial value for RSSI filter
     */
    rssi = radio_getRssi();
    reinitFilter = false;
}

void rtx_terminate()
{
    rtxStatus.opStatus = OFF;
    rtxStatus.opMode = OPMODE_NONE;
    currMode->disable();
    radio_terminate();
}

void rtx_configure(const rtxStatus_t *cfg)
{
    /*
     * NOTE: an incoming configuration may overwrite a preceding one not yet
     * read by the radio task. This mechanism ensures that the radio driver
     * always gets the most recent configuration.
     */

    pthread_mutex_lock(cfgMutex);
    newCnf = cfg;
    pthread_mutex_unlock(cfgMutex);
}

const rtxStatus_t *rtx_getStatus()
{
    return &rtxStatus;
}

void rtx_task()
{
    // Check if there is a pending new configuration and, in case, read it.
    bool reconfigure = false;
    if (pthread_mutex_trylock(cfgMutex) == 0) {
        if (newCnf != NULL) {
            // Copy new configuration and override opStatus flags
            uint8_t tmp = rtxStatus.opStatus;
            memcpy(&rtxStatus, newCnf, sizeof(rtxStatus_t));
            rtxStatus.opStatus = tmp;

            reconfigure = true;
            newCnf = NULL;
        }

        pthread_mutex_unlock(cfgMutex);
    }

    if (reconfigure) {
        // Hard lockout implies PTT gate: enforce consistency in the RTX thread.
        if (rtxStatus.txDisable)
            rtxStatus.pttDisable = 1;

        // Force TX and RX tone squelch to off for OpModes different from FM.
        if (rtxStatus.opMode != OPMODE_FM) {
            rtxStatus.txToneEn = 0;
            rtxStatus.rxToneEn = 0;
        }

        /*
         * Handle change of opMode:
         * - deactivate current opMode and switch operating status to "OFF";
         * - update pointer to current mode handler to the OpMode object for the
         *   selected mode;
         * - enable the new mode handler
         */
        if (currMode->getID() != rtxStatus.opMode) {
            // Forward opMode change also to radio driver
            radio_setOpmode(static_cast<enum opmode>(rtxStatus.opMode));

            currMode->disable();
            rtxStatus.opStatus = OFF;

            switch (rtxStatus.opMode) {
                case OPMODE_NONE:
                    currMode = &noMode;
                    break;
                case OPMODE_FM:
                    currMode = &fmMode;
                    break;
#ifdef CONFIG_M17
                case OPMODE_M17:
                    currMode = &m17Mode;
                    break;
#endif
#ifdef CONFIG_CW
                case OPMODE_CW:
                    currMode = &cwMode;
                    break;
#endif
                default:
                    currMode = &noMode;
            }

            currMode->enable();
        }

        // Tell radio driver that there was a change in its configuration.
        radio_updateConfiguration();
    }

    /*
     * RSSI update block, run only when radio is in RX mode.
     *
     * RSSI value is passed through a filter with a time constant of 60ms
     * (cut-off frequency of 15Hz) at an update rate of 33.3Hz.
     *
     * The low pass filter skips an update step if a new configuration has
     * just been applied. This is a workaround for the AT1846S returning a
     * full-scale RSSI value immediately after one of its parameters changed,
     * thus causing the squelch to open briefly.
     *
     * Also, the RSSI filter is re-initialised every time radio stage is
     * switched back from TX/OFF to RX. This provides a workaround for some
     * radios reporting a full-scale RSSI value when transmitting.
     */
    if (rtxStatus.opStatus == RX) {
        if (!reconfigure) {
            if (!reinitFilter) {
                /*
                 * Filter RSSI value using 15.16 fixed point math. Equivalent
                 * floating point code is: rssi = 0.74*radio_getRssi() + 0.26*rssi
                 */
                int32_t filt_rssi = (radio_getRssi() * 0xBD70)
                                  + (rssi * 0x428F);
                rssi = (filt_rssi + 32768) >> 16; // Round to nearest
            } else {
                rssi = radio_getRssi();
                reinitFilter = false;
            }
        }
    } else {
        // Reinit required if current operating status is TX or OFF
        reinitFilter = true;
    }

    /*
     * Forward the periodic update step to the currently active opMode handler.
     * Call is placed after RSSI update to allow handler's code have a fresh
     * version of the RSSI level.
     */
    currMode->update(&rtxStatus, reconfigure);
}

rssi_t rtx_getRssi()
{
    return rssi;
}

bool rtx_rxSquelchOpen()
{
    return currMode->rxSquelchOpen();
}

int rtx_addPacketRx(struct pktDesc *packet)
{
    int ret;

    if (packet->status != PKT_STATUS_IDLE)
        return -EPERM;

    if ((packet->buffer == NULL) || (packet->size == 0))
        return -EINVAL;

    packet->status = PKT_STATUS_SUBMITTED;
    packet->res = 0;
    ret = currMode->addPacketRx(packet);
    if (ret)
        packet->status = PKT_STATUS_IDLE;

    return ret;
}

int rtx_addPacketTx(struct pktDesc *packet)
{
    int ret;

    if (packet->status != PKT_STATUS_IDLE)
        return -EPERM;

    if ((packet->buffer == NULL) || (packet->size == 0))
        return -EINVAL;

    packet->status = PKT_STATUS_SUBMITTED;
    packet->res = 0;
    ret = currMode->addPacketTx(packet);
    if (ret)
        packet->status = PKT_STATUS_IDLE;

    return ret;
}
