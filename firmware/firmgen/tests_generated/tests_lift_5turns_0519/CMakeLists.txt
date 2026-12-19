idf_component_register(
    SRCS "main.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES esp_driver_gpio esp_driver_spi esp_driver_i2c esp_driver_ledc esp_driver_usb_serial_jtag esp_adc esp_timer esp_system freertos)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra)
