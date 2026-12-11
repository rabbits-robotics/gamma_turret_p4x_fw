idf_component_register(SRCS "main.cpp" "board_power.cpp" "bringup_test.cpp" "bringup_imu.cpp"
                            "audio_out.cpp" "beep.cpp" "sd_card.cpp" "sound_player.cpp" "wav_file.cpp"
                       INCLUDE_DIRS "."
                       REQUIRES esp_driver_gpio esp_driver_i2c esp_driver_i2s esp_driver_spi
                                esp_driver_usb_serial_jtag esp_hw_support esp_timer fatfs nvs_flash sdmmc
                                M5PM1 M5IOE1 esp_codec_dev)
