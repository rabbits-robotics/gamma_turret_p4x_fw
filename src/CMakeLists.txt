idf_component_register(SRCS "main.cpp" "board_power.cpp" "bringup_attitude.cpp" "bringup_test.cpp" "bringup_imu.cpp" "display.cpp"
                            "demo_home.cpp" "home_imu.cpp" "imu_task.cpp" "robot_raster.cpp" "robot_view.cpp" "settings.cpp" "settings_nvs.cpp" "touch.cpp"
                            "ui.cpp" "ui_dialog.cpp" "ui_flow.cpp" "ui_home.cpp" "ui_instrument.cpp" "ui_maint.cpp" "ui_model.cpp" "ui_port.cpp" "ui_theme.cpp"
                       INCLUDE_DIRS "."
                       EMBED_FILES "../assets/logo_480x480.rgb565" "../assets/logo_58x58.argb8888"
                       REQUIRES esp_driver_gpio esp_driver_i2c esp_driver_i2s esp_driver_spi
                                esp_app_format esp_driver_usb_serial_jtag esp_hw_support esp_timer fatfs nvs_flash sdmmc
                                M5PM1 M5IOE1 rabcl rabcl_esp32 esp_lcd esp_lcd_st7102
                                esp_lcd_touch esp_lcd_touch_cst3xx esp_lvgl_port lvgl)
