cmake_minimum_required(VERSION 3.10)
project(orangerpcd C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

option(BUILD_MIPS "Build for MIPS:BE:32" OFF)
option(BUILD_ARM "Build for ARM:LE:32" OFF)
option(BUILD_X86_64 "Build for x86_64" ON)

if (BUILD_MIPS)
    set(SDK_BASE "/home/riley/toolchains/mips-15.05/staging_dir")
    set(TARGET_DIR "${SDK_BASE}/target-mips_34kc+dsp_uClibc-0.9.33.2")
    set(TOOLCHAIN_DIR "${SDK_BASE}/toolchain-mips_34kc+dsp_gcc-4.8-linaro_uClibc-0.9.33.2")
endif()

if (BUILD_ARM)
    set(SDK_BASE "/home/riley/toolchains/arm-15.05/staging_dir")
    set(TARGET_DIR "${SDK_BASE}/target-arm_cortex-a9_uClibc-0.9.33.2_eabi")
    set(TOOLCHAIN_DIR "${SDK_BASE}/toolchain-arm_cortex-a9_gcc-4.8-linaro_uClibc-0.9.33.2_eabi")
endif()

if (BUILD_X86_64)
    set(SDK_BASE "/home/riley/openwrt/staging_dir")
    set(TARGET_DIR "${SDK_BASE}/target-x86_64_musl")
    set(TOOLCHAIN_DIR "${SDK_BASE}/toolchain-x86_64_gcc-14.3.0_musl")
endif()

include_directories(
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
        "${TARGET_DIR}/include"
        "${TARGET_DIR}/usr/include"
        "${TOOLCHAIN_DIR}/include"
        "${TOOLCHAIN_DIR}/usr/include"
)

add_definitions(-DHAVE_LUA_H)
add_definitions(-DHAVE_UCI_H)

file(GLOB_RECURSE ALL_SOURCES
        "${CMAKE_CURRENT_SOURCE_DIR}/src/*.c"
	    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.h"
)

set(ORANGE_SOURCES ${ALL_SOURCES})
list(FILTER ORANGE_SOURCES EXCLUDE REGEX ".*main\\.c$")
list(FILTER ORANGE_SOURCES EXCLUDE REGEX ".*test\\.c$")

add_library(orange SHARED ${ORANGE_SOURCES})

set_target_properties(orange PROPERTIES
        OUTPUT_NAME "orange"
        PREFIX "lib"
        SOVERSION 1
)

target_link_libraries(orange PRIVATE
        blobmsg_json
        ubox
        ubus
        uci
        lua
        pthread
        dl
)

install(TARGETS orange DESTINATION lib)

if (BUILD_X86_64)
    add_executable(orangerpcd src/main.c)

    target_link_libraries(orangerpcd PRIVATE
            orange
            blobmsg_json
            ubox
            ubus
            uci
            lua
            pthread
            dl
            websockets
    )

    install(TARGETS orangerpcd DESTINATION bin)
endif()

