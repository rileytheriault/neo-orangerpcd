//
// Created by Riley J. Theriault (she/her) on 11/16/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_CONFIG_H
#define ORANGERPCD_CONFIG_H

/* ===================
 * Logging
 * =================== */
#define ORANGE_LOGGING_ENABLED 1

/* ===================
 * Lua
 * =================== */
#ifndef ORANGE_WITH_LUA
#define ORANGE_WITH_LUA
#endif

/* ===================
 * ucode
 * =================== */
#ifndef ORANGE_WITH_UCODE
#define ORANGE_WITH_UCODE
#endif

#define ORANGE_UCODE_MAX_STACKTRACE_DEPTH 1000

/* ===================
 * Websocket
 * =================== */
#define ORANGE_WS_MAX_RX_WINDOW 120
#define ORANGE_WS_MAX_CLIENT_RX_WINDOW 60
#define ORANGE_WS_RX_WINDOW_RESET_INTERVAL 5

#define ORANGE_WS_RX_QUEUE_SIZE_LIMIT 32
#define ORANGE_WS_TX_QUEUE_SIZE_LIMIT 32

#define ORANGE_WS_MAX_CLIENTS 10
#define ORANGE_WS_CLIENT_RX_BUFFER_SIZE 16384

#define ORANGE_WS_MAX_WS_FRAME_SIZE 262144
#define ORANGE_WS_WS_MTU_SIZE 4096


/* ===================
 * RPC
 * =================== */
#define ORANGE_MIN_USERNAME_LENGTH 1
#define ORANGE_MAX_USERNAME_LENGTH 32

#define ORANGE_SHADOW_FILE "/etc/shadow"

/*
 *	WARNING: The MD5 message-digest algorithm is not cryptographically secure!
 *	This option only exists to maintain compatability with the JUCI front-end
 *	from SmartOS so that I can use this on my router
 */
#define ORANGE_ALLOW_MD5_AUTHENTICATION 1

#define ORANGE_MIN_CLIENT_CHALLENGE_LENGTH 32
#define ORANGE_MAX_CLIENT_CHALLENGE_LENGTH 64

#define ORANGE_MAX_PENDING_CHALLENGES 128
#define ORANGE_CHALLENGE_EXPIRATION_TIME 5

#define ORANGE_LOCKOUT_BASE_TIME 90
#define ORANGE_LOCKOUT_MAX_ATTEMPTS 5

/* ===================
 * RPC C Impl
 * =================== */
#define ORANGE_WITH_IWINFO_RPC_IMPL

/* ===================
 * Lua API
 * =================== */
//#define ORANGE_WITH_DEPRECATED_LUA_API
#define ORANGE_WITH_LUA_IWINFO_API

/* ===================
 * JSON encode/decode
 * =================== */
#define ORANGE_JSON_DECODE_DEPTH_LIMIT 10

/* ===================
 * Misc
 * =================== */
#ifndef ORANGE_WITH_UBUS
//#define ORANGE_WITH_UBUS
#endif

#ifndef ORANGE_WITH_IWINFO
//#define ORANGE_WITH_IWINFO
#endif

#endif //ORANGERPCD_CONFIG_H
