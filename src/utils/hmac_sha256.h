//
// Created by Riley J. Theriault (she/her) on 11/8/26.
// Email: rileyjtheriault@gmail.com
// Code based off the RFC 6234 specification
//

#ifndef ORANGERPCD_HMAC_SHA256_H
#define ORANGERPCD_HMAC_SHA256_H

#include "sha256.h"

struct hmac_sha256_context {
    struct sha256_context sha_context;
    uint8_t key_opad[SHA256_BLOCK_SIZE];
};

void hmac_sha256_init(struct hmac_sha256_context * context, const void * key, uint32_t key_length);
void hmac_sha256_update(struct hmac_sha256_context * context, const void * message, uint32_t message_length);
void hmac_sha256_digest(struct hmac_sha256_context * context, uint8_t digest[SHA256_HASH_SIZE]);

#endif //ORANGERPCD_HMAC_SHA256_H
