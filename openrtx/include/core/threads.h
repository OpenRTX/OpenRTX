/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 * 
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef THREADS_H
#define THREADS_H

#include <stddef.h>

/**
 * Threads' stack sizes
 */
#define UI_THREAD_STKSIZE     2048
#ifdef PLATFORM_HD2
// The M17 mode creates the codec2 state on the rtx thread, and interrupts
// nest on its stack: 1 kB overflowed on the HD2
#define RTX_THREAD_STKSIZE    2048
#else
#define RTX_THREAD_STKSIZE    1024
#endif
#define CODEC2_THREAD_STKSIZE 16384
#define AUDIO_THREAD_STKSIZE  512

/**
 * Thread priority levels, UNIX-like: lower level, higher thread priority
 */
#if defined(_MIOSIX) && defined(PLATFORM_HD2)
// Miosix v3 counts the other way: the highest number is the highest priority,
// and a thread created without a priority gets 1.
#define THREAD_PRIO_RT      3
#define THREAD_PRIO_HIGH    2
#define THREAD_PRIO_NORMAL  1
#define THREAD_PRIO_LOW     0
#elif defined(_MIOSIX)
#define THREAD_PRIO_RT      0
#define THREAD_PRIO_HIGH    1
#define THREAD_PRIO_NORMAL  2
#define THREAD_PRIO_LOW     3
#endif

/**
 * Spawn all the threads for the various functionalities.
 */
void create_threads();

#endif /* THREADS_H */
