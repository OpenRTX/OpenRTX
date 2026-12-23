/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef TUSB_OS_CUSTOM_H
#define TUSB_OS_CUSTOM_H

#include <pthread.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Operating system layer for TinyUSB (OPT_OS_CUSTOM). TinyUSB includes this
 * header by this name and prescribes the names below, typedefs included; see
 * osal/osal.h in its sources. TinyUSB is C, so nothing here is C++.
 */

/** Section also entered by the USB interrupt. */
typedef struct {
    uint8_t _unused; ///< Interrupts are masked, so there is no state to keep.
} osal_spinlock_t;

#define OSAL_SPINLOCK_DEF(_name, _int_set) osal_spinlock_t _name

typedef pthread_mutex_t osal_mutex_def_t;
typedef pthread_mutex_t *osal_mutex_t;

/** Queue of fixed-size items with one reader, written by interrupts too. */
typedef struct {
    uint8_t *data;     ///< Storage, depth items long.
    void *waiting;     ///< Thread waiting for an item, or NULL.
    uint16_t itemSize; ///< Size of an item, in bytes.
    uint16_t depth;    ///< Number of items the queue can hold.
    uint16_t head;     ///< Position of the oldest item.
    uint16_t count;    ///< Number of items queued.
} osal_queue_def_t;

typedef osal_queue_def_t *osal_queue_t;

#define OSAL_QUEUE_DEF(_int_set, _name, _depth, _type) \
    static _type _name##_data[_depth];                 \
    static osal_queue_def_t _name = {                  \
        .data = (uint8_t *)_name##_data,               \
        .waiting = NULL,                               \
        .itemSize = sizeof(_type),                     \
        .depth = _depth,                               \
        .head = 0,                                     \
        .count = 0,                                    \
    }

/**
 * Prepare a section shared with the USB interrupt.
 *
 * @param lock: the section's lock.
 */
void osal_spin_init(osal_spinlock_t *lock);

/**
 * Enter a section shared with the USB interrupt. Sections can be nested.
 *
 * @param lock: the section's lock.
 * @param in_isr: whether the caller is an interrupt handler.
 */
void osal_spin_lock(osal_spinlock_t *lock, bool in_isr);

/**
 * Leave a section shared with the USB interrupt.
 *
 * @param lock: the section's lock.
 * @param in_isr: whether the caller is an interrupt handler.
 */
void osal_spin_unlock(osal_spinlock_t *lock, bool in_isr);

static inline osal_mutex_t osal_mutex_create(osal_mutex_def_t *def)
{
    return (pthread_mutex_init(def, NULL) == 0) ? def : NULL;
}

static inline bool osal_mutex_delete(osal_mutex_t mutex)
{
    return pthread_mutex_destroy(mutex) == 0;
}

/* TinyUSB only asks to wait forever, so the timeout is ignored */
static inline bool osal_mutex_lock(osal_mutex_t mutex, uint32_t msec)
{
    (void)msec;

    return pthread_mutex_lock(mutex) == 0;
}

static inline bool osal_mutex_unlock(osal_mutex_t mutex)
{
    return pthread_mutex_unlock(mutex) == 0;
}

static inline osal_queue_t osal_queue_create(osal_queue_def_t *def)
{
    return def;
}

static inline bool osal_queue_delete(osal_queue_t queue)
{
    (void)queue;

    return true;
}

/**
 * Take the oldest item from a queue. One thread only may do this.
 *
 * @param queue: the queue.
 * @param item: destination of the item.
 * @param msec: zero to return at once when the queue is empty; any other
 * value waits for an item.
 * @return true when an item was taken.
 */
bool osal_queue_receive(osal_queue_t queue, void *item, uint32_t msec);

/**
 * Add an item to a queue and wake its reader. An interrupt handler calling
 * this must have saved the context of the thread it interrupted, since the
 * reader may be the next thread to run.
 *
 * @param queue: the queue.
 * @param item: the item to copy into the queue.
 * @param in_isr: whether the caller is an interrupt handler.
 * @return false when the queue is full.
 */
bool osal_queue_send(osal_queue_t queue, const void *item, bool in_isr);

/**
 * Check whether a queue is empty.
 *
 * @param queue: the queue.
 * @return true when it holds no items.
 */
bool osal_queue_empty(osal_queue_t queue);

/**
 * Put the calling thread to sleep.
 *
 * @param msec: how long, in milliseconds.
 */
void osal_task_delay(uint32_t msec);

#ifdef __cplusplus
}
#endif

#endif /* TUSB_OS_CUSTOM_H */
