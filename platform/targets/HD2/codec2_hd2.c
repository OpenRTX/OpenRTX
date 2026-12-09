/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Upstream codec2 API (codec2.h) on top of Codec2-mod. Codec2-mod uses the
 * same function names with different signatures, so its library is built
 * with codec2_init/encode/decode renamed to c2mod_* (see CMakeLists.txt), and
 * the same renaming applies here while its header is included.
 */

#include <stdlib.h>

#define codec2_init c2mod_init
#define codec2_encode c2mod_encode
#define codec2_decode c2mod_decode
#include "codec2_mod.h"
#undef codec2_init
#undef codec2_encode
#undef codec2_decode

#include "codec2.h"

struct CODEC2 {
    codec2_t state;
};

struct CODEC2 *codec2_create(int mode)
{
    if (mode != CODEC2_MODE_3200)
        return NULL;

    struct CODEC2 *codec = malloc(sizeof(struct CODEC2));
    if (codec != NULL)
        c2mod_init(&codec->state);

    return codec;
}

void codec2_destroy(struct CODEC2 *codec2_state)
{
    free(codec2_state);
}

void codec2_encode(struct CODEC2 *codec2_state, unsigned char *bytes,
                   short speech_in[])
{
    c2mod_encode(&codec2_state->state, bytes, speech_in);
}

void codec2_decode(struct CODEC2 *codec2_state, short speech_out[],
                   const unsigned char *bytes)
{
    c2mod_decode(&codec2_state->state, speech_out, bytes);
}
