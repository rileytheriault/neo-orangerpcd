cmake_minimum_required(VERSION 3.10)
project(orangerpcd VERSION 1.82 LANGUAGES C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

set(VERSION "${PROJECT_VERSION}")
set(SOCKET_PATH "/var/run/orangerpcd/orangerpcd.sock")

option(BUILD_TUI "Build with terminal UI library and 'orangeconf' executable" OFF)

option(WITH_LUA "Include lua plugin support" ON)
option(WITH_UCODE "Include ucode plugin support" ON)

option(WITH_UBUS "Include ubus functionality" ON)
option(WITH_IWINFO "Include iwinfo functionality" ON)

option(BUILD_MIPS32 "Build for MIPS:BE:32" OFF)
option(BUILD_ARM32 "Build for ARM:LE:32" OFF)

option(BUILD_STATIC "Static linking" OFF)

if (BUILD_MIPS32)
    if (BUILD_STATIC)
        set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -static")
        set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -fno-pic -fno-pie")
        if (BUILD_MIPS32)
            set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -minterlink-mips16")
        endif()
    endif()
endif()

include_directories(
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

if (BUILD_STATIC)
    add_definitions(-DORANGE_BUILD_STATIC)
endif()

add_definitions(-DHAVE_UCI_H)

if (WITH_LUA)
    add_definitions(-DHAVE_LUA_H)
    add_definitions(-DORANGE_WITH_LUA)
endif()
if (WITH_UCODE)
    add_definitions(-DORANGE_WITH_UCODE)
endif()
if (WITH_UBUS)
    add_definitions(-DORANGE_WITH_UBUS)
endif()
if (WITH_IWINFO)
    add_definitions(-DORANGE_WITH_IWINFO)
endif()

file(GLOB_RECURSE ALL_SOURCES
        "${CMAKE_CURRENT_SOURCE_DIR}/src/*.c"
	    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.h"
)

set(ORANGE_SOURCES ${ALL_SOURCES})
list(FILTER ORANGE_SOURCES EXCLUDE REGEX ".*main\\.c$")
list(FILTER ORANGE_SOURCES EXCLUDE REGEX ".*test\\.c$")
if (NOT WITH_LUA)
    list(FILTER ORANGE_SOURCES EXCLUDE REGEX ".*/lua/.*")
endif()
if (NOT WITH_UCODE)
    list(FILTER ORANGE_SOURCES EXCLUDE REGEX ".*/ucode/.*")
endif()
if (NOT BUILD_TUI)
    list(FILTER ORANGE_SOURCES EXCLUDE REGEX ".*/tui/.*")
endif()

if (NOT BUILD_STATIC)
    add_library(orange SHARED ${ORANGE_SOURCES})

    set_target_properties(orange PROPERTIES
            OUTPUT_NAME "orange"
            PREFIX "lib"
            VERSION ${PROJECT_VERSION}
            SOVERSION ${PROJECT_VERSION_MAJOR}
    )
else()
    add_library(orange STATIC ${ORANGE_SOURCES})

    set_target_properties(orange PROPERTIES
            OUTPUT_NAME "orange"
            PREFIX "lib"
            VERSION ${PROJECT_VERSION}
            SOVERSION ${PROJECT_VERSION_MAJOR}
    )
endif()

target_compile_definitions(orange PRIVATE ORANGE_VERSION="${VERSION}")

target_link_libraries(orange PRIVATE
        uci
        pthread
        m
        websockets
)

if (WITH_LUA)
    target_link_libraries(orange PRIVATE
            lua
    )
endif()

if (WITH_UCODE)
    target_link_libraries(orange PRIVATE
            ucode
    )
endif()

if (WITH_UBUS)
    target_link_libraries(orange PRIVATE
            blobmsg_json
            ubox
            ubus
    )
endif()

if (WITH_IWINFO)
    target_link_libraries(orange PRIVATE
            iwinfo
    )
endif()

install(TARGETS orange DESTINATION lib)

add_executable(orangerpcd src/main.c)

target_compile_definitions(orangerpcd PRIVATE ORANGE_VERSION="${VERSION}")
target_compile_definitions(orangerpcd PRIVATE ORANGE_SOCKET_PATH="${SOCKET_PATH}")

if (NOT BUILD_STATIC)
    target_link_libraries(orangerpcd PRIVATE
            orange
            uci
            pthread
            m
            websockets
    )
else()
    target_link_libraries(orangerpcd PRIVATE
            -Wl,--start-group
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

if (WITH_LUA)
    target_link_libraries(orangerpcd PRIVATE
            lua
    )
endif()

if (WITH_UCODE)
    target_link_libraries(orangerpcd PRIVATE
            ucode
    )
endif()

if (WITH_UBUS)
    target_link_libraries(orangerpcd PRIVATE
            blobmsg_json
            ubox
            ubus
    )
endif()

if (WITH_IWINFO)
    target_link_libraries(orangerpcd PRIVATE
            iwinfo
    )
endif()

install(TARGETS orangerpcd DESTINATION bin)

add_executable(orange-cli src/cli_main.c)
set_target_properties(orange-cli PROPERTIES
        OUTPUT_NAME "orange"
)
target_compile_definitions(orange-cli PRIVATE ORANGE_VERSION="${VERSION}")
target_compile_definitions(orange-cli PRIVATE ORANGE_SOCKET_PATH="${SOCKET_PATH}")
target_link_libraries(orange-cli PRIVATE
        orange
)

install(TARGETS orange-cli DESTINATION bin)

if (BUILD_TUI)
    add_executable(orange-tui src/tui_main.c)
    set_target_properties(orange-tui PROPERTIES
            OUTPUT_NAME "orangeconf"
    )
    target_compile_definitions(orange-tui PRIVATE ORANGE_VERSION="${VERSION}")
    target_link_libraries(orange-tui PRIVATE
            orange
    )

    install(TARGETS orange-tui DESTINATION bin)
endif()