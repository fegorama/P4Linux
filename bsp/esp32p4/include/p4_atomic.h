#ifndef P4_ATOMIC_H
#define P4_ATOMIC_H

#include <stdint.h>
#include <stdbool.h>

#define P4_ATOMIC_ITERATIONS 100000U
#define P4_ATOMIC_MAX_RETRIES 1024U
#define P4_ATOMIC_ALIGNMENT 128U

bool p4_atomic_test(void);
bool p4_atomic_irq_test(void);
bool p4_atomic_periodic_test(void);

#endif
