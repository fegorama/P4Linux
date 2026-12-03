#define _GNU_SOURCE

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdarg.h>
#include <unistd.h>
#include <fcntl.h>
#include <string.h>
#include <signal.h>
#include <time.h>
#include <errno.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>

#include "uart_test.h"

static int kmsg_fd = -1;
static unsigned int passed;
static unsigned int failed;

static volatile sig_atomic_t signal_received;

static void log_msg(const char *fmt, ...)
{
    char buffer[512];
    va_list ap;
    int n;

    va_start(ap, fmt);
    n = vsnprintf(buffer, sizeof(buffer), fmt, ap);
    va_end(ap);

    if (n <= 0)
        return;

    if ((size_t)n >= sizeof(buffer))
        n = sizeof(buffer) - 1;

    if (kmsg_fd >= 0)
        (void)write(kmsg_fd, buffer, (size_t)n);
}

static void result(const char *name, int success)
{
    if (success)
        passed++;
    else
        failed++;

    log_msg("<6>[P4INIT] %s: %s\n",
            name, success ? "PASS" : "FAIL");
}

static void signal_handler(int signo)
{
    signal_received = signo;
}

static void test_memory(void)
{
    const size_t size = 256 * 1024;
    volatile uint8_t *p = malloc(size);
    int ok = p != NULL;

    if (p) {
        for (size_t i = 0; i < size; i++)
            p[i] = (uint8_t)(i ^ 0x5a);

        for (size_t i = 0; i < size; i++) {
            if (p[i] != (uint8_t)(i ^ 0x5a)) {
                ok = 0;
                break;
            }
        }

        free((void *)p);
    }

    result("USER-03 Dynamic memory", ok);
}

static void test_file(void)
{
    const char data[] = "P4Linux native userspace";
    char buffer[sizeof(data)] = {0};

    int fd = open("/p4init-test",
                  O_CREAT | O_TRUNC | O_RDWR,
                  0600);

    int ok = 0;

    if (fd >= 0) {
        ok = write(fd, data, sizeof(data)) ==
                 (ssize_t)sizeof(data) &&
             lseek(fd, 0, SEEK_SET) == 0 &&
             read(fd, buffer, sizeof(buffer)) ==
                 (ssize_t)sizeof(buffer) &&
             memcmp(data, buffer, sizeof(data)) == 0;

        close(fd);
        unlink("/p4init-test");
    }

    result("USER-04 File operations", ok);
}

static void test_process(void)
{
    int status = 0;
    pid_t pid;

    log_msg("<6>[P4INIT] Starting vfork test\n");

    pid = vfork();

    if (pid == 0)
        _exit(42);

    int ok = pid > 0 &&
             waitpid(pid, &status, 0) == pid &&
             WIFEXITED(status) &&
             WEXITSTATUS(status) == 42;

    result("USER-05 Process creation", ok);
}

static void test_signals(void)
{
    struct sigaction sa;

    memset(&sa, 0, sizeof(sa));

    sa.sa_handler = signal_handler;
    sigemptyset(&sa.sa_mask);

    signal_received = 0;

    log_msg("<6>[P4INIT] Installing signal handler\n");

    if (sigaction(SIGUSR1, &sa, NULL) != 0) {
        result("USER-06 Signal delivery", 0);
        result("USER-07 Signal return", 0);
        return;
    }

    log_msg("<6>[P4INIT] Sending SIGUSR1\n");

    int rc = kill(getpid(), SIGUSR1);

    result("USER-06 Signal delivery",
           rc == 0 && signal_received == SIGUSR1);

    result("USER-07 Signal return",
           rc == 0 && signal_received == SIGUSR1);
}

static void test_timer(void)
{
    struct timespec start, end;

    struct timespec delay = {
        .tv_sec = 1,
        .tv_nsec = 0
    };

    int rc1 = clock_gettime(CLOCK_MONOTONIC, &start);
    int rc2 = nanosleep(&delay, NULL);
    int rc3 = clock_gettime(CLOCK_MONOTONIC, &end);

    if (rc1 || rc2 || rc3) {
        result("USER-08 Timer and sleep", 0);
        return;
    }

    int64_t elapsed_ms =
        (int64_t)(end.tv_sec - start.tv_sec) * 1000 +
        (end.tv_nsec - start.tv_nsec) / 1000000;

    log_msg("<6>[P4INIT] Elapsed: %ld ms\n",
            (long)elapsed_ms);

    result("USER-08 Timer and sleep",
           elapsed_ms >= 990 &&
           elapsed_ms <= 1500);
}

int main(void)
{
    unsigned long heartbeat = 0;

    kmsg_fd = open("/dev/kmsg", O_WRONLY);

    if (kmsg_fd < 0) {
        if (mknod("/dev/kmsg", S_IFCHR | 0600,
                  (1U << 8) | 11U) == 0 ||
            errno == EEXIST) {
            kmsg_fd = open("/dev/kmsg", O_WRONLY);
        }
    }

    log_msg("<6>[P4INIT] Native userspace started\n");
    log_msg("<6>[P4INIT] PID=%d PPID=%d\n",
            (int)getpid(), (int)getppid());

    result("USER-01 PID 1", getpid() == 1);

    result("USER-02 System calls",
           getpid() > 0 && getuid() == 0);

    test_memory();
    test_file();
    test_process();
    test_signals();
    test_timer();

    log_msg("<6>[P4INIT] Tests: %u passed, %u failed\n",
            passed, failed);

    test_uart();

    for (;;) {
        sleep(5);

        log_msg("<6>[P4INIT] USER-09 Heartbeat %lu\n",
                ++heartbeat);
    }

    return 0;
}
