/* SPDX-License-Identifier: GPL-2.0-only */
/* Print committed Flight Recorder v1 events from a little-endian LP RAM dump. */

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

#include "p4linux/p4fr_core.h"

static int compare_events(const void *left, const void *right)
{
    const struct p4fr_event *a = left;
    const struct p4fr_event *b = right;

    return (a->sequence > b->sequence) - (a->sequence < b->sequence);
}

int main(int argc, char **argv)
{
    struct p4fr_buffer buffer;
    struct p4fr_event events[P4FR_CAPACITY];
    unsigned int count = 0;
    unsigned int slot;
    FILE *input;
    int complete;

    if (argc != 2) {
        fprintf(stderr, "Usage: %s LP_RAM_DUMP\n", argv[0]);
        return EXIT_FAILURE;
    }
    input = fopen(argv[1], "rb");
    if (!input) {
        perror(argv[1]);
        return EXIT_FAILURE;
    }
    complete = fread(&buffer, 1, sizeof(buffer), input) == sizeof(buffer) &&
               fgetc(input) == EOF && !ferror(input);
    fclose(input);
    if (!complete || !p4fr_header_valid(&buffer)) {
        fprintf(stderr, "Expected a complete little-endian Flight Recorder v1 dump\n");
        return EXIT_FAILURE;
    }

    for (slot = 0; slot < P4FR_CAPACITY; slot++) {
        if (p4fr_read(&buffer, slot, &events[count]) == P4FR_OK)
            count++;
    }
    qsort(events, count, sizeof(events[0]), compare_events);

    printf("# generation=%" PRIu32 " flags=0x%08" PRIx32 " committed=%u/%u\n",
           buffer.header.generation, buffer.header.flags, count, P4FR_CAPACITY);
    puts("sequence,timestamp,event_id,pc,arg0,arg1");
    for (slot = 0; slot < count; slot++) {
        const struct p4fr_event *event = &events[slot];
        uint64_t timestamp = ((uint64_t)event->timestamp_hi << 32) |
                             event->timestamp_lo;

        printf("%" PRIu32 ",%" PRIu64 ",0x%04" PRIx32 ",0x%08" PRIx32
               ",0x%08" PRIx32 ",0x%08" PRIx32 "\n",
               event->sequence, timestamp, event->event_id,
               event->pc, event->arg0, event->arg1);
    }
    return EXIT_SUCCESS;
}
