idf_component_register(
    SRCS 
        "main.cpp"
        "drivers/led_strip_driver.cpp"
        "drivers/ina219.cpp"
    INCLUDE_DIRS "."
    REQUIRES driver espressif__led_strip
)
