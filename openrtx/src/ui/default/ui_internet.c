/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/*
 * mallu Internet menu: pick a service, type the text, the request goes as an
 * M17 text message to a gateway station, which answers with one message.
 *
 * The gateways are the channels named "GW <call>" (see core/mallu.h). The
 * radio tunes to the first one, sends the request to <call> and waits; when
 * no answer comes it tries the next GW channel, until none is left. Then it
 * goes back to the channel the user was on and opens the answer.
 */

#include "hwconfig.h"
#include <errno.h>
#include <stdio.h>
#include <stddef.h>
#include <string.h>
#include "ui/ui_default.h"
#include "ui/ui_strings.h"
#include "core/input.h"
#include "core/messages.h"
#include "core/mallu.h"
#include "core/voicePromptUtils.h"
#include "core/beeps.h"
#include "interfaces/cps_io.h"
#include "interfaces/delays.h"

/* Needs the inbox for the M17 text messages. */
#ifdef CONFIG_MESSAGES

extern void _ui_drawMenuList(uint8_t selected,
                             int (*getCurrentEntry)(char *buf, uint8_t max_len,
                                                    uint8_t index));
extern void _ui_textInputKeypad(char *buf, uint16_t max_len, kbd_msg_t msg,
                                bool callsign);
extern void _ui_textInputConfirm(char *buf);
extern void _ui_textInputDel(char *buf);

/* Time for the rtx thread to retune before the request goes out, in ms. */
#define NET_TUNE_MS 1000

/* Second shown last on the wait screen. */
static long long lastSecond;

/*
 * Reads the channel names for the gateway search. Only M17 channels can carry
 * a request, so the others are skipped.
 */
static int readName(uint16_t pos, char *name, size_t size, void *ctx)
{
    channel_t ch;
    size_t len;

    (void)ctx;
    if (cps_readChannel(&ch, pos) != 0)
        return -1;

    if (ch.mode != OPMODE_M17)
        return 1;

    len = strnlen(ch.name, sizeof(ch.name));
    if (len >= size)
        len = size - 1;

    memcpy(name, ch.name, len);
    name[len] = '\0';
    return 0;
}

static int getServiceName(char *buf, uint8_t max_len, uint8_t index)
{
    if (index >= mallu_serviceCount)
        return -1;

    sniprintf(buf, max_len, "%s", mallu_services[index].name);
    return 0;
}

/* Newest message sequence, so the answer can be told from older messages. */
static uint32_t newestSequence(void)
{
    uint32_t seq = 0;

    for (size_t i = 0; i < messages_count(); i++) {
        const struct message *m = messages_get(i);

        if ((m != NULL) && (m->sequence > seq))
            seq = m->sequence;
    }

    return seq;
}

static void tune(ui_state_t *ui_state, int16_t pos, bool *sync_rtx)
{
    channel_t ch;

    if (cps_readChannel(&ch, (uint16_t)pos) != 0)
        return;

    state.channel = ch;
    state.channel_index = (uint16_t)pos;
    state.bank_enabled = false;
    ui_state->net_tuned = pos;
    *sync_rtx = true;
}

/* Back to the channel the user was on. */
static void restore(ui_state_t *ui_state, bool *sync_rtx)
{
    if (ui_state->net_tuned < 0)
        return;

    state.channel = ui_state->net_saved;
    state.channel_index = ui_state->net_saved_index;
    state.bank_enabled = ui_state->net_saved_bank;
    ui_state->net_tuned = -1;
    *sync_rtx = true;
}

static void startRequest(ui_state_t *ui_state)
{
    struct malluHunt *h = &ui_state->net_hunt;

    ui_state->net_saved = state.channel;
    ui_state->net_saved_index = state.channel_index;
    ui_state->net_saved_bank = state.bank_enabled;
    ui_state->net_tuned = -1;
    ui_state->net_sending = 0;
    ui_state->net_since = 0;

    /* Without GW channels the request goes to the M17 destination of the
     * current channel, if one is set. */
    mallu_huntStart(h, readName, NULL, state.settings.m17_dest);
    state.ui_screen = INTERNET_WAIT;
}

/* The request goes out on the gateway channel tuned now. */
static void sendRequest(ui_state_t *ui_state, long long now)
{
    struct malluHunt *h = &ui_state->net_hunt;
    char body[sizeof(ui_state->net_text) + 12];
    struct message msg = { 0 };
    size_t len;
    int ret;

    len = mallu_buildRequest(body, sizeof(body), ui_state->net_service,
                             ui_state->net_text);
    if ((len == 0) || (last_state.channel.mode != OPMODE_M17)
        || !messages_canCompose(OPMODE_M17)) {
        mallu_huntSent(h, false, (uint32_t)now, readName, NULL,
                       state.settings.m17_dest);
        return;
    }

    msg.body = body;
    msg.bodyLen = (uint16_t)len;
    msg.mode = OPMODE_M17;
    strncpy(msg.sender, last_state.settings.callsign, sizeof(msg.sender) - 1);
    strncpy(msg.recipient, h->call, sizeof(msg.recipient) - 1);

    ui_state->net_seq = newestSequence();
    ret = messages_send(&msg);
    if (ret == -EBUSY)
        return; /* Another message is going out: try again later. */

    if (ret < 0) {
        mallu_huntSent(h, false, (uint32_t)now, readName, NULL,
                       state.settings.m17_dest);
        return;
    }

    ui_state->net_sending = 1;
    ui_state->net_since = now;
}

/*
 * Looks at the messages newer than the request: the outgoing one tells
 * whether it went out, an incoming one from the gateway is the answer.
 *
 * @return the inbox sequence of the answer, 0 if none yet.
 */
static uint32_t checkMessages(ui_state_t *ui_state, long long now)
{
    struct malluHunt *h = &ui_state->net_hunt;

    for (size_t i = 0; i < messages_count(); i++) {
        const struct message *m = messages_get(i);

        if ((m == NULL) || (m->sequence <= ui_state->net_seq))
            continue;

        if ((m->direction == MSG_DIR_TX) && ui_state->net_sending
            && (strcmp(m->recipient, h->call) == 0)) {
            if (m->status == MSG_STATUS_SENT) {
                ui_state->net_sending = 0;
                ui_state->net_since = now;
                mallu_huntSent(h, true, (uint32_t)now, readName, NULL,
                               state.settings.m17_dest);
            } else if (m->status == MSG_STATUS_FAILED) {
                ui_state->net_sending = 0;
                mallu_huntSent(h, false, (uint32_t)now, readName, NULL,
                               state.settings.m17_dest);
            }
        } else if ((m->direction == MSG_DIR_RX)
                   && mallu_huntAnswer(h, m->sender)) {
            return m->sequence;
        }
    }

    return 0;
}

bool _ui_internetTick(ui_state_t *ui_state, bool *sync_rtx)
{
    struct malluHunt *h = &ui_state->net_hunt;
    long long now = getTick();
    uint8_t before = h->state;
    uint32_t answer;
    bool newSecond;

    switch (h->state) {
        case MALLU_HUNT_SEND:
            if ((h->channel >= 0) && (ui_state->net_tuned != h->channel)) {
                tune(ui_state, (int16_t)h->channel, sync_rtx);
                ui_state->net_since = now;
                ui_state->net_sending = 0;
                return true;
            }

            if (ui_state->net_sending) {
                checkMessages(ui_state, now);
            } else if ((now - ui_state->net_since) >= NET_TUNE_MS) {
                sendRequest(ui_state, now);
            }
            break;

        case MALLU_HUNT_WAIT:
            answer = checkMessages(ui_state, now);
            if (answer != 0) {
                size_t idx = messages_findBySequence(answer);

                restore(ui_state, sync_rtx);
                h->state = MALLU_HUNT_IDLE;
                ui_state->messages_detail_seq = answer;
                ui_state->messages_list_seq = answer;
                ui_state->detail_scroll = 0;
                ui_state->detail_scroll_max = 0;
                if (idx != SIZE_MAX)
                    messages_markRead(idx, true);
                if (state.ui_screen == INTERNET_WAIT)
                    state.ui_screen = MESSAGES_DETAIL;
                vp_beep(BEEP_NEW_MESSAGE, LONG_BEEP);
                return true;
            }

            mallu_huntTick(h, (uint32_t)now, readName, NULL,
                           state.settings.m17_dest);
            break;

        case MALLU_HUNT_FAILED:
            restore(ui_state, sync_rtx);
            break;

        default:
            return false;
    }

    /* The wait screen counts the seconds. */
    newSecond = (now / 1000) != lastSecond;
    lastSecond = now / 1000;
    return (h->state != before)
           || (newSecond && (state.ui_screen == INTERNET_WAIT));
}

void _ui_fsmInternetList(ui_state_t *ui_state, kbd_msg_t msg)
{
    uint8_t sel = ui_state->net_service;

    if ((msg.keys & KEY_UP) || (msg.keys & KNOB_LEFT)) {
        sel = (sel > 0) ? sel - 1 : (uint8_t)(mallu_serviceCount - 1);
    } else if ((msg.keys & KEY_DOWN) || (msg.keys & KNOB_RIGHT)) {
        sel = ((size_t)sel + 1 < mallu_serviceCount) ? sel + 1 : 0;
    } else if (msg.keys & KEY_ENTER) {
        memset(ui_state->net_text, 0, sizeof(ui_state->net_text));
        if (mallu_services[sel].label[0] == '\0') {
            startRequest(ui_state);
            return;
        }

        ui_state->input_position = 0;
        ui_state->input_number = 0;
        ui_state->input_set = 0;
        ui_state->last_keypress = 0;
        state.ui_screen = INTERNET_INPUT;
    } else if (msg.keys & KEY_ESC) {
        ui_state->menu_selected = M_INTERNET;
        state.ui_screen = MENU_TOP;
    }

    ui_state->net_service = sel;
}

void _ui_fsmInternetInput(ui_state_t *ui_state, kbd_msg_t msg)
{
    if ((msg.keys & KEY_UP) || (msg.keys & KEY_DOWN) || (msg.keys & KEY_LEFT)
        || (msg.keys & KEY_RIGHT) || (msg.keys & KNOB_LEFT)
        || (msg.keys & KNOB_RIGHT)) {
        _ui_textInputDel(ui_state->net_text);
    } else if (input_isCharPressed(msg)) {
        _ui_textInputKeypad(ui_state->net_text,
                            sizeof(ui_state->net_text) - 1, msg, false);
    } else if (msg.keys & KEY_ENTER) {
        _ui_textInputConfirm(ui_state->net_text);
        startRequest(ui_state);
    } else if (msg.keys & KEY_ESC) {
        state.ui_screen = INTERNET_LIST;
    }
}

void _ui_fsmInternetWait(ui_state_t *ui_state, kbd_msg_t msg, bool *sync_rtx)
{
    struct malluHunt *h = &ui_state->net_hunt;

    bool done = (h->state == MALLU_HUNT_FAILED);

    if (!(msg.keys & KEY_ESC) && !(done && (msg.keys & KEY_ENTER)))
        return;

    /* Cancel, or leave the result: back to the own channel. */
    restore(ui_state, sync_rtx);
    h->state = MALLU_HUNT_IDLE;
    state.ui_screen = INTERNET_LIST;
}

void _ui_drawInternetList(ui_state_t *ui_state)
{
    gfx_clearScreen();
    gfx_print(layout.top_pos, layout.top_font, TEXT_ALIGN_CENTER, color_white,
              "Internet");
    _ui_drawMenuList(ui_state->net_service, getServiceName);
}

void _ui_drawInternetInput(ui_state_t *ui_state)
{
    const struct malluService *s = &mallu_services[ui_state->net_service];

    gfx_clearScreen();
    gfx_print(layout.top_pos, layout.top_font, TEXT_ALIGN_CENTER, color_white,
              s->name);
    gfx_print(layout.line1_pos, layout.menu_font, TEXT_ALIGN_LEFT, color_white,
              "%s:", s->label);
    gfx_printLine(1, 2, layout.top_h, CONFIG_SCREEN_HEIGHT - layout.bottom_h,
                  layout.horizontal_pad, layout.input_font, TEXT_ALIGN_CENTER,
                  color_white, ui_state->net_text);
    gfx_print(layout.bottom_pos, layout.bottom_font, TEXT_ALIGN_CENTER,
              color_white, "ENTER = send");
}

void _ui_drawInternetWait(ui_state_t *ui_state)
{
    const struct malluHunt *h = &ui_state->net_hunt;
    int secs = (int)((getTick() - ui_state->net_since) / 1000);
    const char *what;

    switch (h->state) {
        case MALLU_HUNT_SEND:
            what = ui_state->net_sending ? "Sending" : "Tuning";
            break;
        case MALLU_HUNT_WAIT:
            what = "Waiting";
            break;
        case MALLU_HUNT_FAILED:
            what = (h->tries > 0) ? "No answer" : "No gateway";
            break;
        default:
            what = "";
            break;
    }

    gfx_clearScreen();
    gfx_print(layout.top_pos, layout.top_font, TEXT_ALIGN_CENTER, color_white,
              mallu_services[ui_state->net_service].name);

    if (h->call[0] != '\0')
        gfx_print(layout.line1_pos, layout.menu_font, TEXT_ALIGN_CENTER,
                  color_white, "To %s", h->call);

    if (h->state == MALLU_HUNT_WAIT)
        gfx_print(layout.line2_pos, layout.line2_font, TEXT_ALIGN_CENTER,
                  color_white, "%s %ds", what, secs);
    else
        gfx_print(layout.line2_pos, layout.line2_font, TEXT_ALIGN_CENTER,
                  color_white, "%s", what);

    if (h->tries > 1)
        gfx_print(layout.line3_pos, layout.menu_font, TEXT_ALIGN_CENTER,
                  color_white, "Gateway %u", h->tries);

    gfx_print(layout.bottom_pos, layout.bottom_font, TEXT_ALIGN_CENTER,
              color_white, (h->state == MALLU_HUNT_FAILED) ? "ESC = back" :
                                                             "ESC = cancel");
}

#endif /* CONFIG_MESSAGES */
