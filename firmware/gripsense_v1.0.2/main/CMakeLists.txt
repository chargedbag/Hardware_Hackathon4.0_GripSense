idf_component_register(
    SRCS "main.c"
         "../firmware/platforms/esp32/sensors.c"
         "../firmware/platforms/esp32/sensor_hw.c"
         "../firmware/platforms/esp32/net.c"
         "../firmware/services/control.c"
         "../firmware/services/pick.c"
         "../firmware/services/console.c"
         "../firmware/platforms/esp32/board_port.c"
         "../firmware/platforms/esp32/motion_port.c"
         "../firmware/platforms/esp32/control_port.c"
         "../firmware/platforms/esp32/servo.c"
         "../firmware/platforms/esp32/inputs.c"
    INCLUDE_DIRS "." "../firmware/services" "../firmware/interfaces"
                 "../firmware/configs" "../firmware/bsp"
    PRIV_REQUIRES esp_driver_spi esp_adc esp_driver_ledc esp_driver_gptimer nvs_flash esp_driver_gpio esp_driver_usb_serial_jtag esp_timer esp_system freertos esp_http_server esp_wifi esp_netif esp_event json)
target_compile_options(${COMPONENT_LIB} PRIVATE
    -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wundef -Wformat=2)
