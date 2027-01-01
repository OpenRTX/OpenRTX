/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <cstring>
#include <interfaces/portability.h>
#include <kernel/kernel.h>
#include <kernel/scheduler/scheduler.h>
#include "tusb.h"

/*
 * TinyUSB's operating system layer on Miosix 2, and the only USB file that
 * calls the kernel. Interrupts do not nest, so a handler needs no lock.
 */

// Name of the USB interrupt handler in the MCU's vector table
#if TU_CHECK_MCU(OPT_MCU_KINETIS_K)
#define USB_IRQHandler USB0_IRQHandler
#else
#define USB_IRQHandler OTG_FS_IRQHandler
#endif

using namespace miosix;

/**
 * Append an item to a queue and make its reader ready to run. Interrupts
 * must be disabled.
 *
 * @param queue: the queue.
 * @param item: the item to copy into the queue.
 * @param reader: set to the thread that was waiting, or to nullptr.
 * @return false when the queue is full.
 */
static bool IRQappend(osal_queue_t queue, const void *item, Thread *&reader)
{
    reader = static_cast<Thread *>(queue->waiting);
    if (queue->count >= queue->depth)
        return false;

    const size_t tail = (queue->head + queue->count) % queue->depth;
    memcpy(queue->data + (tail * queue->itemSize), item, queue->itemSize);
    queue->count++;

    queue->waiting = nullptr;
    if (reader != nullptr)
        reader->IRQwakeup();

    return true;
}

void osal_spin_init(osal_spinlock_t *lock)
{
    (void)lock;
}

void osal_spin_lock(osal_spinlock_t *lock, bool in_isr)
{
    (void)lock;

    if (in_isr == false)
        disableInterrupts();
}

void osal_spin_unlock(osal_spinlock_t *lock, bool in_isr)
{
    (void)lock;

    if (in_isr == false)
        enableInterrupts();
}

bool osal_queue_receive(osal_queue_t queue, void *item, uint32_t msec)
{
    InterruptDisableLock dLock;

    while (queue->count == 0) {
        if (msec == 0)
            return false;

        queue->waiting = Thread::IRQgetCurrentThread();
        Thread::IRQwait();

        InterruptEnableLock eLock(dLock);
        Thread::yield();
    }

    memcpy(item, queue->data + (queue->head * queue->itemSize),
           queue->itemSize);
    queue->head = (queue->head + 1) % queue->depth;
    queue->count--;

    return true;
}

bool osal_queue_send(osal_queue_t queue, const void *item, bool in_isr)
{
    Thread *reader;

    if (in_isr == false) {
        InterruptDisableLock dLock;
        return IRQappend(queue, item, reader);
    }

    if (IRQappend(queue, item, reader) == false)
        return false;

    // Run the reader as soon as the handler returns, not at the next tick
    if ((reader != nullptr)
        && (reader->IRQgetPriority()
            > Thread::IRQgetCurrentThread()->IRQgetPriority()))
        Scheduler::IRQfindNextThread();

    return true;
}

bool osal_queue_empty(osal_queue_t queue)
{
    InterruptDisableLock dLock;

    return queue->count == 0;
}

void osal_task_delay(uint32_t msec)
{
    Thread::sleep(msec);
}

void __attribute__((noinline, used)) usb_irqImpl()
{
    tud_int_handler(0);
}

/*
 * The interrupt wakes TinyUSB's thread, so the handler has to save the
 * context of the thread it interrupted for the scheduler to switch. TinyUSB
 * enables it once its own state is set up.
 */
void __attribute__((naked)) USB_IRQHandler()
{
    saveContext();
    asm volatile("bl _Z11usb_irqImplv");
    restoreContext();
}
