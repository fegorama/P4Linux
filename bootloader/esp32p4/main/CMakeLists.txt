idf_component_register(
    SRCS "loader.c"
    INCLUDE_DIRS "."
    REQUIRES
        esp_system
        esp_rom
        esp_psram
        hal
        soc
)

