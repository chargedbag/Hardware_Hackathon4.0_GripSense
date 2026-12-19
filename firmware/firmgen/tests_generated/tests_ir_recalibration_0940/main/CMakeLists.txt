idf_component_register(
    SRCS "main.c" "ir_adc.c" "ir_cal.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES esp_adc esp_driver_gpio esp_driver_usb_serial_jtag freertos nvs_flash)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra)
