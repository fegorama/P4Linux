#include "p4_user.h"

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

    case P4_USER_SYS_EXIT:

        if (user_ecall_count != 1)
            return false;

        if (frame->x[10] == 0 &&
            user_fault_count != 3)
            return false;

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

        frame->mepc =
            (uint32_t)(uintptr_t)
                p4_user_machine_resume;

        frame->x[2] = p4_user_machine_sp;

        frame->x[4] = p4_trap_kernel_tp;

        frame->x[10] = user_exit_status;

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

    user_active = true;

    int result = p4_user_enter(
        user_code_base,
        user_stack_top
    );

    if (user_active ||
        user_ecall_count != 2 ||
	user_fault_count != 3 ||
        user_result != 42 ||
        user_exit_status != 0 ||
        result != 0)
        return false;

    if (READ_CSR(mscratch) != 0)
        return false;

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

