idf_component_register(SRCS "main.cpp" "board_power.cpp" "bringup_test.cpp" "bringup_imu.cpp"
                       INCLUDE_DIRS "."
                       REQUIRES esp_driver_gpio esp_driver_i2c esp_driver_usb_serial_jtag esp_hw_support
                                esp_timer nvs_flash M5PM1 M5IOE1)
