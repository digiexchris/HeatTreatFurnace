idf_component_register(SRCS EspLogBackend.cpp
        INCLUDE_DIRS .
        REQUIRES HeatTreatFurnace
        PRIV_REQUIRES log)
target_compile_options(${COMPONENT_LIB} PRIVATE -std=c++17)
