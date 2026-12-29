idf_component_register(SRCS main.cpp
        PRIV_REQUIRES FurnaceBench console esp_driver_dac esp_driver_gpio esp_driver_gptimer esp_driver_spi esp_timer pthread)
target_compile_options(${COMPONENT_LIB} PRIVATE -std=c++17 -Wall -Wextra -Wshadow -Wconversion)
