cmake_minimum_required(VERSION 3.13)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(pico_sdk_import.cmake)

project(multi_test C CXX ASM)

pico_sdk_init()

# ------------------------------------------------------------
# Sequential six-sensor baseline
# ------------------------------------------------------------

add_executable(multi_test
    multi_test.c
)

pico_set_program_name(multi_test "multi_test")
pico_set_program_version(multi_test "0.1")

pico_enable_stdio_uart(multi_test 0)
pico_enable_stdio_usb(multi_test 1)

target_link_libraries(multi_test
    pico_stdlib
)

target_include_directories(multi_test PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}
)

pico_add_extra_outputs(multi_test)

# ------------------------------------------------------------
# Guide-compatible opposing-group bring-up test
# ------------------------------------------------------------

add_executable(schedule_fire
    schedule_fire.c
)

pico_set_program_name(schedule_fire "schedule_fire")
pico_set_program_version(schedule_fire "0.1")

pico_enable_stdio_uart(schedule_fire 0)
pico_enable_stdio_usb(schedule_fire 1)

target_link_libraries(schedule_fire
    pico_stdlib
)

target_include_directories(schedule_fire PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}
)

pico_add_extra_outputs(schedule_fire)
