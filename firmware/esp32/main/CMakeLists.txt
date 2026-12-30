idf_component_register(SRCS main.cpp
        PRIV_REQUIRES HeatTreatFurnace SpiDevice SsrDriver CurrentSensor ContactInputs LittleFsStorage EspLogging esp_driver_gpio)
target_compile_options(${COMPONENT_LIB} PRIVATE -std=c++17 -Wall -Wextra -Wshadow -Wconversion)
