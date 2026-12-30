idf_component_register(SRCS ContactInputs.cpp
        INCLUDE_DIRS .
        REQUIRES HeatTreatFurnace esp_driver_gpio esp_timer)
target_compile_options(${COMPONENT_LIB} PRIVATE -std=c++17 -Wall -Wextra -Wshadow -Wconversion)
