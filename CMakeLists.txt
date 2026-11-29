cmake_minimum_required(VERSION 3.10)
project(orangerpcd C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

option(BUILD_MIPS32 "Build for MIPS:BE:32" ON)
option(BUILD_ARM32 "Build for ARM:LE:32" OFF)
option(BUILD_ARM64 "Build for ARMv8" OFF)
option(BUILD_X86_64 "Build for x86_64" OFF)
option(BUILD_STATIC "Static linking" OFF)

option(WITH_UBUS "Include ubus functionality in the lua api" OFF)

if (BUILD_MIPS32)
    set(SDK_BASE "/home/riley/toolchains/mips-15.05/staging_dir")
    set(TARGET_DIR "${SDK_BASE}/target-mips_34kc+dsp_uClibc-0.9.33.2")
    set(TOOLCHAIN_DIR "${SDK_BASE}/toolchain-mips_34kc+dsp_gcc-4.8-linaro_uClibc-0.9.33.2")
endif()

if (BUILD_ARM32)
    set(SDK_BASE "/home/riley/toolchains/arm-15.05/staging_dir")
    set(TARGET_DIR "${SDK_BASE}/target-arm_cortex-a9_uClibc-0.9.33.2_eabi")
    set(TOOLCHAIN_DIR "${SDK_BASE}/toolchain-arm_cortex-a9_gcc-4.8-linaro_uClibc-0.9.33.2_eabi")
endif()

if (BUILD_ARM64)
    set(SDK_BASE "/home/riley/openwrt-armv8/staging_dir")
    set(TARGET_DIR "${SDK_BASE}/target-mips_24kc_musl")
    set(TOOLCHAIN_DIR "${SDK_BASE}/toolchain-mips_24kc_gcc-14.3.0_musl")
endif()

if (BUILD_X86_64)
    set(SDK_BASE "/home/riley/openwrt/staging_dir")
    set(TARGET_DIR "${SDK_BASE}/target-x86_64_musl")
    set(TOOLCHAIN_DIR "${SDK_BASE}/toolchain-x86_64_gcc-14.3.0_musl")
endif()

if (BUILD_MIPS32 OR BUILD_ARM32)
    if (BUILD_STATIC)
        set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -static")
    endif()
    set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -fno-pic -fno-pie")
    if (BUILD_MIPS32)
        set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -minterlink-mips16")
    endif()
endif()

include_directories(
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${TARGET_DIR}/include"
        "${TARGET_DIR}/usr/include"
        "${TOOLCHAIN_DIR}/include"
        "${TOOLCHAIN_DIR}/usr/include"
)

if (BUILD_STATIC)
    add_definitions(-DORANGE_BUILD_STATIC)
endif()

add_definitions(-DHAVE_LUA_H)
add_definitions(-DHAVE_UCI_H)

if (WITH_UBUS)
    add_definitions(-DORANGE_WITH_UBUS)
endif()

file(GLOB_RECURSE ALL_SOURCES
        "${CMAKE_CURRENT_SOURCE_DIR}/src/*.c"
	    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.h"
)

set(ORANGE_SOURCES ${ALL_SOURCES})
list(FILTER ORANGE_SOURCES EXCLUDE REGEX ".*main\\.c$")
list(FILTER ORANGE_SOURCES EXCLUDE REGEX ".*test\\.c$")

if (NOT BUILD_STATIC)
    add_library(orange SHARED ${ORANGE_SOURCES})

    set_target_properties(orange PROPERTIES
            OUTPUT_NAME "orange"
            PREFIX "lib"
            SOVERSION 1
    )
else()
    add_library(orange STATIC ${ORANGE_SOURCES})

    set_target_properties(orange PROPERTIES
            OUTPUT_NAME "orange"
            PREFIX "lib"
    )
endif()

target_link_libraries(orange PRIVATE
        uci
        lua
        pthread
        m
        websockets
)

if (WITH_UBUS)
    target_link_libraries(orange PRIVATE
            blobmsg_json
            ubox
            ubus
    )
endif()

install(TARGETS orange DESTINATION lib)

add_executable(orangerpcd src/main.c)

if (NOT BUILD_STATIC)
    target_link_libraries(orangerpcd PRIVATE
            orange
            uci
            lua
            pthread
            m
            websockets
    )
else()
    target_link_libraries(orangerpcd PRIVATE
            -Wl,--start-group
            lua
            orange
            websockets
            uci
            ssl
            crypto
            z
            pthread
            m
            gcc
            gcc_eh
            -Wl,--end-group
    )
endif()

if (WITH_UBUS)
    target_link_libraries(orangerpcd PRIVATE
            blobmsg_json
            ubox
            ubus
    )
endif()

install(TARGETS orangerpcd DESTINATION bin)
