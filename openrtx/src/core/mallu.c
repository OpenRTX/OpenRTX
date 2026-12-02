/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "core/mallu.h"
#include <string.h>

static const char *const kindNames[MALLU_KINDS] = {
    "", "GW", "PKT", "APRS", "RPT", "SX",
};

static bool isSeparator(char c)
{
    return c == ' ' || c == '-' || c == ':';
}

static void copyString(char *dst, size_t size, const char *src)
{
    size_t i = 0;

    if (dst == NULL || size == 0)
        return;

    if (src != NULL) {
        while (src[i] != '\0' && i + 1 < size) {
            dst[i] = src[i];
            i++;
        }
    }

    dst[i] = '\0';
}

enum malluKind mallu_channelKind(const char *name, char *call,
                                 size_t callSize)
{
    if (name == NULL)
        return MALLU_NONE;

    for (int k = MALLU_GW; k < MALLU_KINDS; k++) {
        size_t len = strlen(kindNames[k]);
        const char *p = name + len;

        if (strncmp(name, kindNames[k], len) != 0)
            continue;

        if (*p != '\0' && !isSeparator(*p))
            continue;

        while (isSeparator(*p))
            p++;

        if (call != NULL && callSize > 0 && *p > ' ' && *p < 127) {
            size_t i = 0;

            while (p[i] > ' ' && p[i] < 127 && i + 1 < callSize) {
                call[i] = p[i];
                i++;
            }

            call[i] = '\0';
        }

        return (enum malluKind)k;
    }

    return MALLU_NONE;
}

int mallu_findKind(enum malluKind kind, int after, malluNameReader read,
                   void *ctx, char *call, size_t callSize)
{
    char name[33];

    if (read == NULL || kind <= MALLU_NONE || kind >= MALLU_KINDS)
        return -1;

    for (long pos = (long)after + 1; pos <= 0xFFFF; pos++) {
        int r;

        name[0] = '\0';
        r = read((uint16_t)pos, name, sizeof(name), ctx);
        if (r < 0)
            return -1;

        if (r > 0)
            continue;

        name[sizeof(name) - 1] = '\0';
        if (mallu_channelKind(name, call, callSize) == kind)
            return (int)pos;
    }

    return -1;
}

const struct malluService mallu_services[] = {
    { "Weather",       "WX",     "PLACE"        },
    { "News",          "NEWS",   ""             },
    { "Wikipedia",     "WIKI",   "SEARCH"       },
    { "Time",          "TIME",   ""             },
    { "Sun + Moon",    "SUN",    "PLACE"        },
    { "Train Times",   "BAHN",   "STATION"      },
    { "Holidays",      "FEIERTAG", ""           },
    { "Ping",          "PING",   "HOST OR IP"   },
    { "Traceroute",    "TRACE",  "HOST OR IP"   },
    { "DNS Lookup",    "DNS",    "HOST"         },
    { "Whois",         "WHOIS",  "DOMAIN"       },
    { "Website Check", "WEB",    "ADDRESS"      },
    { "Port Check",    "PORT",   "HOST PORT"    },
    { "Gateway IP",    "IP",     ""             },
    { "Band Cond.",    "SOLAR",  ""             },
    { "DX Cluster",    "DXC",    ""             },
    { "Callsign",      "CALL",   "CALLSIGN"     },
    { "QTH Locator",   "LOC",    "PLACE"        },
    { "Calculator",    "CALC",   "TERM"         },
    { "Currency",      "FX",     "100 USD EUR"  },
    { "Crypto",        "CRYPTO", "COIN"         },
    { "Telegram",      "TG",     "MESSAGE"      },
    { "E-Mail",        "MAIL",   "TO"           },
    { "Help",          "HELP",   ""             },
};

const size_t mallu_serviceCount =
    sizeof(mallu_services) / sizeof(mallu_services[0]);

size_t mallu_buildRequest(char *out, size_t size, size_t service,
                          const char *text)
{
    const struct malluService *s;
    size_t len;
    size_t textLen = 0;

    if (out == NULL || size == 0)
        return 0;

    out[0] = '\0';
    if (service >= mallu_serviceCount)
        return 0;

    s = &mallu_services[service];
    len = strlen(s->prefix);
    if (s->label[0] != '\0' && text != NULL)
        textLen = strlen(text);

    if (len + (textLen > 0 ? 1 + textLen : 0) + 1 > size)
        return 0;

    memcpy(out, s->prefix, len);
    if (textLen > 0) {
        out[len++] = ' ';
        memcpy(out + len, text, textLen);
        len += textLen;
    }

    out[len] = '\0';
    return len;
}

/* Next GW channel after the current one, or FAILED when none is left. */
static void huntNext(struct malluHunt *h, malluNameReader read, void *ctx,
                     const char *fallback)
{
    if (h->channel < 0) {
        h->state = MALLU_HUNT_FAILED;
        return;
    }

    /* A GW channel without a call and no default gateway is skipped. */
    do {
        copyString(h->call, sizeof(h->call), fallback);
        h->channel = mallu_findKind(MALLU_GW, h->channel, read, ctx,
                                    h->call, sizeof(h->call));
    } while (h->channel >= 0 && h->call[0] == '\0');

    h->state = (h->channel < 0) ? MALLU_HUNT_FAILED : MALLU_HUNT_SEND;
}

bool mallu_huntStart(struct malluHunt *h, malluNameReader read, void *ctx,
                     const char *fallback)
{
    h->since = 0;
    h->tries = 0;
    copyString(h->call, sizeof(h->call), fallback);
    h->channel = mallu_findKind(MALLU_GW, -1, read, ctx, h->call,
                                sizeof(h->call));

    if (h->channel >= 0 && h->call[0] == '\0') {
        huntNext(h, read, ctx, fallback);
        return h->state == MALLU_HUNT_SEND;
    }

    h->state = (h->call[0] == '\0') ? MALLU_HUNT_FAILED : MALLU_HUNT_SEND;
    return h->state == MALLU_HUNT_SEND;
}

void mallu_huntSent(struct malluHunt *h, bool ok, uint32_t now,
                    malluNameReader read, void *ctx, const char *fallback)
{
    if (h->state != MALLU_HUNT_SEND)
        return;

    if (ok) {
        h->state = MALLU_HUNT_WAIT;
        h->since = now;
        if (h->tries < 255)
            h->tries++;
    } else {
        huntNext(h, read, ctx, fallback);
    }
}

/* Compares two callsigns, ignoring an SSID ("DB0ABC-10") on either side. */
static bool sameCall(const char *a, const char *b)
{
    while (*a != '\0' && *a != '-' && *a == *b) {
        a++;
        b++;
    }

    return (*a == '\0' || *a == '-') && (*b == '\0' || *b == '-');
}

bool mallu_huntAnswer(struct malluHunt *h, const char *sender)
{
    if (sender == NULL || h->call[0] == '\0')
        return false;

    if (h->state != MALLU_HUNT_WAIT && h->state != MALLU_HUNT_SEND)
        return false;

    if (!sameCall(sender, h->call))
        return false;

    h->state = MALLU_HUNT_DONE;
    return true;
}

void mallu_huntTick(struct malluHunt *h, uint32_t now, malluNameReader read,
                    void *ctx, const char *fallback)
{
    if (h->state != MALLU_HUNT_WAIT)
        return;

    if ((uint32_t)(now - h->since) >= MALLU_ANSWER_TIMEOUT_MS)
        huntNext(h, read, ctx, fallback);
}
