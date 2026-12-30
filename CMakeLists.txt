cmake_minimum_required(VERSION 3.28)

include(${CMAKE_CURRENT_LIST_DIR}/tools/rp6502.cmake)

project(RPGalaxy C CXX ASM)

# Define the option (Default is ON/Native) 
option(USE_NATIVE_OPL2 "Use the RIA native OPL2 support" ON)

if(USE_NATIVE_OPL2)
    add_definitions(-DUSE_NATIVE_OPL2)
    message(STATUS "Targeting: Native RIA OPL2")
else()
    message(STATUS "Targeting: FPGA TinyFPGA Sound Card")
endif()


add_executable(RPGalaxy)
rp6502_asset(RPGalaxy 0x1F500 images/reticle.bin)
rp6502_asset(RPGalaxy 0x1E500 images/enemy.bin)
rp6502_asset(RPGalaxy 0x1ED00 images/worker.bin)
rp6502_asset(RPGalaxy help src/main.hlp)
rp6502_asset(RPGalaxy SPOOKY.BIN    music/SPOOKY.BIN)

rp6502_executable(RPGalaxy
    DATA file
    RESET file
)

rp6502_web(RPGalaxy)

# For size, at link time too: with LTO that is where the code is generated.
target_compile_options(RPGalaxy PRIVATE $<$<COMPILE_LANGUAGE:C>:-Os>)
target_link_options(RPGalaxy PRIVATE -Os)

# The zero page that src/points.S takes, which the compiler can't see
target_link_options(RPGalaxy PRIVATE -mreserve-zp=23)



target_sources(RPGalaxy PRIVATE
    src/main.c
    src/opl.c
    src/instruments.c
    src/galaxy.c
    src/points.S
    src/sprites.c
    src/input.c
    src/physics.c
)

target_link_libraries(RPGalaxy PRIVATE m)
