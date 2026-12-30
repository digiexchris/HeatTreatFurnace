idf_component_register(SRCS SsrDriver.cpp
        INCLUDE_DIRS .
        LDFRAGMENTS linker.lf
        REQUIRES HeatTreatFurnace CurrentSensor esp_driver_gpio esp_driver_gptimer)
target_compile_options(${COMPONENT_LIB} PRIVATE -std=c++17 -Wall -Wextra -Wshadow -Wconversion)
