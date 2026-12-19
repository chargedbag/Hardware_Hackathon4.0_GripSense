idf_component_register(
    SRCS "main.c" "qmc6309.c" "pad_cal.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES esp_driver_gpio esp_driver_usb_serial_jtag esp_timer esp_system esp_rom freertos nvs_flash)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra)
