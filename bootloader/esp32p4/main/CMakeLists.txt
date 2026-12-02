set(P4_BSP_DIR
    "${CMAKE_CURRENT_LIST_DIR}/../../../bsp/esp32p4"
)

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

