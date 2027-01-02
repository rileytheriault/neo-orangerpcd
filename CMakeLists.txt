cmake_minimum_required(VERSION 3.10)
project(orangerpcd VERSION 2.0.1 LANGUAGES C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

set(VERSION "${PROJECT_VERSION}")
set(SOCKET_PATH "/var/run/orangerpcd/orangerpcd.sock")

option(WITH_LUA "Build Lua plugin support" OFF)
option(WITH_UCODE "Build ucode plugin support" ON)
option(WITH_USOCK "Build UNIX socket server" ON)
option(WITH_TUI "Build terminal UI library and 'orangeconf' executable" ON)

option(WITH_UBUS "Build with ubus support" ON)
option(WITH_IWINFO "Build with iwinfo support" ON)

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

add_definitions(-DHAVE_UCI_H)
if (BUILD_STATIC)
    add_definitions(-DORANGE_BUILD_STATIC)
endif()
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
if (WITH_USOCK)
    add_definitions(-DORANGE_WITH_USOCK)
endif()

file(GLOB_RECURSE BLOBPACK_SOURCES
        "${CMAKE_CURRENT_SOURCE_DIR}/src/blobpack/*.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/blobpack/*.h"
        "${CMAKE_CURRENT_SOURCE_DIR}/include/blobpack/*.h"
)
if (NOT BUILD_STATIC)
    add_library(orange-blobpack SHARED ${BLOBPACK_SOURCES})
else()
    add_library(orange-blobpack STATIC ${BLOBPACK_SOURCES})
endif()
set_target_properties(orange-blobpack PROPERTIES
        OUTPUT_NAME "orange-blobpack"
        PREFIX "lib"
        VERSION ${PROJECT_VERSION}
        SOVERSION ${PROJECT_VERSION_MAJOR}
)
install(TARGETS orange-blobpack DESTINATION lib)

file(GLOB_RECURSE CRYPTO_SOURCES
        "${CMAKE_CURRENT_SOURCE_DIR}/src/crypto/*.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/crypto/*.h"
        "${CMAKE_CURRENT_SOURCE_DIR}/include/crypto/*.h"
)
if (NOT BUILD_STATIC)
    add_library(orange-crypto SHARED ${CRYPTO_SOURCES})
else()
    add_library(orange-crypto STATIC ${CRYPTO_SOURCES})
endif()
set_target_properties(orange-crypto PROPERTIES
        OUTPUT_NAME "orange-crypto"
        PREFIX "lib"
        VERSION ${PROJECT_VERSION}
        SOVERSION ${PROJECT_VERSION_MAJOR}
)
install(TARGETS orange-crypto DESTINATION lib)

file(GLOB_RECURSE LIB_SOURCES
        "${CMAKE_CURRENT_SOURCE_DIR}/src/lib/*.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/lib/*.h"
        "${CMAKE_CURRENT_SOURCE_DIR}/include/lib/*.h"
)
if (NOT BUILD_STATIC)
    add_library(orange-lib SHARED ${LIB_SOURCES})
else()
    add_library(orange-lib STATIC ${LIB_SOURCES})
endif()
set_target_properties(orange-lib PROPERTIES
        OUTPUT_NAME "orange-lib"
        PREFIX "lib"
        VERSION ${PROJECT_VERSION}
        SOVERSION ${PROJECT_VERSION_MAJOR}
)
target_compile_definitions(orange-lib PRIVATE ORANGE_VERSION="${VERSION}")
install(TARGETS orange-lib DESTINATION lib)

if (WITH_UCODE)
    file(GLOB_RECURSE UCODE_SOURCES
            "${CMAKE_CURRENT_SOURCE_DIR}/src/ucode/*.c"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/ucode/*.h"
            "${CMAKE_CURRENT_SOURCE_DIR}/include/ucode/*.h"
    )
    if (NOT BUILD_STATIC)
        add_library(orange-ucode SHARED ${UCODE_SOURCES})
    else()
        add_library(orange-ucode STATIC ${UCODE_SOURCES})
    endif()
    set_target_properties(orange-ucode PROPERTIES
            OUTPUT_NAME "orange-ucode"
            PREFIX "lib"
            VERSION ${PROJECT_VERSION}
            SOVERSION ${PROJECT_VERSION_MAJOR}
    )
    target_compile_definitions(orange-ucode PRIVATE ORANGE_VERSION="${VERSION}")
    target_link_libraries(orange-ucode PUBLIC orange-lib ucode)
    install(TARGETS orange-ucode DESTINATION lib)
endif()

if (WITH_LUA)
    file(GLOB_RECURSE LUA_SOURCES
            "${CMAKE_CURRENT_SOURCE_DIR}/src/lua/*.c"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/lua/*.h"
            "${CMAKE_CURRENT_SOURCE_DIR}/include/lua/*.h"
    )
    if (NOT BUILD_STATIC)
        add_library(orange-lua SHARED ${LUA_SOURCES})
    else()
        add_library(orange-lua STATIC ${LUA_SOURCES})
    endif()
    set_target_properties(orange-lua PROPERTIES
            OUTPUT_NAME "orange-lua"
            PREFIX "lib"
            VERSION ${PROJECT_VERSION}
            SOVERSION ${PROJECT_VERSION_MAJOR}
    )
    target_compile_definitions(orange-lua PRIVATE ORANGE_VERSION="${VERSION}")
    target_link_libraries(orange-lua PUBLIC orange-lib lua)
    install(TARGETS orange-lua DESTINATION lib)
endif()

file(GLOB_RECURSE RPC_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/src/rpc/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/rpc/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/system/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/system/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/rpc/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/system/*.h"
)
if (NOT BUILD_STATIC)
    add_library(orange SHARED ${RPC_SOURCES})
else()
    add_library(orange STATIC ${RPC_SOURCES})
endif()
set_target_properties(orange PROPERTIES
        OUTPUT_NAME "orange"
        PREFIX "lib"
        VERSION ${PROJECT_VERSION}
        SOVERSION ${PROJECT_VERSION_MAJOR}
)
target_compile_definitions(orange PRIVATE ORANGE_VERSION="${VERSION}")
target_link_libraries(orange PUBLIC orange-blobpack orange-crypto orange-lib pthread uci)
if (WITH_UCODE)
    target_link_libraries(orange PUBLIC orange-ucode)
endif()
if (WITH_LUA)
    target_link_libraries(orange PUBLIC orange-lua)
endif()
if (WITH_UBUS)
    target_link_libraries(orange PUBLIC ubox ubus)
endif()
if (WITH_IWINFO)
    target_link_libraries(orange PUBLIC iwinfo)
endif()
install(TARGETS orange DESTINATION lib)

file(GLOB_RECURSE WEBSOCKET_SOURCES
        "${CMAKE_CURRENT_SOURCE_DIR}/src/websocket/*.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/websocket/*.h"
        "${CMAKE_CURRENT_SOURCE_DIR}/include/websocket/*.h"
)
if (NOT BUILD_STATIC)
    add_library(orange-websocket SHARED ${WEBSOCKET_SOURCES})
else()
    add_library(orange-websocket STATIC ${WEBSOCKET_SOURCES})
endif()
set_target_properties(orange-websocket PROPERTIES
        OUTPUT_NAME "orange-websocket"
        PREFIX "lib"
        VERSION ${PROJECT_VERSION}
        SOVERSION ${PROJECT_VERSION_MAJOR}
)
target_compile_definitions(orange-websocket PRIVATE ORANGE_VERSION="${VERSION}")
target_link_libraries(orange-websocket PUBLIC orange websockets)
install(TARGETS orange-websocket DESTINATION lib)

if (WITH_USOCK)
    file(GLOB_RECURSE USOCK_SOURCES
            "${CMAKE_CURRENT_SOURCE_DIR}/src/usock/*.c"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/usock/*.h"
            "${CMAKE_CURRENT_SOURCE_DIR}/include/usock/*.h"
    )
    if (NOT BUILD_STATIC)
        add_library(orange-usock SHARED ${USOCK_SOURCES})
    else()
        add_library(orange-usock STATIC ${USOCK_SOURCES})
    endif()
    set_target_properties(orange-usock PROPERTIES
            OUTPUT_NAME "orange-usock"
            PREFIX "lib"
            VERSION ${PROJECT_VERSION}
            SOVERSION ${PROJECT_VERSION_MAJOR}
    )
    target_compile_definitions(orange-usock PRIVATE ORANGE_VERSION="${VERSION}")
    target_link_libraries(orange-usock PUBLIC orange)
    install(TARGETS orange-usock DESTINATION lib)
endif()

if (WITH_TUI)
    file(GLOB_RECURSE TUI_SOURCES
            "${CMAKE_CURRENT_SOURCE_DIR}/src/tui/*.c"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/tui/*.h"
            "${CMAKE_CURRENT_SOURCE_DIR}/include/tui/*.h"
    )
    if (NOT BUILD_STATIC)
        add_library(orange-termui SHARED ${TUI_SOURCES})
    else()
        add_library(orange-termui STATIC ${TUI_SOURCES})
    endif()
    set_target_properties(orange-termui PROPERTIES
            OUTPUT_NAME "orange-termui"
            PREFIX "lib"
            VERSION ${PROJECT_VERSION}
            SOVERSION ${PROJECT_VERSION_MAJOR}
    )
    target_compile_definitions(orange-termui PRIVATE ORANGE_VERSION="${VERSION}")
    target_link_libraries(orange-termui PUBLIC orange)
    install(TARGETS orange-termui DESTINATION lib)
endif()

add_executable(orangerpcd src/main.c)
set_target_properties(orangerpcd PROPERTIES OUTPUT_NAME "orangerpcd")
target_compile_definitions(orangerpcd PRIVATE ORANGE_VERSION="${VERSION}")
if(WITH_USOCK)
    target_compile_definitions(orangerpcd PRIVATE ORANGE_SOCKET_PATH="${SOCKET_PATH}")
endif()
if (NOT BUILD_STATIC)
    target_link_libraries(orangerpcd PRIVATE orange-websocket)
else()
    target_link_libraries(orangerpcd PRIVATE
            -Wl,--start-group
            orange-websocket
            orange
            orange-lib
            orange-crypto
            orange-blobpack
            websockets
            uci
            ssl
            crypto
            z
            pthread
            gcc
            gcc_eh
            -Wl,--end-group
    )
    if (WITH_LUA)
        target_link_libraries(orangerpcd PRIVATE lua orange-lua)
    endif()
    if (WITH_UCODE)
        target_link_libraries(orangerpcd PRIVATE ucode orange-ucode)
    endif()
endif()
if (WITH_USOCK)
    target_link_libraries(orangerpcd PRIVATE orange-usock)
endif()
install(TARGETS orangerpcd DESTINATION bin)

if (WITH_USOCK)
    add_executable(orange-cli src/cli_main.c)
    set_target_properties(orange-cli PROPERTIES OUTPUT_NAME "orange")
    target_compile_definitions(orange-cli PRIVATE ORANGE_VERSION="${VERSION}")
    target_compile_definitions(orange-cli PRIVATE ORANGE_SOCKET_PATH="${SOCKET_PATH}")
    if (NOT BUILD_STATIC)
        target_link_libraries(orange-cli PRIVATE orange-usock)
    else()
        target_link_libraries(orange-cli PRIVATE
                -Wl,--start-group
                orange-usock
                orange
                orange-lib
                orange-crypto
                orange-blobpack
                uci
                pthread
                gcc
                gcc_eh
                -Wl,--end-group
        )
    endif()
    install(TARGETS orange-cli DESTINATION bin)
endif()

if (WITH_TUI)
    add_executable(orange-tui src/tui_main.c)
    set_target_properties(orange-tui PROPERTIES OUTPUT_NAME "orangeconf")
    target_compile_definitions(orange-tui PRIVATE ORANGE_VERSION="${VERSION}")
    if (NOT BUILD_STATIC)
        target_link_libraries(orange-tui PRIVATE orange orange-termui)
    else()
        target_link_libraries(orange-tui PRIVATE
                -Wl,--start-group
                orange-termui
                orange
                orange-lib
                orange-crypto
                orange-blobpack
                uci
                pthread
                gcc
                gcc_eh
                -Wl,--end-group
        )
    endif()
    install(TARGETS orange-tui DESTINATION bin)
endif()