/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef MESSAGE_SOURCE_H
#define MESSAGE_SOURCE_H

#include "core/messages.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Protocol source translating between M17 SMS packets and message inbox
 * entries, to be registered with messages_registerSource().
 */
extern const struct messageSrc m17_sms_src;

#ifdef __cplusplus
}
#endif

#endif /* MESSAGE_SOURCE_H */
