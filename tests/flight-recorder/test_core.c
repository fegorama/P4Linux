#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "p4linux/p4fr_core.h"

static struct p4fr_buffer buffer;
static struct p4fr_context ctx;

#define CHECK(condition) do {                       \
    if (!(condition)) {                             \
        fprintf(stderr, "FAIL line %d: %s\n",       \
                __LINE__, #condition);               \
        exit(EXIT_FAILURE);                         \
    }                                               \
} while (0)

static void record_event(p4fr_u32 n)
{
    CHECK(p4fr_record(
        &ctx, n, 0, P4FR_TEST,
        0x48000000U, n, ~n) == P4FR_OK);
}

int main(void)
{
    struct p4fr_event event;
    struct p4fr_context recovered;
    p4fr_u32 i;

    memset(&buffer, 0xa5, sizeof(buffer));

    CHECK(!p4fr_header_valid(&buffer));
    puts("[FR01] Invalid initial header: PASS");

    CHECK(p4fr_format(&ctx, &buffer, 1, 0) == P4FR_OK);
    CHECK(p4fr_header_valid(&buffer));
    CHECK(ctx.next_sequence == 1);
    puts("[FR02] Format: PASS");

    record_event(1);

    CHECK(p4fr_read(&buffer, 0, &event) == P4FR_OK);
    CHECK(event.sequence == 1);
    CHECK(event.arg0 == 1);
    CHECK(event.arg1 == ~1U);
    puts("[FR03] Single event: PASS");

    for (i = 2; i <= P4FR_CAPACITY; i++)
        record_event(i);

    for (i = 0; i < P4FR_CAPACITY; i++) {
        CHECK(p4fr_read(&buffer, i, &event) == P4FR_OK);
        CHECK(event.sequence == i + 1);
    }

    puts("[FR04] Sequential records: PASS");
    puts("[FR05] Full buffer: PASS");

    record_event(253);

    CHECK(p4fr_read(&buffer, 0, &event) == P4FR_OK);
    CHECK(event.sequence == 253);
    CHECK(ctx.next_sequence == 254);
    puts("[FR06] Circular overwrite: PASS");

    buffer.events[1].commit = 0;
    buffer.events[1].sequence = 254;

    CHECK(p4fr_read(&buffer, 1, &event) ==
          P4FR_ERR_EVENT);
    puts("[FR07] Interrupted write: PASS");

    CHECK(p4fr_attach(&recovered, &buffer) == P4FR_OK);
    CHECK(recovered.next_sequence == 254);
    puts("[FR08-SIM] Context reconstruction: PASS");

    ctx = recovered;
    record_event(254);

    CHECK(p4fr_read(&buffer, 1, &event) == P4FR_OK);
    CHECK(event.sequence == 254);
    puts("[FR09-SIM] Resume after interruption: PASS");

    buffer.events[1].arg0 ^= 1U;

    CHECK(p4fr_read(&buffer, 1, &event) ==
          P4FR_ERR_EVENT);
    puts("[FR10-SW] Payload corruption detection: PASS");

    buffer.header.magic = 0;

    CHECK(p4fr_attach(&recovered, &buffer) ==
          P4FR_ERR_HEADER);
    puts("[FR11-SW] Invalid header rejection: PASS");

    CHECK(p4fr_format(&ctx, &buffer, 2, 0) == P4FR_OK);

    for (i = 0; i < P4FR_CAPACITY; i++)
        CHECK(p4fr_read(&buffer, i, &event) ==
              P4FR_ERR_EVENT);

    puts("[FR12-SW] Generation reset: PASS");

    puts("\nP4FR CORE: ALL TESTS PASSED");

    return EXIT_SUCCESS;
}
