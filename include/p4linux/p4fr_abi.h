/*
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * P4Linux Flight Recorder
 * Persistent binary ABI, version 1.
 */

#ifndef P4FR_ABI_H
#define P4FR_ABI_H

#ifdef __KERNEL__
#include <linux/types.h>
typedef u32 p4fr_u32;
#else
#include <stdint.h>
typedef uint32_t p4fr_u32;
#endif

#define P4FR_MAGIC          0x52463450U
#define P4FR_VERSION        1U

#define P4FR_BASE           0x50108080U
#define P4FR_SIZE           8192U
#define P4FR_ALIGNMENT      128U

#define P4FR_HEADER_SIZE    128U
#define P4FR_EVENT_SIZE     32U

#define P4FR_CAPACITY \
    ((P4FR_SIZE - P4FR_HEADER_SIZE) / P4FR_EVENT_SIZE)

#define P4FR_COMMIT_MAGIC   0xC04D17EDU
#define P4FR_INVALID        0U

/* Header flags */
#define P4FR_FLAG_MCYCLE    (1U << 0)
#define P4FR_FLAG_MCYCLE64  (1U << 1)

/* Event identifiers */
#define P4FR_BOOT           0x0001U
#define P4FR_INIT           0x0002U

#define P4FR_IRQ_ENTER      0x0101U
#define P4FR_IRQ_EXIT       0x0102U

#define P4FR_TIMER_ENTER    0x0201U
#define P4FR_TIMER_EXIT     0x0202U
#define P4FR_TIMER_FAILURE  0x0203U

#define P4FR_SCHED_SWITCH   0x0301U
#define P4FR_SCHED_IDLE     0x0302U

#define P4FR_TRAP_ENTER     0x0401U
#define P4FR_TRAP_EXIT      0x0402U

#define P4FR_WAIT_ENTER     0x0501U
#define P4FR_WAIT_EXIT      0x0502U

#define P4FR_TASK_EXIT      0x0601U

#define P4FR_TEST           0xFF01U

struct p4fr_header {
    p4fr_u32 magic;
    p4fr_u32 version;
    p4fr_u32 total_size;
    p4fr_u32 header_size;
    p4fr_u32 event_size;
    p4fr_u32 capacity;
    p4fr_u32 generation;
    p4fr_u32 flags;
    p4fr_u32 reserved[24];
};

struct p4fr_event {
    p4fr_u32 sequence;
    p4fr_u32 timestamp_lo;
    p4fr_u32 timestamp_hi;
    p4fr_u32 event_id;
    p4fr_u32 pc;
    p4fr_u32 arg0;
    p4fr_u32 arg1;
    p4fr_u32 commit;
};

struct p4fr_buffer {
    struct p4fr_header header;
    struct p4fr_event events[P4FR_CAPACITY];
};

_Static_assert(sizeof(p4fr_u32) == 4,
               "P4FR requires 32-bit words");

_Static_assert(sizeof(struct p4fr_header) == P4FR_HEADER_SIZE,
               "Invalid P4FR header size");

_Static_assert(sizeof(struct p4fr_event) == P4FR_EVENT_SIZE,
               "Invalid P4FR event size");

_Static_assert(sizeof(struct p4fr_buffer) == P4FR_SIZE,
               "Invalid P4FR buffer size");

_Static_assert(P4FR_CAPACITY == 252U,
               "Invalid P4FR capacity");

_Static_assert((P4FR_BASE % P4FR_ALIGNMENT) == 0,
               "Invalid P4FR alignment");

#endif
