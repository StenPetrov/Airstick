idf_component_register(SRCS "usb_hid.cpp" INCLUDE_DIRS "include"
    REQUIRES hid_config mapping board esp_timer esp_tinyusb esp_hw_support)
