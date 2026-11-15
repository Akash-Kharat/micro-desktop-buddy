idf_component_register(
    SRCS "micro_diagnostics.c"
    INCLUDE_DIRS "include"
    REQUIRES micro_board micro_hal micro_power
)
