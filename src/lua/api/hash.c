//
// Created by Riley J. Theriault (she/her) on 11/11/26.
// Email: rileyjtheriault@gmail.com
//

#include "hash.h"

#include <lauxlib.h>
#include <string.h>

#include "utils/crypto/md5.h"
#include "utils/crypto/sha1.h"
#include "utils/crypto/sha256.h"
#include "utils/crypto/hmac_sha1.h"
#include "utils/crypto/hmac_sha256.h"

static int l_hash_md5(lua_State * L) {
    const char * input = luaL_checkstring(L, 1);

    struct md5_context context;
    md5_init(&context);
    md5_update(&context, input, strlen(input));

    uint8_t digest[MD5_HASH_SIZE];
    md5_digest(&context, digest);

    char hash[sizeof(digest) * 2 + 1];
    for (size_t i = 0; i < sizeof(digest); ++i) {
        snprintf(hash + (i << 1), 3, "%02x", digest[i]);
    }

    lua_pushstring(L, hash);
    return 1;
}

static int l_hash_sha1(lua_State * L) {
    const char * input = luaL_checkstring(L, 1);

    struct sha1_context context;
    sha1_init(&context);
    sha1_update(&context, input, strlen(input));

    uint8_t digest[SHA1_HASH_SIZE];
    sha1_digest(&context, digest);

    char hash[sizeof(digest) * 2 + 1];
    for (size_t i = 0; i < sizeof(digest); ++i) {
        snprintf(hash + (i << 1), 3, "%02x", digest[i]);
    }

    lua_pushstring(L, hash);
    return 1;
}

static int l_hash_sha256(lua_State * L) {
    const char * input = luaL_checkstring(L, 1);

    struct sha256_context context;
    sha256_init(&context);
    sha256_update(&context, input, strlen(input));

    uint8_t digest[SHA256_HASH_SIZE];
    sha256_digest(&context, digest);

    char hash[sizeof(digest) * 2 + 1];
    for (size_t i = 0; i < sizeof(digest); ++i) {
        snprintf(hash + (i << 1), 3, "%02x", digest[i]);
    }

    lua_pushstring(L, hash);
    return 1;
}

static int l_hmac_sha1(lua_State * L) {
    const char * key = luaL_checkstring(L, 1);
    const char * message = luaL_checkstring(L, 2);

    struct hmac_sha1_context context;
    hmac_sha1_init(&context, key, strlen(key));
    hmac_sha1_update(&context, message, strlen(message));

    uint8_t digest[SHA1_HASH_SIZE];
    hmac_sha1_digest(&context, digest);

    char hash[sizeof(digest) * 2 + 1];
    for (size_t i = 0; i < sizeof(digest); ++i) {
        snprintf(hash + (i << 1), 3, "%02x", digest[i]);
    }

    lua_pushstring(L, hash);
    return 1;
}

static int l_hmac_sha256(lua_State * L) {
    const char * key = luaL_checkstring(L, 1);
    const char * message = luaL_checkstring(L, 2);

    struct hmac_sha256_context context;
    hmac_sha256_init(&context, key, strlen(key));
    hmac_sha256_update(&context, message, strlen(message));

    uint8_t digest[SHA256_HASH_SIZE];
    hmac_sha256_digest(&context, digest);

    char hash[sizeof(digest) * 2 + 1];
    for (size_t i = 0; i < sizeof(digest); ++i) {
        snprintf(hash + (i << 1), 3, "%02x", digest[i]);
    }

    lua_pushstring(L, hash);
    return 1;
}

void orange_lua_publish_hash_api(lua_State * L) {
    lua_newtable(L);

    lua_pushstring(L, "md5");
    lua_pushcfunction(L, l_hash_md5);
    lua_settable(L, -3);
    
    lua_pushstring(L, "sha1");
    lua_pushcfunction(L, l_hash_sha1);
    lua_settable(L, -3);

    lua_pushstring(L, "sha256");
    lua_pushcfunction(L, l_hash_sha256);
    lua_settable(L, -3);

    lua_setglobal(L, "HASH");

    lua_newtable(L);

    lua_pushstring(L, "sha1");
    lua_pushcfunction(L, l_hmac_sha1);
    lua_settable(L, -3);

    lua_pushstring(L, "sha256");
    lua_pushcfunction(L, l_hmac_sha256);
    lua_settable(L, -3);

    lua_setglobal(L, "HMAC");
}