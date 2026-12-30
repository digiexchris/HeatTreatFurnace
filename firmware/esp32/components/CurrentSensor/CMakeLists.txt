idf_component_register(SRCS CurrentSensor.cpp
        INCLUDE_DIRS .
        LDFRAGMENTS linker.lf
        REQUIRES HeatTreatFurnace esp_adc esp_driver_gpio
        PRIV_REQUIRES esp_timer)
target_compile_options(${COMPONENT_LIB} PRIVATE -std=c++17 -Wall -Wextra -Wshadow -Wconversion)
