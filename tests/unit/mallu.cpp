/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <catch2/catch_test_macros.hpp>
#include <cstring>
#include <map>
#include <string>
#include "core/mallu.h"

/* A codeplug of channel names: missing positions are empty, 20 channels. */
static std::map<int, std::string> names;

static int readName(uint16_t pos, char *name, size_t size, void *ctx)
{
    (void)ctx;

    if (pos >= 20)
        return -1;

    auto it = names.find(pos);
    if (it == names.end())
        return 1;

    strncpy(name, it->second.c_str(), size - 1);
    name[size - 1] = '\0';
    return 0;
}

static std::string kindCall(const char *name, enum malluKind *kind)
{
    char call[MALLU_CALL_LEN] = "X";

    *kind = mallu_channelKind(name, call, sizeof(call));
    return call;
}

TEST_CASE("Channel kind from the name", "[mallu]")
{
    enum malluKind k;

    REQUIRE(kindCall("GW DB0ABC", &k) == "DB0ABC");
    REQUIRE(k == MALLU_GW);
    REQUIRE(kindCall("GW-DB0XYZ Berlin", &k) == "DB0XYZ");
    REQUIRE(k == MALLU_GW);
    REQUIRE(kindCall("GW:  DM0K", &k) == "DM0K");
    REQUIRE(k == MALLU_GW);
    REQUIRE(kindCall("GW", &k) == "X");
    REQUIRE(k == MALLU_GW);
    REQUIRE(kindCall("PKT DB0FHN", &k) == "DB0FHN");
    REQUIRE(k == MALLU_PKT);
    REQUIRE(mallu_channelKind("APRS", NULL, 0) == MALLU_APRS);
    REQUIRE(mallu_channelKind("RPT DB0XX", NULL, 0) == MALLU_RPT);
    REQUIRE(mallu_channelKind("SX 145.500", NULL, 0) == MALLU_SX);

    /* Not a kind: other word, lower case, no separator. */
    REQUIRE(mallu_channelKind("GWX", NULL, 0) == MALLU_NONE);
    REQUIRE(mallu_channelKind("gw DB0ABC", NULL, 0) == MALLU_NONE);
    REQUIRE(mallu_channelKind("S20", NULL, 0) == MALLU_NONE);
    REQUIRE(mallu_channelKind("", NULL, 0) == MALLU_NONE);

    /* The call is cut to the buffer. */
    char small[4];
    REQUIRE(mallu_channelKind("GW DB0ABC", small, sizeof(small)) == MALLU_GW);
    REQUIRE(std::string(small) == "DB0");
}

TEST_CASE("Next channel of a kind", "[mallu]")
{
    char call[MALLU_CALL_LEN];

    names = { { 0, "S20" },        { 1, "GW DB0ABC" }, { 3, "GWX" },
              { 4, "PKT DB0FHN" }, { 6, "GW-DB0XYZ" }, { 7, "GW" },
              { 9, "APRS" } };

    strcpy(call, "DEF");
    REQUIRE(mallu_findKind(MALLU_GW, -1, readName, NULL, call,
                           sizeof(call)) == 1);
    REQUIRE(std::string(call) == "DB0ABC");
    REQUIRE(mallu_findKind(MALLU_GW, 1, readName, NULL, call,
                           sizeof(call)) == 6);
    REQUIRE(std::string(call) == "DB0XYZ");
    strcpy(call, "DEF");
    REQUIRE(mallu_findKind(MALLU_GW, 6, readName, NULL, call,
                           sizeof(call)) == 7);
    REQUIRE(std::string(call) == "DEF");
    REQUIRE(mallu_findKind(MALLU_GW, 7, readName, NULL, call,
                           sizeof(call)) == -1);
    REQUIRE(mallu_findKind(MALLU_PKT, -1, readName, NULL, NULL, 0) == 4);
    REQUIRE(mallu_findKind(MALLU_APRS, -1, readName, NULL, NULL, 0) == 9);
    REQUIRE(mallu_findKind(MALLU_RPT, -1, readName, NULL, NULL, 0) == -1);
}

TEST_CASE("Request text", "[mallu]")
{
    char out[32];

    REQUIRE(mallu_serviceCount == 24);
    REQUIRE(std::string(mallu_services[0].prefix) == "WX");

    REQUIRE(mallu_buildRequest(out, sizeof(out), 0, "BERLIN") == 9);
    REQUIRE(std::string(out) == "WX BERLIN");

    /* News takes no text: what was typed is left out. */
    REQUIRE(mallu_buildRequest(out, sizeof(out), 1, "ignored") == 4);
    REQUIRE(std::string(out) == "NEWS");
    REQUIRE(mallu_buildRequest(out, sizeof(out), 0, "") == 2);
    REQUIRE(std::string(out) == "WX");
    REQUIRE(mallu_buildRequest(out, sizeof(out), 0, NULL) == 2);

    /* Too long or unknown service. */
    REQUIRE(mallu_buildRequest(out, 9, 0, "BERLIN") == 0);
    REQUIRE(mallu_buildRequest(out, 10, 0, "BERLIN") == 9);
    REQUIRE(mallu_buildRequest(out, sizeof(out), 99, "X") == 0);
    REQUIRE(out[0] == '\0');
}

TEST_CASE("Gateway hunt over the GW channels", "[mallu]")
{
    struct malluHunt h;

    names = { { 1, "GW DB0ABC" }, { 6, "GW-DB0XYZ" }, { 7, "GW" } };

    /* Without a default gateway the GW channel without a call is skipped. */
    REQUIRE(mallu_huntStart(&h, readName, NULL, ""));
    REQUIRE(h.state == MALLU_HUNT_SEND);
    REQUIRE(h.channel == 1);
    REQUIRE(std::string(h.call) == "DB0ABC");

    mallu_huntSent(&h, true, 1000, readName, NULL, "");
    REQUIRE(h.state == MALLU_HUNT_WAIT);
    REQUIRE(h.tries == 1);

    /* Another station does not end the wait; no answer in time does. */
    REQUIRE_FALSE(mallu_huntAnswer(&h, "DL1ABC"));
    mallu_huntTick(&h, 1000 + MALLU_ANSWER_TIMEOUT_MS - 1, readName, NULL,
                   "");
    REQUIRE(h.state == MALLU_HUNT_WAIT);
    mallu_huntTick(&h, 1000 + MALLU_ANSWER_TIMEOUT_MS, readName, NULL, "");
    REQUIRE(h.state == MALLU_HUNT_SEND);
    REQUIRE(h.channel == 6);
    REQUIRE(std::string(h.call) == "DB0XYZ");

    /* Sending fails: the next one, none left without a default. */
    mallu_huntSent(&h, false, 2000, readName, NULL, "");
    REQUIRE(h.state == MALLU_HUNT_FAILED);

    /* With a default gateway channel 7 is asked with it, and answers. */
    REQUIRE(mallu_huntStart(&h, readName, NULL, "DM0GW"));
    mallu_huntSent(&h, false, 0, readName, NULL, "DM0GW");
    REQUIRE(h.channel == 6);
    mallu_huntSent(&h, false, 0, readName, NULL, "DM0GW");
    REQUIRE(h.channel == 7);
    REQUIRE(std::string(h.call) == "DM0GW");
    mallu_huntSent(&h, true, 0xFFFFFF00u, readName, NULL, "DM0GW");
    REQUIRE(mallu_huntAnswer(&h, "DM0GW-1"));
    REQUIRE(h.state == MALLU_HUNT_DONE);
    REQUIRE_FALSE(mallu_huntAnswer(&h, "DM0GW"));
}

TEST_CASE("Gateway hunt without GW channels", "[mallu]")
{
    struct malluHunt h;

    names = { { 0, "S20" } };

    REQUIRE_FALSE(mallu_huntStart(&h, readName, NULL, NULL));
    REQUIRE(h.state == MALLU_HUNT_FAILED);

    /* The default gateway on the current channel, asked once. */
    REQUIRE(mallu_huntStart(&h, readName, NULL, "DM0GW"));
    REQUIRE(h.channel == -1);
    mallu_huntSent(&h, true, 0xFFFFFF00u, readName, NULL, "DM0GW");
    mallu_huntTick(&h, 0xFFFFFF00u + MALLU_ANSWER_TIMEOUT_MS, readName, NULL,
                   "DM0GW");
    REQUIRE(h.state == MALLU_HUNT_FAILED);
}
