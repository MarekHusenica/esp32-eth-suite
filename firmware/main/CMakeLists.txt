target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra)

idf_component_register(SRCS "main.c"
                       INCLUDE_DIRS ".")