idf_component_register(
    SRCS 
        "main.cpp"
        "drivers/led_strip_driver.cpp"
        "drivers/ina219.cpp"
        "network/wifi.cpp"
        "network/udp_receiver.cpp"
    INCLUDE_DIRS "."
    REQUIRES 
        driver
        esp_wifi
        esp_netif
        esp_event
        nvs_flash
        lwip
        espressif__led_strip
        espressif__mdns
)
