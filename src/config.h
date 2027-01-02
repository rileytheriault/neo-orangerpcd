//
// Created by Riley J. Theriault (she/her) on 11/16/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_CONFIG_H
#define ORANGERPCD_CONFIG_H

static const char default_listen_proto[] = "ws";
static const char default_listen_ip[] = "192.168.1.1";
static const unsigned int default_listen_port = 80;

static const char default_acl_dir[] = "/usr/share/orange/acl.d/";
static const char default_plugin_dir[] = "/usr/share/orange/plugin.d/";

/* ===================
 * UCI
 * =================== */
#define ORANGE_CONFIG_NAME "orange"
#define ORANGE_CONFIG_FILE_PATH "/etc/config/orange"

/* ===================
 * Logging
 * =================== */
#define ORANGE_LOGGING_ENABLED 1


/* ===================
 * Security contacts
 * =================== */

#define ORANGE_ADDITIONAL_SECURITY_CONTACTS // \
     // SECURITY_CONTACT("John Doe", "johndoe@example.com")

/* ===================
 * ucode
 * =================== */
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
#define ORANGE_SESSION_TIMEOUT (60 * 5)

#define ORANGE_MIN_USERNAME_LENGTH 1
#define ORANGE_MAX_USERNAME_LENGTH 32

#define ORANGE_SHADOW_FILE "/etc/shadow"
#define ORANGE_USER_DB_FILE "/etc/passwd"
#define ORANGE_GROUP_DB_FILE "/etc/group"
#define ORANGE_ACCOUNT_LOCK_FILE "/var/lock/account.lock"

#define ORANGE_MIN_UID 1000
#define ORANGE_MAX_UID 60000

/*
 *	WARNING: The MD5 message-digest algorithm is not cryptographically secure!
 */
#define ORANGE_ALLOW_MD5_AUTHENTICATION 1

#define ORANGE_MIN_CLIENT_CHALLENGE_LENGTH 32
#define ORANGE_MAX_CLIENT_CHALLENGE_LENGTH 64

#define ORANGE_MAX_PENDING_CHALLENGES 128
#define ORANGE_CHALLENGE_EXPIRATION_TIME 5

#define ORANGE_LOCKOUT_BASE_TIME 90
#define ORANGE_LOCKOUT_MAX_ATTEMPTS 5

#define ORANGE_MAX_LIST_FILTER_LENGTH 128

#define ORANGE_SERVER_CHALLENGE_LENGTH 64
#define ORANGE_SESSION_ID_LENGTH 64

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
 * UNIX Socket Server
 * =================== */

#define ORANGE_USOCK_MAX_BLOB_DEPTH 50

#endif //ORANGERPCD_CONFIG_H
