/* Exercise a full nonblocking pipe without a second process. */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static unsigned char input[65536];
static unsigned char output[4096];

int main(void)
{
    size_t transferred = 0;
    int ends[2];
    int capacity;
    ssize_t count;

    setvbuf(stdout, NULL, _IONBF, 0);
    if (pipe2(ends, O_NONBLOCK) < 0) {
        perror("pipe2");
        return 1;
    }
    capacity = fcntl(ends[1], F_GETPIPE_SZ);
    if (capacity <= 0 || (size_t)capacity > sizeof(input)) {
        fprintf(stderr, "Unexpected capacity: %d\n", capacity);
        return 1;
    }
    printf("CAPACITY %d\n", capacity);
    memset(input, 0x5a, sizeof(input));
    printf("WRITE_BEGIN %d\n", capacity);
    count = write(ends[1], input, capacity);
    printf("WRITE_END %zd\n", count);
    if (count != capacity)
        return 2;
    count = write(ends[1], input, 1);
    if (count != -1 || errno != EAGAIN)
        return 3;
    close(ends[1]);

    while (transferred < (size_t)capacity) {
        count = read(ends[0], output, sizeof(output));
        if (count <= 0 || memcmp(output, input, count))
            return 4;
        transferred += count;
    }
    if (read(ends[0], output, 1) != 0)
        return 5;
    close(ends[0]);
    printf("READ_END %zu\n", transferred);
    return 0;
}
