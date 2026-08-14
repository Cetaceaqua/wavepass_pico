cmake_minimum_required(VERSION 3.13)

include(pico_sdk_import.cmake)

project(wavepass_pico C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

pico_sdk_init()

add_executable(wavepass_pico
    src/main.c
    src/acio.c
    src/iccx.c
    src/cipher.c
    src/cardio.c
    src/cli.c
    src/commands.c
    src/save.c
    src/debug.c
    src/settings.c
    src/bridge.c
    src/light.c
    src/usb_descriptors.c
)

target_include_directories(wavepass_pico PRIVATE src)
target_compile_options(wavepass_pico PRIVATE -Wall -Wextra -Werror)

pico_generate_pio_header(wavepass_pico ${CMAKE_CURRENT_LIST_DIR}/src/ws2812.pio)

target_link_libraries(wavepass_pico PRIVATE
    pico_stdlib
    pico_multicore
    hardware_uart
    hardware_pio
    hardware_dma
    hardware_flash
    tinyusb_device
    tinyusb_board
)

pico_enable_stdio_usb(wavepass_pico 0)
pico_enable_stdio_uart(wavepass_pico 0)
pico_add_extra_outputs(wavepass_pico)
