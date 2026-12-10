#include <stdio.h>
#include <stddef.h>

#include "p4linux/p4fr_abi.h"

_Static_assert(
    offsetof(struct p4fr_event, commit) == 28,
    "Invalid commit offset"
);

_Static_assert(
    offsetof(struct p4fr_buffer, events) == 128,
    "Invalid event buffer offset"
);

int main(void)
{
    printf("P4Linux Flight Recorder ABI v%u\n",
           P4FR_VERSION);

    printf("Magic          : 0x%08x\n", P4FR_MAGIC);
    printf("Base           : 0x%08x\n", P4FR_BASE);
    printf("End            : 0x%08x\n",
           P4FR_BASE + P4FR_SIZE);

    printf("Header size    : %zu bytes\n",
           sizeof(struct p4fr_header));

    printf("Event size     : %zu bytes\n",
           sizeof(struct p4fr_event));

    printf("Buffer size    : %zu bytes\n",
           sizeof(struct p4fr_buffer));

    printf("Capacity       : %u events\n", P4FR_CAPACITY);

    printf("Commit offset  : %zu\n",
           offsetof(struct p4fr_event, commit));

    printf("Events offset  : %zu\n",
           offsetof(struct p4fr_buffer, events));

    puts("[FR-ABI01] PASS");

    return 0;
}
