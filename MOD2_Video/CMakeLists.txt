cmake_minimum_required(VERSION 3.13)
set(PICO_BOARD seeed_xiao_rp2350 CACHE STRING "MOD2 board")
include($ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake)
project(mod2_video C CXX ASM)
# SDK headers require C11 static_assert; shared engine remains C99.
set(CMAKE_C_STANDARD 11)
pico_sdk_init()
add_executable(mod2_video target/main.c engine/video.c engine/dsp.c engine/render.c)
target_include_directories(mod2_video PRIVATE engine)
target_compile_options(mod2_video PRIVATE -O2 -Wall -Wextra)
# Place common engine in RAM as line packing has a hard deadline.
pico_set_binary_type(mod2_video copy_to_ram)
pico_generate_pio_header(mod2_video ${CMAKE_CURRENT_LIST_DIR}/target/cvbs.pio)
target_link_libraries(mod2_video pico_stdlib pico_multicore hardware_pio
                      hardware_dma hardware_adc hardware_clocks hardware_irq hardware_sync)
pico_enable_stdio_usb(mod2_video 0)
pico_enable_stdio_uart(mod2_video 0)
pico_add_extra_outputs(mod2_video)
