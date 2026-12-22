//
// Created by Riley J. Theriault (she/her) on 12/13/26.
// Email: rileyjtheriault@gmail.com
//

#include "utils/build.h"

#include <stddef.h>

#include "config.h"

const char g_orange_package_name[] = "neo-orangerpcd";
const char g_orange_package_description[] = "JSON-RPC over websocket server for OpenWrt";
const char g_orange_package_target[] = "OpenWrt";
#if defined(__x86_64__) || defined(__amd64__)
const char g_orange_package_arch[] = "x86_64";
#elif defined(__i386__) || defined(__i486__) || defined(__i586__) || defined(__i686__)
const char g_orange_package_arch[] = "x86";
#elif defined(__aarch64__)
const char g_orange_package_arch[] = "aarch64";
#elif defined(__arm__) || defined(__ARM_ARCH_7A__)
const char g_orange_package_arch[] = "arm32";
#elif defined(__riscv)
#if defined(__riscv_xlen) && __riscv_xlen == 32
const char g_orange_package_arch[] = "riscv32";
#elif defined(__riscv_xlen) && __riscv_xlen == 64
const char g_orange_package_arch[] = "riscv64";
#else
const char g_orange_package_arch[] = "riscv";
#endif
#elif defined(__mips) || defined(__mips__)
#if defined(__mips64)
const char g_orange_package_arch[] = "mips64";
#else
const char g_orange_package_arch[] = "mips32";
#endif
#else
const char g_orange_package_arch[] = "<unknown>";
#endif
const struct orange_contact_info g_orange_package_maintainers[] = {
    { .name = "Riley Theriault", .email = "rileyjtheriault@gmail.com" },
    { .name = NULL, .email = NULL }
};
const struct orange_contact_info g_orange_security_contacts[] = {
    { .name = "Riley Theriault", .email = "rileyjtheriault@gmail.com" },
    ORANGE_ADDITIONAL_SECURITY_CONTACTS
    SECURITY_CONTACT(NULL, NULL)
};