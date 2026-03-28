idf_component_register(
    SRCS "main.c" "hall_sensor.c" "simple_led.c"
    INCLUDE_DIRS "."
    REQUIRES LED WIFISTA BLINKER driver
)