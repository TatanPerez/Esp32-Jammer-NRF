idf_component_register(SRCS "nrf24.c"
                       INCLUDE_DIRS "."
                       REQUIRES esp_driver_gpio esp_driver_spi freertos)