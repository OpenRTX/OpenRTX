/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef MALLU_H
#define MALLU_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * mallu: Internet services over a gateway station and channel kinds, ported
 * from the mallu firmware for the Quansheng UV-K5.
 *
 * The kind of a channel is the start of its name, so it can be set with any
 * codeplug editor: "GW DB0ABC" is the gateway DB0ABC, "PKT ..." packet radio,
 * "APRS", "RPT ..." a repeater, "SX ..." simplex. The kind is written in
 * capitals and followed by a space, '-', ':' or the end of the name.
 *
 * An Internet request is a short text message ("WX BERLIN") sent to the
 * gateway, which answers with one message. With GW channels the radio tries
 * the first one, and the next one when no answer comes, until none is left.
 *
 * Everything here is hardware independent and has no state of its own except
 * the hunt structure owned by the caller.
 */

/** Channel kinds. */
enum malluKind {
    MALLU_NONE = 0, /**< No kind in the name.        */
    MALLU_GW,       /**< "GW <call>": Internet gateway. */
    MALLU_PKT,      /**< "PKT": packet radio.        */
    MALLU_APRS,     /**< "APRS".                      */
    MALLU_RPT,      /**< "RPT": repeater.             */
    MALLU_SX,       /**< "SX": simplex.               */
    MALLU_KINDS
};

/** Longest gateway callsign kept, including the NUL terminator. */
#define MALLU_CALL_LEN 10

/** Time to wait for the answer of a gateway before the next one is tried. */
#define MALLU_ANSWER_TIMEOUT_MS 90000u

/**
 * Kind of a channel from the start of its name.
 *
 * @param name: channel name, NUL terminated.
 * @param call: if not NULL and the name has a word after the kind, that word
 * is copied here (at most callSize - 1 characters), e.g. "DB0ABC".
 * @param callSize: size of the call buffer.
 * @return the kind, MALLU_NONE when the name does not start with one.
 */
enum malluKind mallu_channelKind(const char *name, char *call,
                                 size_t callSize);

/**
 * Reads the name of the channel at a position of the codeplug.
 *
 * @param pos: channel position, starting at 0.
 * @param name: buffer for the NUL terminated name.
 * @param size: size of the buffer.
 * @param ctx: caller data.
 * @return 0 when the channel exists, a positive value when the position is
 * empty (the search goes on), a negative value after the last channel.
 */
typedef int (*malluNameReader)(uint16_t pos, char *name, size_t size,
                               void *ctx);

/**
 * Next channel of a kind.
 *
 * @param kind: the kind looked for.
 * @param after: position to start after, -1 to start at the first channel.
 * @param read: reads channel names.
 * @param ctx: passed to read.
 * @param call: see mallu_channelKind(), may be NULL.
 * @param callSize: size of the call buffer.
 * @return the position of the channel, -1 when there is none.
 */
int mallu_findKind(enum malluKind kind, int after, malluNameReader read,
                   void *ctx, char *call, size_t callSize);

/** An Internet service of the gateway. */
struct malluService {
    const char *name;   /**< Name in the menu.                           */
    const char *prefix; /**< Request word for the gateway, e.g. "WX".     */
    const char *label;  /**< What to type, "" when nothing is needed.     */
};

/** The services, in menu order. */
extern const struct malluService mallu_services[];

/** Number of entries in mallu_services. */
extern const size_t mallu_serviceCount;

/**
 * Builds the request text: the prefix of the service, then the text typed
 * by the user, if the service takes one.
 *
 * @param out: buffer for the NUL terminated request.
 * @param size: size of the buffer.
 * @param service: index into mallu_services.
 * @param text: text typed by the user, may be NULL or empty.
 * @return length of the request, 0 if it does not fit or the service is
 * unknown.
 */
size_t mallu_buildRequest(char *out, size_t size, size_t service,
                          const char *text);

/** State of a gateway hunt. */
enum malluHuntState {
    MALLU_HUNT_IDLE = 0, /**< Nothing going on.                    */
    MALLU_HUNT_SEND,     /**< Tune to channel, then send request.  */
    MALLU_HUNT_WAIT,     /**< Request sent, waiting for the answer. */
    MALLU_HUNT_DONE,     /**< The answer came.                     */
    MALLU_HUNT_FAILED,   /**< No gateway answered.                 */
};

/** A gateway hunt, owned by the caller. */
struct malluHunt {
    int channel;               /**< GW channel in use, -1 = stay where we are. */
    uint32_t since;            /**< Time the request went out, in ms.          */
    uint8_t state;             /**< enum malluHuntState.                       */
    uint8_t tries;             /**< Gateways asked so far.                     */
    char call[MALLU_CALL_LEN]; /**< Gateway asked now.                         */
};

/**
 * Starts a hunt: the first GW channel, or the default gateway when there is
 * no GW channel.
 *
 * @param fallback: gateway used when a GW channel has no call, or when there
 * are no GW channels; may be NULL or empty.
 * @return true when there is a gateway to ask (state SEND), false when there
 * is none at all (state FAILED).
 */
bool mallu_huntStart(struct malluHunt *h, malluNameReader read, void *ctx,
                     const char *fallback);

/**
 * The request went out (ok) or could not be sent: in the second case the
 * next GW channel is tried at once.
 */
void mallu_huntSent(struct malluHunt *h, bool ok, uint32_t now,
                    malluNameReader read, void *ctx, const char *fallback);

/**
 * A message came in. Returns true when it is the answer of the gateway asked
 * now (the hunt is DONE then).
 */
bool mallu_huntAnswer(struct malluHunt *h, const char *sender);

/**
 * Call regularly while waiting: after MALLU_ANSWER_TIMEOUT_MS without an
 * answer the next GW channel is tried (state SEND), or the hunt FAILED when
 * none is left.
 */
void mallu_huntTick(struct malluHunt *h, uint32_t now, malluNameReader read,
                    void *ctx, const char *fallback);

#ifdef __cplusplus
}
#endif

#endif /* MALLU_H */
