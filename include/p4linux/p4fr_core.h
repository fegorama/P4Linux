/*
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * P4Linux Flight Recorder core interface.
 */

#ifndef P4FR_CORE_H
#define P4FR_CORE_H

#include "p4fr_abi.h"

#define P4FR_OK          0
#define P4FR_ERR_HEADER -1
#define P4FR_ERR_EVENT  -2
#define P4FR_ERR_SEQ    -3
#define P4FR_ERR_ARG    -4

struct p4fr_context {
    volatile struct p4fr_buffer *buffer;
    p4fr_u32 next_sequence;
};

p4fr_u32 p4fr_event_checksum(
    const struct p4fr_event *event);

int p4fr_header_valid(
    const volatile struct p4fr_buffer *buffer);

int p4fr_event_valid(
    const struct p4fr_event *event);

int p4fr_format(
    struct p4fr_context *ctx,
    volatile struct p4fr_buffer *buffer,
    p4fr_u32 generation,
    p4fr_u32 flags);

int p4fr_attach(
    struct p4fr_context *ctx,
    volatile struct p4fr_buffer *buffer);

int p4fr_record(
    struct p4fr_context *ctx,
    p4fr_u32 timestamp_lo,
    p4fr_u32 timestamp_hi,
    p4fr_u32 event_id,
    p4fr_u32 pc,
    p4fr_u32 arg0,
    p4fr_u32 arg1);

int p4fr_read(
    const volatile struct p4fr_buffer *buffer,
    p4fr_u32 slot,
    struct p4fr_event *event);

#endif
