idf_component_register(SRCS "board.cpp" INCLUDE_DIRS "include"
    REQUIRES crsf input_state esp_driver_uart esp_timer led_strip)
