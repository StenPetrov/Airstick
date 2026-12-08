idf_component_register(SRCS "app_main.cpp" INCLUDE_DIRS "."
    REQUIRES board boot_recovery usb_hid input_state mapping esp_timer)
