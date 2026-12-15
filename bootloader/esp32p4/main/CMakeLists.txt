set(P4_BSP_DIR
    "${CMAKE_CURRENT_LIST_DIR}/../../../bsp/esp32p4"
)

option(P4_IPC_LP_OBSERVER "Sample native Linux CPU0 from the LP core" OFF)

idf_component_register(
    SRCS
        "loader.c"
        "${P4_BSP_DIR}/src/p4_trap.c"
        "${P4_BSP_DIR}/src/p4_trap_entry.S"
        "${P4_BSP_DIR}/src/p4_clic.c"
        "${P4_BSP_DIR}/src/p4_clic_vectors.S"
	"${P4_BSP_DIR}/src/p4_systimer.c"
        "${P4_BSP_DIR}/src/p4_pmp.c"
	"${P4_BSP_DIR}/src/p4_user.c"
        "${P4_BSP_DIR}/src/p4_user_entry.S"
	"${P4_BSP_DIR}/src/p4_flash.c"
	"${P4_BSP_DIR}/src/p4_image.c"
	"${P4_BSP_DIR}/src/p4_linux.c"
	"${P4_BSP_DIR}/src/p4_handoff.c"
	"${P4_BSP_DIR}/src/p4_handoff_entry.S"

    INCLUDE_DIRS
        "."
        "${P4_BSP_DIR}/include"

    REQUIRES
        esp_system
        esp_rom
        esp_psram
        hal
        soc
	spi_flash
	esp_hw_support
)

option(P4_LINUX_BOOT "Enable native Linux boot mode" OFF)

if(P4_LINUX_BOOT)
    target_compile_definitions(
        ${COMPONENT_LIB} PRIVATE P4_LINUX_BOOT=1
    )
else()
    target_compile_definitions(
        ${COMPONENT_LIB} PRIVATE P4_LINUX_BOOT=0
    )
endif()

option(P4_LINUX_ENTER
    "Transfer execution to native Linux kernel"
    OFF
)

if(P4_LINUX_ENTER AND NOT P4_LINUX_BOOT)
    message(FATAL_ERROR
        "P4_LINUX_ENTER requires P4_LINUX_BOOT"
    )
endif()

if(P4_LINUX_ENTER)
    target_compile_definitions(
        ${COMPONENT_LIB}
        PRIVATE P4_LINUX_ENTER=1
    )
else()
    target_compile_definitions(
        ${COMPONENT_LIB}
        PRIVATE P4_LINUX_ENTER=0
    )
endif()


option(P4_IPC_RETAINED_TRACE "Export the retained native IPC trace at boot" OFF)
if(P4_IPC_RETAINED_TRACE)
    if(NOT P4_LINUX_ENTER)
        message(FATAL_ERROR "P4_IPC_RETAINED_TRACE requires P4_LINUX_ENTER")
    endif()
    target_sources(${COMPONENT_LIB} PRIVATE
        "ipc_retained_trace.c"
        "${P4_BSP_DIR}/../../lib/p4fr/p4fr_core.c"
    )
    target_include_directories(${COMPONENT_LIB} PRIVATE "${P4_BSP_DIR}/../../include")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE P4_IPC_RETAINED_TRACE=1)
    target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=esp_clk_init")
endif()

option(P4_IPC_CPU_TRACE_RECOVERY "Export stopped Linux CPU TRACE after RWDT" OFF)
if(P4_IPC_CPU_TRACE_RECOVERY)
    if(NOT P4_IPC_RETAINED_TRACE)
        message(FATAL_ERROR "P4_IPC_CPU_TRACE_RECOVERY requires P4_IPC_RETAINED_TRACE")
    endif()
    target_compile_definitions(${COMPONENT_LIB} PRIVATE P4_IPC_CPU_TRACE_RECOVERY=1)
endif()

if(P4_IPC_LP_OBSERVER)
    if(NOT P4_IPC_RETAINED_TRACE OR P4_IPC_CPU_TRACE_RECOVERY)
        message(FATAL_ERROR "The LP observer requires the retained recorder and runs without CPU TRACE")
    endif()
    if(NOT CONFIG_ULP_COPROC_TYPE_LP_CORE OR NOT CONFIG_FREERTOS_UNICORE OR
       NOT CONFIG_ULP_COPROC_RESERVE_MEM EQUAL 4096)
        message(FATAL_ERROR "The LP observer requires a 4 KiB LP core reservation and CPU0-only boot")
    endif()
    target_sources(${COMPONENT_LIB} PRIVATE "ipc_lp_observer.c")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE P4_IPC_LP_OBSERVER=1)
    # Public includes are forwarded by ESP-IDF to its nested LP build.
    target_include_directories(${COMPONENT_LIB} PUBLIC "${P4_BSP_DIR}/../../include")
    target_link_libraries(${COMPONENT_LIB} PUBLIC
        idf::ulp idf::esp_adc idf::esp_driver_i2s idf::esp_driver_uart)
    target_link_libraries(${COMPONENT_LIB} PRIVATE idf::bootloader_support)
    ulp_embed_binary(ipc_lp_observer
        "lp/ipc_observer.c;${P4_BSP_DIR}/../../lib/p4fr/p4fr_core.c"
        "ipc_lp_observer.c")
endif()

# Atomic diagnostics are only available in diagnostic mode.
if(NOT P4_LINUX_BOOT)
    target_sources(
        ${COMPONENT_LIB} PRIVATE
        "${P4_BSP_DIR}/src/p4_atomic.c"
    )
endif()

# Independent LP RAM retention diagnostics.
option(P4_RETENTION_TEST
    "Enable LP RAM retention diagnostics"
    OFF
)

if(P4_RETENTION_TEST AND P4_LINUX_BOOT)
    message(FATAL_ERROR
        "P4_RETENTION_TEST conflicts with P4_LINUX_BOOT"
    )
endif()

if(P4_RETENTION_TEST)
    target_sources(
        ${COMPONENT_LIB} PRIVATE
        "${P4_BSP_DIR}/src/p4_retention.c"
    )

    target_compile_definitions(
        ${COMPONENT_LIB} PRIVATE
        P4_RETENTION_TEST=1
    )
else()
    target_compile_definitions(
        ${COMPONENT_LIB} PRIVATE
        P4_RETENTION_TEST=0
    )
endif()

# P4Linux Flight Recorder diagnostics.
option(P4_FLIGHT_RECORDER_TEST
    "Enable persistent Flight Recorder diagnostics"
    OFF
)

if(P4_FLIGHT_RECORDER_TEST AND
   (P4_RETENTION_TEST OR P4_LINUX_BOOT))
    message(FATAL_ERROR
        "P4_FLIGHT_RECORDER_TEST conflicts with retention or Linux boot"
    )
endif()

if(P4_FLIGHT_RECORDER_TEST)
    set(P4_ROOT_DIR
        "${CMAKE_CURRENT_LIST_DIR}/../../.."
    )

    target_sources(
        ${COMPONENT_LIB} PRIVATE
        "${P4_BSP_DIR}/src/p4_flight_recorder.c"
        "${P4_ROOT_DIR}/lib/p4fr/p4fr_core.c"
    )

    target_include_directories(
        ${COMPONENT_LIB} PRIVATE
        "${P4_ROOT_DIR}/include"
    )

    target_compile_definitions(
        ${COMPONENT_LIB} PRIVATE
        P4_FLIGHT_RECORDER_TEST=1
    )
else()
    target_compile_definitions(
        ${COMPONENT_LIB} PRIVATE
        P4_FLIGHT_RECORDER_TEST=0
    )
endif()

# Protected RISC-V CSR diagnostics.
option(P4_CSR_PROBE_TEST
    "Enable protected CSR diagnostics"
    OFF
)

if(P4_CSR_PROBE_TEST AND NOT P4_FLIGHT_RECORDER_TEST)
    message(FATAL_ERROR
        "P4_CSR_PROBE_TEST requires P4_FLIGHT_RECORDER_TEST"
    )
endif()

if(P4_CSR_PROBE_TEST)
    target_sources(
        ${COMPONENT_LIB} PRIVATE
        "${P4_BSP_DIR}/src/p4_csr_probe.c"
        "${P4_BSP_DIR}/src/p4_csr_probe_entry.S"
    )

    target_compile_definitions(
        ${COMPONENT_LIB} PRIVATE
        P4_CSR_PROBE_TEST=1
    )
else()
    target_compile_definitions(
        ${COMPONENT_LIB} PRIVATE
        P4_CSR_PROBE_TEST=0
    )
endif()

# Native RISC-V 64-bit cycle counter diagnostics.
option(P4_CYCLE_TEST
    "Enable native cycle counter hardware diagnostics"
    OFF
)

option(P4_FLASH_CLOCK_TEST
    "Check SYSTIMER progress under the SPI flash NOOS cache guard"
    OFF
)

if(P4_FLASH_CLOCK_TEST)
    if(P4_LINUX_BOOT OR P4_RETENTION_TEST OR P4_FLIGHT_RECORDER_TEST)
        message(FATAL_ERROR
            "P4_FLASH_CLOCK_TEST requires the autonomous BSP diagnostics"
        )
    endif()
    target_compile_definitions(${COMPONENT_LIB} PRIVATE P4_FLASH_CLOCK_TEST=1)
endif()

option(P4_FLASH_RWDT_TEST
    "Permit a manually armed RWDT reset under the flash NOOS cache guard"
    OFF
)

if(P4_FLASH_RWDT_TEST)
    if(NOT P4_FLASH_CLOCK_TEST)
        message(FATAL_ERROR "P4_FLASH_RWDT_TEST requires P4_FLASH_CLOCK_TEST")
    endif()
    target_compile_definitions(${COMPONENT_LIB} PRIVATE P4_FLASH_RWDT_TEST=1)
endif()

option(P4_FLASH_RWDT_BOOT_TRACE
    "Trace boot watchdog state across the SDK startup sequence"
    OFF
)

if(P4_FLASH_RWDT_BOOT_TRACE)
    if(NOT P4_FLASH_RWDT_TEST)
        message(FATAL_ERROR
            "P4_FLASH_RWDT_BOOT_TRACE requires P4_FLASH_RWDT_TEST"
        )
    endif()
    target_sources(${COMPONENT_LIB} PRIVATE "flash_rwdt_boot_trace.c")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE P4_FLASH_RWDT_BOOT_TRACE=1)
    target_link_libraries(${COMPONENT_LIB} INTERFACE
        "-Wl,--wrap=esp_psram_extram_test"
        "-Wl,--wrap=esp_clk_init"
        "-Wl,--wrap=rtc_clk_slow_src_set"
        "-Wl,--wrap=rtc_clk_cal"
        "-Wl,--wrap=esp_perip_clk_init"
    )
endif()

option(P4_FLASH_RWDT_APB_RECOVERY
    "Temporarily enable the Timer Group 0 APB clock during RWDT startup"
    OFF
)

if(P4_FLASH_RWDT_APB_RECOVERY)
    if(NOT P4_FLASH_RWDT_BOOT_TRACE)
        message(FATAL_ERROR
            "P4_FLASH_RWDT_APB_RECOVERY requires P4_FLASH_RWDT_BOOT_TRACE"
        )
    endif()
    target_compile_definitions(${COMPONENT_LIB} PRIVATE P4_FLASH_RWDT_APB_RECOVERY=1)
endif()

if(P4_CYCLE_TEST AND NOT P4_CSR_PROBE_TEST)
    message(FATAL_ERROR
        "P4_CYCLE_TEST requires P4_CSR_PROBE_TEST"
    )
endif()

if(P4_CYCLE_TEST)
    target_sources(
        ${COMPONENT_LIB} PRIVATE
        "${P4_BSP_DIR}/src/p4_cycle.c"
        "${P4_BSP_DIR}/src/p4_cycle_test.c"
    )

    target_compile_definitions(
        ${COMPONENT_LIB} PRIVATE
        P4_CYCLE_TEST=1
    )
else()
    target_compile_definitions(
        ${COMPONENT_LIB} PRIVATE
        P4_CYCLE_TEST=0
    )
endif()

option(P4_CPU_TRACE_TEST "Capture the autonomous CPU0 U-mode ECALL with TRACE" OFF)
if(P4_CPU_TRACE_TEST)
    if(P4_LINUX_BOOT OR P4_RETENTION_TEST OR P4_FLIGHT_RECORDER_TEST OR
       NOT CONFIG_ESP_SYSTEM_SINGLE_CORE_MODE)
        message(FATAL_ERROR "P4_CPU_TRACE_TEST requires the autonomous single-core U-mode profile")
    endif()
    target_sources(${COMPONENT_LIB} PRIVATE "${P4_BSP_DIR}/src/p4_cpu_trace.c")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE P4_CPU_TRACE_TEST=1)
endif()

option(P4_CPU_TRACE_RWDT_TEST "Reset after a stopped CPU0 TRACE capture" OFF)
if(P4_CPU_TRACE_RWDT_TEST)
    if(NOT P4_CPU_TRACE_TEST)
        message(FATAL_ERROR "P4_CPU_TRACE_RWDT_TEST requires P4_CPU_TRACE_TEST")
    endif()
    if(P4_FLASH_RWDT_BOOT_TRACE)
        message(FATAL_ERROR "TRACE recovery and RWDT boot tracing both wrap esp_clk_init")
    endif()
    target_compile_definitions(${COMPONENT_LIB} PRIVATE P4_CPU_TRACE_RWDT_TEST=1)
    target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=esp_clk_init")
endif()

option(P4_CPU_TRACE_ACTIVE_TEST "Keep CPU0 TRACE active across the diagnostic RWDT" OFF)
if(P4_CPU_TRACE_ACTIVE_TEST)
    if(NOT P4_CPU_TRACE_RWDT_TEST)
        message(FATAL_ERROR "P4_CPU_TRACE_ACTIVE_TEST requires P4_CPU_TRACE_RWDT_TEST")
    endif()
    target_compile_definitions(${COMPONENT_LIB} PRIVATE P4_CPU_TRACE_ACTIVE_TEST=1)
endif()

option(P4_CPU_TRACE_FILTER_TEST "Qualify the TRACE comparator window on CPU0" OFF)
if(P4_CPU_TRACE_FILTER_TEST)
    if(NOT P4_CPU_TRACE_TEST)
        message(FATAL_ERROR "P4_CPU_TRACE_FILTER_TEST requires P4_CPU_TRACE_TEST")
    endif()
    if(P4_CPU_TRACE_RWDT_TEST AND NOT P4_CPU_TRACE_ACTIVE_TEST)
        message(FATAL_ERROR "Filtered TRACE recovery requires P4_CPU_TRACE_ACTIVE_TEST")
    endif()
    target_compile_definitions(${COMPONENT_LIB} PRIVATE P4_CPU_TRACE_FILTER_TEST=1)
endif()

option(P4_CPU_TRACE_RESET_SIGNAL_TEST "Test TRACE hart reset handling with the filtered RWDT control" OFF)
if(P4_CPU_TRACE_RESET_SIGNAL_TEST)
    if(NOT P4_CPU_TRACE_FILTER_TEST OR NOT P4_CPU_TRACE_ACTIVE_TEST)
        message(FATAL_ERROR "P4_CPU_TRACE_RESET_SIGNAL_TEST requires filtered active TRACE recovery")
    endif()
    target_compile_definitions(${COMPONENT_LIB} PRIVATE P4_CPU_TRACE_RESET_SIGNAL_TEST=1)
endif()

option(P4_CPU_TRACE_LATE_MATCH_TEST "Close the filtered RWDT window at the park routine" OFF)
if(P4_CPU_TRACE_LATE_MATCH_TEST)
    if(NOT P4_CPU_TRACE_FILTER_TEST OR NOT P4_CPU_TRACE_ACTIVE_TEST OR P4_CPU_TRACE_RESET_SIGNAL_TEST)
        message(FATAL_ERROR "P4_CPU_TRACE_LATE_MATCH_TEST requires filtered active TRACE recovery with the reset signal disabled")
    endif()
    target_compile_definitions(${COMPONENT_LIB} PRIVATE P4_CPU_TRACE_LATE_MATCH_TEST=1)
endif()
