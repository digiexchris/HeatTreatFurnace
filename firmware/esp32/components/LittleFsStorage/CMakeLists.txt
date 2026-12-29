idf_component_register(SRCS LittleFsFileStore.cpp
        INCLUDE_DIRS .
        REQUIRES HeatTreatFurnace
        PRIV_REQUIRES littlefs esp_partition vfs)
target_compile_options(${COMPONENT_LIB} PRIVATE -std=c++17 -Wall -Wextra -Wshadow -Wconversion)
