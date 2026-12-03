#define _GNU_SOURCE

#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <poll.h>
#include <termios.h>
#include <time.h>
#include <sys/stat.h>
#include <sys/mount.h>

#include "uart_test.h"

#define UART_DEVICE "/dev/ttyP0"
#define UART_TIMEOUT_MS 60000
#define UART_TX_SIZE 1024

static unsigned int uart_passed;
static unsigned int uart_failed;

static void uart_result(const char *name, int ok)
{
    if (ok)
        uart_passed++;
    else
        uart_failed++;

    dprintf(STDOUT_FILENO,
            "\r\n[P4UART] %s: %s\r\n",
            name, ok ? "PASS" : "FAIL");
}

static int64_t monotonic_ms(void)
{
    struct timespec ts;

    if (clock_gettime(CLOCK_MONOTONIC, &ts))
        return -1;

    return (int64_t)ts.tv_sec * 1000 +
           ts.tv_nsec / 1000000;
}

static int wait_fd(int fd, short events,
                   int64_t deadline)
{
    struct pollfd pfd = {
        .fd = fd,
        .events = events
    };

    for (;;) {
        int64_t now = monotonic_ms();

        if (now < 0 || now >= deadline)
            return -1;

        int rc = poll(&pfd, 1,
                      (int)(deadline - now));

        if (rc < 0 && errno == EINTR)
            continue;

        if (rc <= 0)
            return -1;

        if (pfd.revents &
            (POLLERR | POLLHUP | POLLNVAL))
            return -1;

        if (pfd.revents & events)
            return 0;
    }
}

static int write_all(int fd, const void *data,
                     size_t len)
{
    const unsigned char *p = data;
    int64_t now = monotonic_ms();

    if (now < 0)
        return -1;

    int64_t deadline = now + 5000;

    while (len) {
        if (wait_fd(fd, POLLOUT, deadline))
            return -1;

        ssize_t n = write(fd, p, len);

        if (n < 0 && (errno == EINTR ||
                      errno == EAGAIN))
            continue;

        if (n <= 0)
            return -1;

        p += n;
        len -= (size_t)n;
    }

    return 0;
}

static int read_line(int fd, char *buf,
                     size_t capacity)
{
    size_t pos = 0;
    int64_t now = monotonic_ms();

    if (now < 0)
        return -1;

    int64_t deadline = now + UART_TIMEOUT_MS;

    while (pos + 1 < capacity) {
        unsigned char ch;

        if (wait_fd(fd, POLLIN, deadline))
            return -1;

        ssize_t n = read(fd, &ch, 1);

        if (n < 0 && (errno == EINTR ||
                      errno == EAGAIN))
            continue;

        if (n <= 0)
            return -1;

        if (ch == '\r' || ch == '\n') {
            if (!pos)
                continue;

            buf[pos] = '\0';
            return (int)pos;
        }

        buf[pos++] = (char)ch;
    }

    buf[pos] = '\0';
    return -1;
}

static long uart_irq_count(void)
{
    FILE *fp = fopen("/proc/interrupts", "r");
    char line[256];
    long count = -1;

    if (!fp)
        return -1;

    while (fgets(line, sizeof(line), fp)) {
        if (strstr(line, "esp32p4-uart")) {
            char *p = strchr(line, ':');

            if (p)
                count = strtol(p + 1, NULL, 10);

            break;
        }
    }

    fclose(fp);
    return count;
}

void test_uart(void)
{
    struct stat st;
    struct termios original, raw, actual;
    char tx[UART_TX_SIZE];
    char rx[128];
    int fd = -1;
    int saved_termios = 0;
    long irq_before;
    long irq_after_tx;
    long irq_after_rx;

    uart_passed = 0;
    uart_failed = 0;

    dprintf(STDOUT_FILENO,
            "\r\n[P4UART] Native UART diagnostics\r\n");

    int rc = mount("devtmpfs", "/dev",
                   "devtmpfs", 0, NULL);

    uart_result("UART-01 Mount devtmpfs",
                rc == 0 || errno == EBUSY);

    rc = mount("proc", "/proc", "proc", 0, NULL);

    if (rc && errno != EBUSY)
        dprintf(STDOUT_FILENO,
                "[P4UART] procfs: %s\r\n",
                strerror(errno));

    int ok = stat(UART_DEVICE, &st) == 0 &&
             S_ISCHR(st.st_mode);

    uart_result("UART-02 Device exists", ok);

    if (!ok)
        goto finish;

    fd = open(UART_DEVICE,
              O_RDWR | O_NOCTTY | O_NONBLOCK);

    uart_result("UART-03 Open device", fd >= 0);

    if (fd < 0)
        goto finish;

    if (tcgetattr(fd, &original) == 0) {
        saved_termios = 1;
        raw = original;

        cfmakeraw(&raw);

        raw.c_cflag |= CLOCAL | CREAD;
        raw.c_cflag &= ~CRTSCTS;

        cfsetispeed(&raw, B115200);
        cfsetospeed(&raw, B115200);

        raw.c_cc[VMIN] = 1;
        raw.c_cc[VTIME] = 0;

        ok = tcsetattr(fd, TCSANOW, &raw) == 0 &&
             tcgetattr(fd, &actual) == 0 &&
             cfgetispeed(&actual) == B115200 &&
             cfgetospeed(&actual) == B115200 &&
             (actual.c_cflag & CSIZE) == CS8 &&
             !(actual.c_cflag & (PARENB | CSTOPB)) &&
             !(actual.c_lflag & (ICANON | ECHO));
    } else {
        ok = 0;
    }

    uart_result("UART-04 Raw termios 115200n8", ok);

    if (!ok)
        goto finish;

    static const char message[] =
        "\r\n[P4UART] TX SHORT MESSAGE\r\n";

    ok = write_all(fd, message,
                   sizeof(message) - 1) == 0;

    uart_result("UART-05 Short TX accepted", ok);

    irq_before = uart_irq_count();

    for (size_t i = 0; i < sizeof(tx); i++)
        tx[i] = 'A' + (i % 26);

    static const char begin[] =
        "\r\n[P4UART] TX-BEGIN 1024\r\n";

    static const char end[] =
        "\r\n[P4UART] TX-END\r\n";

    ok = write_all(fd, begin, sizeof(begin) - 1) == 0 &&
         write_all(fd, tx, sizeof(tx)) == 0 &&
         write_all(fd, end, sizeof(end) - 1) == 0;

    /* Allow the hardware FIFO and TX IRQs to drain. */
    usleep(300000);

    irq_after_tx = uart_irq_count();

    uart_result("UART-06 Bulk TX accepted", ok);

    dprintf(STDOUT_FILENO,
            "[P4UART] IRQ before TX=%ld after TX=%ld\r\n",
            irq_before, irq_after_tx);

    tcflush(fd, TCIFLUSH);

    static const char prompt[] =
        "\r\n[P4UART] Type P4LINUX-RX-OK and press ENTER\r\n"
        "[P4UART] Timeout: 60 seconds\r\n";

    write_all(fd, prompt, sizeof(prompt) - 1);

    int n = read_line(fd, rx, sizeof(rx));

    irq_after_rx = uart_irq_count();

    ok = n == 13 && strcmp(rx, "P4LINUX-RX-OK") == 0;

    uart_result("UART-07 RX poll/read", ok);

    if (n >= 0) {
        static const char prefix[] = "[P4UART] ECHO: ";

        int echo_ok =
            write_all(fd, prefix, sizeof(prefix) - 1) == 0 &&
            write_all(fd, rx, (size_t)n) == 0 &&
            write_all(fd, "\r\n", 2) == 0;

        uart_result("UART-08 Echo accepted",
                    ok && echo_ok);
    } else {
        uart_result("UART-08 Echo accepted", 0);
    }

    dprintf(STDOUT_FILENO,
            "[P4UART] IRQ counters: %ld -> %ld -> %ld\r\n",
            irq_before, irq_after_tx, irq_after_rx);

    uart_result("UART-09 TX/RX interrupts",
                irq_before >= 0 &&
                irq_after_tx > irq_before &&
                irq_after_rx > irq_after_tx);

    if (saved_termios) {
        tcsetattr(fd, TCSANOW, &original);
        saved_termios = 0;
    }

    rc = close(fd);
    fd = open(UART_DEVICE,
              O_RDWR | O_NOCTTY | O_NONBLOCK);

    uart_result("UART-10 Close and reopen",
                rc == 0 && fd >= 0);

finish:
    if (fd >= 0) {
        if (saved_termios)
            tcsetattr(fd, TCSANOW, &original);

        close(fd);
    }

    dprintf(STDOUT_FILENO,
            "\r\n[P4UART] Tests: %u passed, %u failed"
            ", %u not executed\r\n",
            uart_passed, uart_failed,
            10 - uart_passed - uart_failed);
}
