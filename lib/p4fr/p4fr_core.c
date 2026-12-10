/*
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * P4Linux Flight Recorder portable core.
 */

#include "p4linux/p4fr_core.h"

static inline void p4fr_barrier(void)
{
#if defined(__riscv)
    __asm__ __volatile__(
        "fence iorw, iorw" ::: "memory");
#else
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
#endif
}

static p4fr_u32 crc32_word(
    p4fr_u32 crc,
    p4fr_u32 word)
{
    unsigned int byte;
    unsigned int bit;

    for (byte = 0; byte < 4; byte++) {
        crc ^= word & 0xffU;
        word >>= 8;

        for (bit = 0; bit < 8; bit++) {
            if (crc & 1U)
                crc = (crc >> 1) ^ 0xedb88320U;
            else
                crc >>= 1;
        }
    }

    return crc;
}

p4fr_u32 p4fr_event_checksum(
    const struct p4fr_event *event)
{
    p4fr_u32 crc = 0xffffffffU;

    crc = crc32_word(crc, event->sequence);
    crc = crc32_word(crc, event->timestamp_lo);
    crc = crc32_word(crc, event->timestamp_hi);
    crc = crc32_word(crc, event->event_id);
    crc = crc32_word(crc, event->pc);
    crc = crc32_word(crc, event->arg0);
    crc = crc32_word(crc, event->arg1);

    crc = (~crc) ^ P4FR_COMMIT_MAGIC;

    return crc ? crc : 1U;
}

int p4fr_header_valid(
    const volatile struct p4fr_buffer *buffer)
{
    if (!buffer)
        return 0;

    return
        buffer->header.magic == P4FR_MAGIC &&
        buffer->header.version == P4FR_VERSION &&
        buffer->header.total_size == P4FR_SIZE &&
        buffer->header.header_size == P4FR_HEADER_SIZE &&
        buffer->header.event_size == P4FR_EVENT_SIZE &&
        buffer->header.capacity == P4FR_CAPACITY &&
        buffer->header.generation != 0U;
}

int p4fr_event_valid(
    const struct p4fr_event *event)
{
    if (!event ||
        event->sequence == 0U ||
        event->commit == P4FR_INVALID)
        return 0;

    return event->commit ==
           p4fr_event_checksum(event);
}

int p4fr_format(
    struct p4fr_context *ctx,
    volatile struct p4fr_buffer *buffer,
    p4fr_u32 generation,
    p4fr_u32 flags)
{
    p4fr_u32 i;

    if (!ctx || !buffer || !generation)
        return P4FR_ERR_ARG;

    ctx->buffer = 0;
    ctx->next_sequence = 0;

    buffer->header.magic = 0;
    p4fr_barrier();

    for (i = 0; i < P4FR_CAPACITY; i++)
        buffer->events[i].commit = P4FR_INVALID;

    p4fr_barrier();

    buffer->header.version = P4FR_VERSION;
    buffer->header.total_size = P4FR_SIZE;
    buffer->header.header_size = P4FR_HEADER_SIZE;
    buffer->header.event_size = P4FR_EVENT_SIZE;
    buffer->header.capacity = P4FR_CAPACITY;
    buffer->header.generation = generation;
    buffer->header.flags = flags;

    for (i = 0; i < 24; i++)
        buffer->header.reserved[i] = 0;

    p4fr_barrier();

    buffer->header.magic = P4FR_MAGIC;

    p4fr_barrier();

    ctx->buffer = buffer;
    ctx->next_sequence = 1U;

    return P4FR_OK;
}

int p4fr_read(
    const volatile struct p4fr_buffer *buffer,
    p4fr_u32 slot,
    struct p4fr_event *event)
{
    const volatile struct p4fr_event *src;
    p4fr_u32 commit;

    if (!buffer || !event || slot >= P4FR_CAPACITY)
        return P4FR_ERR_ARG;

    if (!p4fr_header_valid(buffer))
        return P4FR_ERR_HEADER;

    src = &buffer->events[slot];

    commit = src->commit;

    if (commit == P4FR_INVALID)
        return P4FR_ERR_EVENT;

    p4fr_barrier();

    event->sequence = src->sequence;
    event->timestamp_lo = src->timestamp_lo;
    event->timestamp_hi = src->timestamp_hi;
    event->event_id = src->event_id;
    event->pc = src->pc;
    event->arg0 = src->arg0;
    event->arg1 = src->arg1;
    event->commit = commit;

    p4fr_barrier();

    if (src->commit != commit)
        return P4FR_ERR_EVENT;

    if (!p4fr_event_valid(event))
        return P4FR_ERR_EVENT;

    if ((event->sequence - 1U) %
        P4FR_CAPACITY != slot)
        return P4FR_ERR_EVENT;

    return P4FR_OK;
}

int p4fr_attach(
    struct p4fr_context *ctx,
    volatile struct p4fr_buffer *buffer)
{
    struct p4fr_event event;
    p4fr_u32 highest = 0;
    p4fr_u32 i;

    if (!ctx || !buffer)
        return P4FR_ERR_ARG;

    ctx->buffer = 0;
    ctx->next_sequence = 0;

    if (!p4fr_header_valid(buffer))
        return P4FR_ERR_HEADER;

    for (i = 0; i < P4FR_CAPACITY; i++) {
        if (p4fr_read(buffer, i, &event) == P4FR_OK &&
            event.sequence > highest)
            highest = event.sequence;
    }

    if (highest == 0xffffffffU)
        return P4FR_ERR_SEQ;

    ctx->buffer = buffer;
    ctx->next_sequence = highest + 1U;

    return P4FR_OK;
}

int p4fr_record(
    struct p4fr_context *ctx,
    p4fr_u32 timestamp_lo,
    p4fr_u32 timestamp_hi,
    p4fr_u32 event_id,
    p4fr_u32 pc,
    p4fr_u32 arg0,
    p4fr_u32 arg1)
{
    struct p4fr_event event;
    volatile struct p4fr_event *dst;
    p4fr_u32 slot;

    if (!ctx || !ctx->buffer)
        return P4FR_ERR_ARG;

    if (!ctx->next_sequence)
        return P4FR_ERR_SEQ;

    event.sequence = ctx->next_sequence;
    event.timestamp_lo = timestamp_lo;
    event.timestamp_hi = timestamp_hi;
    event.event_id = event_id;
    event.pc = pc;
    event.arg0 = arg0;
    event.arg1 = arg1;
    event.commit = p4fr_event_checksum(&event);

    slot = (event.sequence - 1U) % P4FR_CAPACITY;

    dst = &ctx->buffer->events[slot];

    dst->commit = P4FR_INVALID;

    p4fr_barrier();

    dst->sequence = event.sequence;
    dst->timestamp_lo = event.timestamp_lo;
    dst->timestamp_hi = event.timestamp_hi;
    dst->event_id = event.event_id;
    dst->pc = event.pc;
    dst->arg0 = event.arg0;
    dst->arg1 = event.arg1;

    p4fr_barrier();

    dst->commit = event.commit;

    p4fr_barrier();

    ctx->next_sequence++;

    return P4FR_OK;
}
