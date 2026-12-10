
#include "p4_trap.h"

#if P4_CSR_PROBE_TEST
#include "p4_csr_probe.h"
#endif
#include "p4_clic.h"
#include "p4_user.h"

#include "esp_attr.h"
#include "esp_rom_sys.h"

#define READ_CSR(csr)                         \
    ({                                        \
        uint32_t value;                       \
        __asm__ volatile ("csrr %0, " #csr    \
                          : "=r"(value));     \
        value;                                \
    })

extern int p4_test_ecall(void);
extern void p4_test_illegal(void);

extern const char p4_atomic_ecall_pc[];
extern const char p4_atomic_ecall_resume[];

extern const char p4_test_ecall_pc[];
extern const char p4_test_ecall_resume[];

extern const char p4_test_illegal_pc[];
extern const char p4_test_illegal_resume[];

static volatile uint32_t trap_count;
static volatile uint32_t ecall_count;
static volatile uint32_t illegal_count;

static volatile uint32_t last_mcause;
static volatile uint32_t last_mepc;
static volatile uint32_t last_mtval;
static volatile uint32_t last_mstatus;

/*
 * Trusted machine thread pointer.
 * Single-core implementation.
 */

uint32_t p4_trap_kernel_tp;

static IRAM_ATTR __attribute__((noreturn))
void p4_trap_fatal(void)
{
    __asm__ volatile ("csrci mstatus, 8" ::: "memory");

    esp_rom_printf("\n[TRAP] FATAL EXCEPTION\n");

    esp_rom_printf("  mcause  : 0x%08x\n", last_mcause);
    esp_rom_printf("  mepc    : 0x%08x\n", last_mepc);
    esp_rom_printf("  mtval   : 0x%08x\n", last_mtval);
    esp_rom_printf("  mstatus : 0x%08x\n", last_mstatus);

    for (;;) {
        __asm__ volatile ("wfi");
    }
}

void IRAM_ATTR p4_trap_init(void)
{
    uint32_t base;
    uint32_t mtvec;

    /* Disable machine-mode interrupts */
    __asm__ volatile (
        "csrci mstatus, 8"
        ::: "memory"
    );

    /* Initialize machine-mode stack convention */
    __asm__ volatile (
        "csrw mscratch, zero"
        ::: "memory"
    );

    /* Preserve the trusted machine thread pointer */
    __asm__ volatile (
        "mv %0, tp"
        : "=r"(p4_trap_kernel_tp)
        :
        : "memory"
    );

    esp_rom_printf(
        "[TRAP] Machine TP: 0x%08x\n",
        p4_trap_kernel_tp
    );

    if (READ_CSR(mscratch) != 0U) {
        esp_rom_printf("[TRAP] MSCRATCH initialization failed\n");
        p4_trap_fatal();
    }

    esp_rom_printf("[TRAP-08] MSCRATCH initialized\n");

    base = (uint32_t)(uintptr_t)p4_trap_entry;

    if ((base & 0x3fU) != 0) {
        esp_rom_printf("[TRAP-01] Invalid alignment\n");
        p4_trap_fatal();
    }

    esp_rom_printf("\n[TRAP] Initializing native handler\n");
    esp_rom_printf("[TRAP] Old MTVEC: 0x%08x\n",
                   READ_CSR(mtvec));

    mtvec = base | P4_MTVEC_CLIC_MODE;

    __asm__ volatile (
        "csrw mtvec, %0"
        :
        : "r"(mtvec)
        : "memory"
    );

    __asm__ volatile ("fence.i" ::: "memory");

    esp_rom_printf("[TRAP] New MTVEC: 0x%08x\n",
                   READ_CSR(mtvec));

    if (READ_CSR(mtvec) != mtvec) {
        esp_rom_printf("[TRAP-01] MTVEC verification failed\n");
        p4_trap_fatal();
    }

    esp_rom_printf("[TRAP-01] Native vector installed\n");
}

void IRAM_ATTR p4_trap_handler(p4_trap_frame_t *frame)
{
    uint32_t cause;

    last_mcause  = frame->mcause;
    last_mepc    = frame->mepc;
    last_mtval   = frame->mtval;
    last_mstatus = frame->mstatus;

if (frame->mcause & P4_MCAUSE_INTERRUPT) {

    if (!p4_clic_dispatch(frame->mcause))
        p4_trap_fatal();

    /*
     * Interrupt originated in U-mode.
     */

    if ((frame->mstatus & P4_USER_MPP_MASK) == 0) {

        if (!p4_user_handle_irq(frame))
            p4_trap_fatal();
    }

    return;
}

    trap_count++;
    
    cause = frame->mcause & P4_MCAUSE_REASON_MASK;

    switch (cause) {

    case P4_EXC_INSN_ACCESS:
    case P4_EXC_LOAD_ACCESS:
    case P4_EXC_STORE_ACCESS:

        if (!p4_user_handle_fault(frame))
            p4_trap_fatal();

        return;

    case P4_EXC_ECALL_U:

        if (!p4_user_handle_ecall(frame))
            p4_trap_fatal();

        return;

    case P4_EXC_ECALL_M:

        /*
         * ATOMIC14: controlled reservation test.
         * Do not print or perform explicit atomic operations.
         */

        if (frame->mepc ==
            (uint32_t)(uintptr_t)p4_atomic_ecall_pc) {

            if (frame->x[17] != 0x5035U)
                p4_trap_fatal();

            frame->mepc =
                (uint32_t)(uintptr_t)p4_atomic_ecall_resume;

            return;
        }


        if (frame->mepc !=
            (uint32_t)(uintptr_t)p4_test_ecall_pc) {
            p4_trap_fatal();
        }

        if (frame->x[5]  != 0x11223344 ||
            frame->x[6]  != 0x55667788 ||
            frame->x[7]  != 0x12345678 ||
            frame->x[10] != 0x13572468 ||
            frame->x[17] != 0x5034) {
            p4_trap_fatal();
        }

        ecall_count++;

        esp_rom_printf(
            "[TRAP] Interrupted SP=0x%08x frame=0x%08x\n",
            frame->x[2],
            (uint32_t)(uintptr_t)frame
        );


        frame->mepc =
            (uint32_t)(uintptr_t)p4_test_ecall_resume;

        return;

    case P4_EXC_ILLEGAL_INSN:

#if P4_CSR_PROBE_TEST
        if (p4_csr_probe_handle_trap(frame))
            return;
#endif

        if (frame->mepc !=
            (uint32_t)(uintptr_t)p4_test_illegal_pc) {
            p4_trap_fatal();
        }

        illegal_count++;

        frame->mepc =
            (uint32_t)(uintptr_t)p4_test_illegal_resume;

        return;

    default:
        p4_trap_fatal();
    }
}

void IRAM_ATTR p4_trap_test(void)
{
    int result;

    trap_count = 0;
    ecall_count = 0;
    illegal_count = 0;

    esp_rom_printf("\n[TRAP] Starting exception tests\n");

    /* ECALL and register preservation */
    result = p4_test_ecall();

    if (ecall_count != 1 || trap_count != 1) {
        esp_rom_printf("[TRAP-02] ECALL failed\n");
        p4_trap_fatal();
    }

    esp_rom_printf("[TRAP-02] ECALL captured\n");
    esp_rom_printf("  mcause  : 0x%08x\n", last_mcause);
    esp_rom_printf("  mepc    : 0x%08x\n", last_mepc);
    esp_rom_printf("  mtval   : 0x%08x\n", last_mtval);
    esp_rom_printf("  mstatus : 0x%08x\n", last_mstatus);

    if (result != 0) {
        esp_rom_printf("[TRAP-03] Register corruption\n");
        p4_trap_fatal();
    }

    esp_rom_printf("[TRAP-03] Register preservation OK\n");

    /* Illegal instruction */
    p4_test_illegal();

    if (illegal_count != 1 || trap_count != 2) {
        esp_rom_printf("[TRAP-04] Illegal instruction test failed\n");
        p4_trap_fatal();
    }

    esp_rom_printf("[TRAP-04] Illegal instruction captured\n");
    esp_rom_printf("  mcause  : 0x%08x\n", last_mcause);
    esp_rom_printf("  mepc    : 0x%08x\n", last_mepc);
    esp_rom_printf("  mtval   : 0x%08x\n", last_mtval);
    esp_rom_printf("  mstatus : 0x%08x\n", last_mstatus);

    esp_rom_printf("[TRAP-06] MRET recovery OK\n");
    esp_rom_printf("[TRAP-07] Execution resumed normally\n");
    if (READ_CSR(mscratch) != 0U) {
        esp_rom_printf("[TRAP-09] Invalid MSCRATCH state\n");
        p4_trap_fatal();
    }

    uint32_t current_tp;

    __asm__ volatile (
        "mv %0, tp"
        : "=r"(current_tp)
    );

    if (current_tp != p4_trap_kernel_tp) {
        esp_rom_printf("[TRAP-10] TP corruption\n");
        p4_trap_fatal();
    }

    esp_rom_printf("[TRAP-09] Machine stack convention OK\n");
    esp_rom_printf("[TRAP-10] Machine TP preservation OK\n");

    esp_rom_printf("[TRAP] Total exceptions: %u\n", trap_count);
    esp_rom_printf("[TRAP] SUCCESS\n");
}

