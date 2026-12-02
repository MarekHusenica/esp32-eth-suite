idf_component_register(
    SRCS "eth_raw.c" "main.c"
    INCLUDE_DIRS "."
    REQUIRES esp_eth esp_event esp_timer
)

target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra)