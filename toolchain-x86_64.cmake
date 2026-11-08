set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR mips)

set(SDK_PATH "/home/riley/openwrt")

set(ENV{STAGING_DIR} "${SDK_PATH}/staging_dir")

set(TOOLCHAIN_DIR "${SDK_PATH}/staging_dir/toolchain-x86_64_gcc-14.3.0_musl")
set(TARGET_DIR "${SDK_PATH}/staging_dir/target-x86_64_musl")

set(CMAKE_C_COMPILER "${TOOLCHAIN_DIR}/bin/x86_64-openwrt-linux-musl-gcc")
set(CMAKE_CXX_COMPILER "${TOOLCHAIN_DIR}/bin/x86_64-openwrt-linux-musl-g++")

set(CMAKE_C_FLAGS_INIT "-B${TARGET_DIR}/usr/lib -B${TOOLCHAIN_DIR}/lib -L${TARGET_DIR}/usr/lib -L${TARGET_DIR}/lib -isystem ${TARGET_DIR}/usr/include -isystem ${TARGET_DIR}/include")
set(CMAKE_CXX_FLAGS_INIT "-B${TARGET_DIR}/usr/lib -B${TOOLCHAIN_DIR}/lib -L${TARGET_DIR}/usr/lib -L${TARGET_DIR}/lib -isystem ${TARGET_DIR}/usr/include -isystem ${TARGET_DIR}/include")
set(CMAKE_EXE_LINKER_FLAGS_INIT "-L${TARGET_DIR}/usr/lib -L${TARGET_DIR}/lib")

set(CMAKE_FIND_ROOT_PATH "${TARGET_DIR}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
