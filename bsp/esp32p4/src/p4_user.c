#include "p4_user.h"
#include "p4_systimer.h"
#include "p4_clic.h"
#include "p4_mmio.h"

#ifdef P4_CPU_TRACE_TEST
#include "p4_cpu_trace.h"
#endif

#ifdef P4_CPU_TRACE_FILTER_TEST
extern const uint8_t p4_user_trace_match_start[];
extern const uint8_t p4_trap_trace_match_end[];
#endif

#include "esp_attr.h"
#include "esp_rom_sys.h"
#include "hal/cache_hal.h"

#define READ_CSR(csr)                     \
    ({                                    \
        uint32_t value;                   \
        __asm__ volatile ("csrr %0, " #csr \
                          : "=r"(value)); \
        value;                            \
    })

#define P4_USER_CACHE_LINE 64U

uint32_t p4_user_machine_sp;

extern uint32_t p4_trap_kernel_tp;

static volatile bool user_active;

static volatile uint32_t user_ecall_count;
static volatile uint32_t user_result;
static volatile uint32_t user_exit_status;

static uintptr_t user_code_base;
static uintptr_t user_stack_top;

static uintptr_t user_test_pc;
static uintptr_t user_exit_pc;

static uintptr_t user_data_base;

static uintptr_t user_load_fault_pc;
static uintptr_t user_load_resume_pc;

static uintptr_t user_store_fault_pc;
static uintptr_t user_store_resume_pc;

static uintptr_t user_exec_resume_pc;

static volatile uint32_t user_fault_count;

static volatile uint32_t user_irq_count;
static volatile uint32_t user_irq_mcause;
static volatile uint32_t user_irq_mepc;
static volatile uint32_t user_irq_mstatus;
static volatile uint32_t user_irq_level;

static volatile bool user_timer_armed;

static uintptr_t user_timer_pc;
static uintptr_t user_irq_wait_start_pc;
static uintptr_t user_irq_wait_end_pc;

static uint32_t user_previous_mil;

static bool IRAM_ATTR p4_user_cache_sync(
    uintptr_t address,
    size_t size)
{
    __asm__ volatile ("fence rw, rw" ::: "memory");

    if (!cache_hal_writeback_addr(
            (uint32_t)address, size))
        return false;

    __asm__ volatile ("fence rw, rw" ::: "memory");

    if (!cache_hal_invalidate_addr(
            (uint32_t)address, size))
        return false;

    __asm__ volatile ("fence rw, rw" ::: "memory");
    __asm__ volatile ("fence.i" ::: "memory");

    return true;
}

bool IRAM_ATTR p4_user_handle_fault(
    p4_trap_frame_t *frame)
{
    uint32_t cause =
        frame->mcause & P4_MCAUSE_REASON_MASK;

    if (!user_active)
        return false;

    if (frame->mcause & P4_MCAUSE_INTERRUPT)
        return false;

    if ((frame->mstatus & P4_USER_MPP_MASK) != 0)
        return false;

    if (user_ecall_count != 1)
        return false;

    if (frame->x[2] != user_stack_top)
        return false;

    if ((uintptr_t)frame !=
            p4_user_machine_sp - P4_TRAP_FRAME_SIZE)
        return false;

    if (READ_CSR(mscratch) != 0)
        return false;

    switch (cause) {

    case P4_EXC_LOAD_ACCESS:
if (frame->mtval != 0x48020000U)
            return false;

        if (user_fault_count != 0)
            return false;

        if (frame->mepc != user_load_fault_pc)
            return false;

        if (frame->x[5] != 0x48020000U)
            return false;

        esp_rom_printf(
            "[USER-08] Unauthorized read denied\n");

        esp_rom_printf(
            "  mcause: 0x%08x\n", frame->mcause);

        esp_rom_printf(
            "  mepc  : 0x%08x\n", frame->mepc);

        esp_rom_printf(
            "  mtval : 0x%08x\n", frame->mtval);

        frame->mepc = user_load_resume_pc;

        user_fault_count++;

        return true;

    case P4_EXC_STORE_ACCESS:
        if (frame->mtval != user_code_base)
            return false;

        if (user_fault_count != 1)
            return false;

        if (frame->mepc != user_store_fault_pc)
            return false;

        if (frame->x[5] != user_code_base)
            return false;

        esp_rom_printf(
            "[USER-09] Write to RX region denied\n");

        esp_rom_printf(
            "  mcause: 0x%08x\n", frame->mcause);

        esp_rom_printf(
            "  mepc  : 0x%08x\n", frame->mepc);

        esp_rom_printf(
            "  mtval : 0x%08x\n", frame->mtval);

        frame->mepc = user_store_resume_pc;

        user_fault_count++;

        return true;

    case P4_EXC_INSN_ACCESS:
        if (frame->mtval != user_data_base)
            return false;

        if (user_fault_count != 2)
            return false;

        if (frame->mepc != user_data_base)
            return false;

        esp_rom_printf(
            "[USER-10] Execution from RW region denied\n");

        esp_rom_printf(
            "  mcause: 0x%08x\n", frame->mcause);

        esp_rom_printf(
            "  mepc  : 0x%08x\n", frame->mepc);

        esp_rom_printf(
            "  mtval : 0x%08x\n", frame->mtval);

        frame->mepc = user_exec_resume_pc;

        user_fault_count++;

        return true;

    default:
        return false;
    }
}

bool IRAM_ATTR p4_user_handle_irq(
    p4_trap_frame_t *frame)
{
    if (!user_active || !user_timer_armed)
        return false;

    if (!(frame->mcause & P4_MCAUSE_INTERRUPT))
        return false;

    if ((frame->mcause & P4_MCAUSE_REASON_MASK) !=
        P4_SYSTIMER_TARGET0_IRQ)
        return false;

    /* Interrupted privilege must be U-mode */

    if ((frame->mstatus & P4_USER_MPP_MASK) != 0)
        return false;

    if (user_ecall_count != 2 ||
        user_fault_count != 3 ||
        user_irq_count != 0)
        return false;

    /* Validate interrupted instruction address */

    if (frame->mepc < user_irq_wait_start_pc ||
        frame->mepc >= user_irq_wait_end_pc)
        return false;

    /* Validate trusted stack switching */

    if (frame->x[2] != user_stack_top)
        return false;

    if ((uintptr_t)frame !=
        p4_user_machine_sp - P4_TRAP_FRAME_SIZE)
        return false;

    if (READ_CSR(mscratch) != 0)
        return false;

    /* Validate interrupted register context */

    if (frame->x[8]  != 0x11223344U ||
        frame->x[9]  != 0x55667788U ||
        frame->x[18] != 0x12345678U ||
        frame->x[19] != 0x87654321U ||
        frame->x[6]  != 0x13572468U ||
        frame->x[7]  != 0x24681357U ||
        frame->x[12] != 0xAABBCCDDU ||
        frame->x[13] != 0x55AA55AAU)
        return false;

    if (frame->x[16] != 0)
        return false;

    user_irq_mcause = frame->mcause;
    user_irq_mepc = frame->mepc;
    user_irq_mstatus = frame->mstatus;
    user_irq_level = p4_clic_get_level();

    if (user_irq_level !=
        P4_CLIC_ENCODE_LEVEL(
            P4_SYSTIMER_IRQ_PRIORITY))
        return false;

    user_irq_count++;
    user_timer_armed = false;

    /*
     * Notify user mode through a6.
     * Preserve every other register.
     */

    frame->x[16] = 1;

    /*
     * Do not modify MEPC.
     * MRET resumes the interrupted instruction.
     */

    return true;
}

bool IRAM_ATTR p4_user_handle_ecall(
    p4_trap_frame_t *frame)
{
    uint32_t syscall = frame->x[17];

    if (!user_active)
        return false;

    if ((frame->mstatus & P4_USER_MPP_MASK) != 0)
        return false;

    if ((frame->mcause & P4_MCAUSE_REASON_MASK)
            != P4_EXC_ECALL_U)
        return false;

    if (frame->x[2] != user_stack_top)
        return false;

    if ((uintptr_t)frame !=
            p4_user_machine_sp - P4_TRAP_FRAME_SIZE)
        return false;

    if (READ_CSR(mscratch) != 0)
        return false;

    switch (syscall) {

    case P4_USER_SYS_TEST:

        if (user_ecall_count != 0)
            return false;

        if (frame->mepc != user_test_pc)
            return false;

        if (frame->x[10] != 42)
            return false;

#ifdef P4_CPU_TRACE_ACTIVE_TEST
        p4_cpu_trace_park_active();
        return false;
#elif defined(P4_CPU_TRACE_TEST)
        p4_cpu_trace_stop_at_ecall();
#endif

        user_result = frame->x[10];
        user_ecall_count++;

        esp_rom_printf(
            "[USER-03] U-mode transition OK\n");

        esp_rom_printf(
            "[USER-04] Native PSRAM execution OK\n");

        esp_rom_printf(
            "[USER-05] ECALL from U-mode captured\n");

        esp_rom_printf(
            "  mcause : 0x%08x\n", frame->mcause);

        esp_rom_printf(
            "  mepc   : 0x%08x\n", frame->mepc);

        esp_rom_printf(
            "  mstatus: 0x%08x\n", frame->mstatus);

        esp_rom_printf(
            "  user sp: 0x%08x\n", frame->x[2]);

        esp_rom_printf(
            "  trap sp: 0x%08x\n",
            (uint32_t)(uintptr_t)frame);

        esp_rom_printf(
            "[USER-06] Arithmetic result: %u\n",
            user_result);

        /* Return 43 to user mode */

        frame->x[10] = 43;
        frame->mepc += 4;

        return true;

case P4_USER_SYS_ARM_TIMER:

    if (user_ecall_count != 1 ||
        user_fault_count != 3 ||
        user_irq_count != 0 ||
        user_timer_armed)
        return false;

    if (frame->mepc != user_timer_pc)
        return false;

    user_previous_mil = p4_clic_get_level();

    user_ecall_count++;

    frame->x[10] = 0;
    frame->mepc += 4;

    user_timer_armed = true;

    /* 10 ms at 16 MHz */

    if (p4_systimer_set_next_event(160000ULL) !=
        P4_SYSTIMER_EVENT_OK) {

        user_timer_armed = false;
        return false;
    }

    return true;

    case P4_USER_SYS_EXIT:

    /* DEBUG: Add more detailed logging for IPC issues */
    esp_rom_printf("[IPC-DEBUG] P4_USER_SYS_EXIT entered\n");
    esp_rom_printf("[IPC-DEBUG] user_ecall_count = %u\n", user_ecall_count);
    esp_rom_printf("[IPC-DEBUG] user_fault_count = %u\n", user_fault_count);
    esp_rom_printf("[IPC-DEBUG] user_irq_count = %u\n", user_irq_count);
    esp_rom_printf("[IPC-DEBUG] user_timer_armed = %s\n", user_timer_armed ? "true" : "false");
    esp_rom_printf("[IPC-DEBUG] frame->mepc = 0x%08x\n", frame->mepc);
    esp_rom_printf("[IPC-DEBUG] user_exit_pc = 0x%08x\n", user_exit_pc);
    esp_rom_printf("[IPC-DEBUG] user_exit_status = %u\n", user_exit_status);

    if (user_ecall_count != 1 &&
        user_ecall_count != 2)
        return false;

    if (frame->x[10] == 0 &&
        (user_ecall_count != 2 ||
         user_fault_count != 3 ||
         user_irq_count != 1 ||
         user_timer_armed))
        return false;

    p4_systimer_cancel_event();

    user_timer_armed = false;

    if (frame->mepc != user_exit_pc)
        return false;

    user_exit_status = frame->x[10];
    user_ecall_count++;

    user_active = false;

    /*
     * Prepare controlled return to M-mode.
     */

    frame->mstatus &= ~(
        P4_USER_MPP_MASK |
        P4_USER_MPIE |
        P4_USER_MIE |
        P4_USER_MPRV
    );

    frame->mstatus |= P4_USER_MPP_M;

    /* Update CLIC previous privilege */
    frame->mcause &= ~0x38000000U;
    frame->mcause |= 0x30000000U;

    /*
     * Fix: Ensure proper stack pointer handling
     * and preserve all necessary registers for IPC
     */
    frame->mepc =
        (uint32_t)(uintptr_t)
            p4_user_machine_resume;

    /*
     * Fix: Properly restore the stack pointer
     * to ensure correct context for subsequent operations
     */
    frame->x[2] = p4_user_machine_sp;

    /*
     * Fix: Ensure kernel thread pointer is properly restored
     */
    frame->x[4] = p4_trap_kernel_tp;

    /*
     * Fix: Preserve exit status in a0 register for proper return
     */
    frame->x[10] = user_exit_status;

    /* DEBUG: Log successful exit handling */
    esp_rom_printf("[IPC-DEBUG] P4_USER_SYS_EXIT completed successfully\n");
    esp_rom_printf("[IPC-DEBUG] Return to mepc = 0x%08x\n", frame->mepc);
    esp_rom_printf("[IPC-DEBUG] Final user_ecall_count = %u\n", user_ecall_count);

    return true;

    default:
        return false;
    }
}

bool IRAM_ATTR p4_user_test(
    uintptr_t code_base,
    uintptr_t data_base,
    size_t region_size)
{
    uintptr_t payload_start =
        (uintptr_t)p4_user_payload_start;

    uintptr_t payload_end =
        (uintptr_t)p4_user_payload_end;

    size_t payload_size =
        payload_end - payload_start;

    size_t sync_size =
        (payload_size + P4_USER_CACHE_LINE - 1U)
        & ~(P4_USER_CACHE_LINE - 1U);

    if (region_size < 4096U ||
        payload_size == 0 ||
        sync_size > region_size)
        return false;

    if ((READ_CSR(mstatus) & P4_USER_MIE) != 0)
        return false;

    if (READ_CSR(mscratch) != 0)
        return false;

/*
 * This experimental payload uses
 * fixed physical addresses.
 */

if (code_base != 0x48010000U ||
    data_base != 0x48000000U ||
    region_size != 0x10000U)
        return false;

    user_code_base = code_base;
    user_data_base = data_base;

    if (user_code_base != 0x48010000U ||
        user_data_base != 0x48000000U)
        return false;

    esp_rom_printf(
        "[USER] Code base: 0x%08x\n",
        (uint32_t)user_code_base);

    esp_rom_printf(
        "[USER] Data base: 0x%08x\n",
        (uint32_t)user_data_base);

    user_load_fault_pc =
        code_base +
        ((uintptr_t)p4_user_load_fault -
         payload_start);

    user_load_resume_pc =
        code_base +
        ((uintptr_t)p4_user_load_resume -
         payload_start);

    user_store_fault_pc =
        code_base +
        ((uintptr_t)p4_user_store_fault -
         payload_start);

    user_store_resume_pc =
        code_base +
        ((uintptr_t)p4_user_store_resume -
         payload_start);

    user_exec_resume_pc =
        code_base +
        ((uintptr_t)p4_user_exec_resume -
         payload_start);

    user_stack_top =
        (data_base + region_size) & ~(uintptr_t)15U;

    user_test_pc =
        code_base +
        ((uintptr_t)p4_user_ecall_test -
         payload_start);

    user_exit_pc =
        code_base +
        ((uintptr_t)p4_user_ecall_exit -
         payload_start);

    user_timer_pc =
        code_base +
        ((uintptr_t)p4_user_ecall_timer -
         payload_start);

    user_irq_wait_start_pc =
        code_base +
        ((uintptr_t)p4_user_irq_wait_start -
        payload_start);

    user_irq_wait_end_pc =
        code_base +
        ((uintptr_t)p4_user_irq_wait_end -
         payload_start);

    volatile uint8_t *destination =
        (volatile uint8_t *)code_base;

    for (size_t i = 0; i < sync_size; i++)
        destination[i] = 0;

    for (size_t i = 0; i < payload_size; i++)
        destination[i] = p4_user_payload_start[i];

    if (!p4_user_cache_sync(code_base, sync_size))
        return false;

    /*
     * Prepare a valid RET instruction in
     * the non-executable data region.
     */

    volatile uint32_t *data_instruction =
        (volatile uint32_t *)data_base;

    *data_instruction = 0x00008067U;

    if (!p4_user_cache_sync(
            data_base,
            P4_USER_CACHE_LINE))
        return false;

    esp_rom_printf(
        "\n[USER] Starting native U-mode test\n");

    esp_rom_printf(
        "[USER-01] Payload: %u bytes at 0x%08x\n",
        (unsigned int)payload_size,
        (uint32_t)user_code_base);

    esp_rom_printf(
        "[USER-02] User stack top: 0x%08x\n",
        (uint32_t)user_stack_top);

    esp_rom_printf(
        "[USER] Test ECALL PC: 0x%08x\n",
        (uint32_t)user_test_pc);

    esp_rom_printf(
        "[USER] Exit ECALL PC: 0x%08x\n",
        (uint32_t)user_exit_pc);

    user_ecall_count = 0;
    user_result = 0;
    user_exit_status = UINT32_MAX;
    user_fault_count = 0;
    user_irq_count = 0;
    user_irq_mcause = 0;
    user_irq_mepc = 0;
    user_irq_mstatus = 0;
    user_irq_level = 0;

    user_timer_armed = false;
    user_previous_mil = 0;

    user_active = true;

    /* DEBUG: Add logging before entering user mode */
    esp_rom_printf("[IPC-DEBUG] About to enter user mode\n");
    esp_rom_printf("[IPC-DEBUG] user_code_base = 0x%08x\n", (uint32_t)user_code_base);
    esp_rom_printf("[IPC-DEBUG] user_stack_top = 0x%08x\n", (uint32_t)user_stack_top);

#ifdef P4_CPU_TRACE_ACTIVE_TEST
    if (!p4_cpu_trace_arm_active())
        return false;
#endif

#ifdef P4_CPU_TRACE_FILTER_TEST
    const uintptr_t start_pc = user_code_base +
        ((uintptr_t)p4_user_trace_match_start - payload_start);
#ifdef P4_CPU_TRACE_LATE_MATCH_TEST
    const uintptr_t end_pc = (uintptr_t)p4_cpu_trace_park_active;
#else
    const uintptr_t end_pc = (uintptr_t)p4_trap_trace_match_end;
#endif

    if (!p4_cpu_trace_begin(start_pc, end_pc))
        return false;
#elif defined(P4_CPU_TRACE_TEST)
    if (!p4_cpu_trace_begin())
        return false;
#endif

    int result = p4_user_enter(
        user_code_base,
        user_stack_top
    );

#ifdef P4_CPU_TRACE_TEST
    if (!p4_cpu_trace_export())
        return false;
#endif

    /* DEBUG: Log result after returning from user mode */
    esp_rom_printf("[IPC-DEBUG] Returned from user mode, result = %d\n", result);
    esp_rom_printf("[IPC-DEBUG] Final user_ecall_count = %u\n", user_ecall_count);
    esp_rom_printf("[IPC-DEBUG] Final user_exit_status = %u\n", user_exit_status);

    if (user_active ||
       user_timer_armed ||
        user_ecall_count != 3 ||
        user_fault_count != 3 ||
        user_irq_count != 1 ||
        user_result != 42 ||
        user_exit_status != 0 ||
        result != 0)
        return false;

    if (READ_CSR(mscratch) != 0)
        return false;

    if (p4_clic_get_level() != user_previous_mil)
        return false;

    if (p4_clic_is_pending(P4_SYSTIMER_TARGET0_IRQ))
        return false;

    if (p4_mmio_read32(P4_SYSTIMER_INT_RAW) &
        P4_SYSTIMER_ALARM0)
        return false;

    esp_rom_printf(
    "[USER-11] Asynchronous U-mode IRQ captured\n");

esp_rom_printf(
    "  mcause : 0x%08x\n", user_irq_mcause);

esp_rom_printf(
    "  mepc   : 0x%08x\n", user_irq_mepc);

esp_rom_printf(
    "  mstatus: 0x%08x\n", user_irq_mstatus);

esp_rom_printf(
    "  IRQ    : %u\n", P4_SYSTIMER_TARGET0_IRQ);

esp_rom_printf(
    "  MIL    : 0x%02x\n", user_irq_level);

esp_rom_printf(
    "[USER-12] Integer register preservation OK\n");

esp_rom_printf(
    "[USER-12] Interrupt level restoration OK\n");

esp_rom_printf(
    "[USER-12] Timer acknowledgement OK\n");

esp_rom_printf(
    "[USER] Asynchronous interrupts: %u\n",
    user_irq_count);

    esp_rom_printf(
        "[USER] PMP faults handled: %u\n",
        user_fault_count);

    esp_rom_printf(
        "[PMP] ACCESS PROTECTION SUCCESS\n");

    esp_rom_printf(
        "[USER-07] Controlled return to M-mode OK\n");

    esp_rom_printf(
        "[USER] Total syscalls: %u\n",
        user_ecall_count);

    esp_rom_printf(
        "[USER] Exit status: %u\n",
        user_exit_status);

    esp_rom_printf(
        "[USER] SUCCESS\n");

    return true;
}
