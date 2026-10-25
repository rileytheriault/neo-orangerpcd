set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR mips)

set(SDK_PATH "/home/riley/toolchains/mips-15.05")

set(ENV{STAGING_DIR} "${SDK_PATH}/staging_dir")

set(TOOLCHAIN_BIN "${SDK_PATH}/staging_dir/toolchain-mips_34kc+dsp_gcc-4.8-linaro_uClibc-0.9.33.2")
set(TARGET_DIR "${SDK_PATH}/staging_dir/target-mips_34kc+dsp_uClibc-0.9.33.2")

set(CMAKE_C_COMPILER "${TOOLCHAIN_BIN}/bin/mips-openwrt-linux-uclibc-gcc")
set(CMAKE_CXX_COMPILER "${TOOLCHAIN_BIN}/bin/mips-openwrt-linux-uclibc-g++")

set(CMAKE_C_FLAGS_INIT "-B${TARGET_DIR}/usr/lib -B${TOOLCHAIN_BIN}/lib -L${TARGET_DIR}/usr/lib -L${TARGET_DIR}/lib -isystem ${TARGET_DIR}/usr/include -isystem ${TARGET_DIR}/include")
set(CMAKE_CXX_FLAGS_INIT "-B${TARGET_DIR}/usr/lib -B${TOOLCHAIN_BIN}/lib -L${TARGET_DIR}/usr/lib -L${TARGET_DIR}/lib -isystem ${TARGET_DIR}/usr/include -isystem ${TARGET_DIR}/include")
set(CMAKE_EXE_LINKER_FLAGS_INIT "-L${TARGET_DIR}/usr/lib -L${TARGET_DIR}/lib")

set(CMAKE_FIND_ROOT_PATH "${TARGET_DIR}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
