/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <catch2/catch_test_macros.hpp>

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "emulator.h"
#include "rtx/OpMode_M17.hpp"
#include "rtx/rtx.h"

/*
 * Drives the OpMode_M17 state machine on the Linux platform. PTT is the
 * emulator_state.PTTstatus flag read by platform_getPttStatus(). The RX
 * baseband comes from /tmp/baseband.raw, the path set in audio_linux.c: the
 * demodulator needs it to open its input stream.
 */

static const char *BASEBAND_FILE = "/tmp/baseband.raw";
static constexpr size_t BASEBAND_SAMPLES = 1024;

/*
 * Provides the baseband file for the duration of a test. A file already
 * there is left alone, as the emulator may be using it; a file created here
 * is removed afterwards.
 */
class BasebandFile
{
public:
    BasebandFile()
    {
        FILE *fp = fopen(BASEBAND_FILE, "rb");
        if (fp != NULL) {
            fclose(fp);
            return;
        }

        int16_t zeros[BASEBAND_SAMPLES] = { 0 };

        fp = fopen(BASEBAND_FILE, "wb");
        REQUIRE(fp != NULL);
        created = true;
        REQUIRE(fwrite(zeros, sizeof(int16_t), BASEBAND_SAMPLES, fp)
                == BASEBAND_SAMPLES);
        fclose(fp);
    }

    ~BasebandFile()
    {
        if (created)
            remove(BASEBAND_FILE);
    }

private:
    bool created = false;
};

static void initStatus(rtxStatus_t *status)
{
    memset(status, 0x00, sizeof(rtxStatus_t));
    status->opMode = OPMODE_M17;
    status->opStatus = OFF;
    strncpy(status->source_address, "N0CALL", sizeof(status->source_address));
}

// Statically allocated, as in rtx.cpp
static OpMode_M17 m17;

TEST_CASE("M17 OpMode: PTT with PTT disabled stays in RX", "[m17][rtx]")
{
    BasebandFile baseband;
    rtxStatus_t status;

    initStatus(&status);
    emulator_state.PTTstatus = false;
    m17.enable();

    m17.update(&status, true);
    REQUIRE(status.opStatus == RX);

    // PTT pressed while the UI is in a menu
    status.pttDisable = 1;
    emulator_state.PTTstatus = true;
    for (int i = 0; i < 3; i++) {
        m17.update(&status, false);
        REQUIRE(status.opStatus == RX);
    }

    // PTT released, then back to the main screen
    emulator_state.PTTstatus = false;
    status.pttDisable = 0;
    m17.update(&status, false);
    REQUIRE(status.opStatus == RX);

    m17.disable();
}

TEST_CASE("M17 OpMode: OFF state goes back to RX when TX cannot start",
          "[m17][rtx]")
{
    BasebandFile baseband;
    rtxStatus_t status;

    initStatus(&status);
    emulator_state.PTTstatus = false;
    m17.enable();

    m17.update(&status, true);
    REQUIRE(status.opStatus == RX);

    SECTION("PTT gate closed before TX starts")
    {
        emulator_state.PTTstatus = true;
        m17.update(&status, false);
        REQUIRE(status.opStatus == OFF);

        status.pttDisable = 1;
        m17.update(&status, false);
        REQUIRE(status.opStatus == RX);
    }

    SECTION("PTT released before TX starts")
    {
        emulator_state.PTTstatus = true;
        m17.update(&status, false);
        REQUIRE(status.opStatus == OFF);

        emulator_state.PTTstatus = false;
        m17.update(&status, false);
        REQUIRE(status.opStatus == RX);
    }

    SECTION("Packet refused by the hard TX lockout")
    {
        struct m17Packet pkt = {};
        strncpy(pkt.src, "N0CALL", sizeof(pkt.src));
        strncpy(pkt.dst, "TE5ST", sizeof(pkt.dst));

        struct pktDesc desc = {};
        desc.status = PKT_STATUS_SUBMITTED;
        desc.buffer = &pkt;
        desc.size = M17_PKT_HEADER + 16;

        status.txDisable = 1;
        status.pttDisable = 1;
        REQUIRE(m17.addPacketTx(&desc) == 0);

        m17.update(&status, false);
        REQUIRE(status.opStatus == OFF);

        m17.update(&status, false);
        REQUIRE(desc.status == PKT_STATUS_ERROR);
        REQUIRE(desc.res == -EPERM);
        REQUIRE(status.opStatus == RX);
    }

    m17.update(&status, false);
    REQUIRE(status.opStatus == RX);

    emulator_state.PTTstatus = false;
    m17.disable();
}
