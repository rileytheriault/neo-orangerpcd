//
// Created by Riley J. Theriault (she/her) on 12/30/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_UNIX_H
#define ORANGERPCD_UNIX_H

// ReSharper disable CppUnusedIncludeDirective
#include "stddef.h"

typedef enum {
    ORANGE_UNIX_HASH_TYPE_INVALID = 0,
    ORANGE_UNIX_HASH_TYPE_MD5CRYPT,
    ORANGE_UNIX_HASH_TYPE_SHA256CRYPT,
    ORANGE_UNIX_HASH_TYPE_SHA512CRYPT
} orange_unix_hash_type_t;

static const char * orange_unix_hash_type_to_string(const orange_unix_hash_type_t type) {
    switch (type) {
        case ORANGE_UNIX_HASH_TYPE_MD5CRYPT: return "md5crypt";
        case ORANGE_UNIX_HASH_TYPE_SHA256CRYPT: return "sha256crypt";
        case ORANGE_UNIX_HASH_TYPE_SHA512CRYPT: return "sha512crypt";
        default: return "<invalid>";
    }
}

int orange_unix_check_shadow_permissions(const char * shadow_file_path);
int orange_unix_get_password_hash(const char * username, const char * shadow_file_path,
                                  char ** out_hash, orange_unix_hash_type_t /* nullable */ * out_type);
int orange_unix_get_hash_salt(const char * hash, char * salt_buffer, size_t salt_buffer_size);
int orange_unix_add_account(const char * username, const char * passwd_path,
                            const char * group_path, const char * shadow_path);
int orange_unix_delete_account(const char * username, const char * passwd_path,
                               const char * group_path, const char * shadow_path);

#endif //ORANGERPCD_UNIX_H
