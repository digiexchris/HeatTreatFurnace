idf_component_register(SRCS main.cpp PRIV_REQUIRES HeatTreatFurnace LittleFsStorage EspLogging SsrDriver CurrentSensor
        esp_rom esp_timer spi_flash)
# GNU, because ESP-IDF's esp_rom headers use typeof
target_compile_options(${COMPONENT_LIB} PRIVATE -std=gnu++17)
