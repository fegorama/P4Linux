idf_component_register(SRCS "observer.c"
                       PRIV_INCLUDE_DIRS "../../../../include"
                       REQUIRES ulp esp_adc esp_driver_i2s esp_driver_uart
                       PRIV_REQUIRES esp_hw_support hal soc)

# The SDK forwards public component includes to its separate LP core build.
ulp_embed_binary(lp_observer "lp/observer.c" "observer.c")
