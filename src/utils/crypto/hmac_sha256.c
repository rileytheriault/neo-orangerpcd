//
// Created by Riley J. Theriault (she/her) on 11/8/26.
// Email: rileyjtheriault@gmail.com
// Code based off the RFC 6234 specification
//

#include "../../../include/crypto/hmac_sha256.h"

#define INNER_PADDING_CONSTANT (uint8_t)(0x36)
#define OUTER_PADDING_CONSTANT (uint8_t)(0x5c)

void hmac_sha256_init(struct hmac_sha256_context * context, const void * key, uint32_t key_length) {
    const uint8_t * key_bytes = (uint8_t *)(key);

    uint8_t key_hash[SHA256_HASH_SIZE];

    if (key_length > SHA256_BLOCK_SIZE) {
        sha256_init(&context->sha_context);
        sha256_update(&context->sha_context, key, key_length);
        sha256_digest(&context->sha_context, key_hash);

        key_bytes = key_hash;
        key_length = SHA256_HASH_SIZE;
    }

    uint32_t i = 0;
    uint8_t key_ipad[SHA256_BLOCK_SIZE];

    for (; i < key_length; ++i) {
        key_ipad[i] = key_bytes[i] ^ INNER_PADDING_CONSTANT;
        context->key_opad[i] = key_bytes[i] ^ OUTER_PADDING_CONSTANT;
    }

    sha256_explicit_bzero(key_hash, sizeof(key_hash));

    for (; i < SHA256_BLOCK_SIZE; ++i) {
        key_ipad[i] = INNER_PADDING_CONSTANT;
        context->key_opad[i] = OUTER_PADDING_CONSTANT;
    }

    sha256_init(&context->sha_context);
    sha256_update(&context->sha_context, key_ipad, SHA256_BLOCK_SIZE);

    sha256_explicit_bzero(key_ipad, sizeof(key_ipad));
}

void hmac_sha256_update(struct hmac_sha256_context * context, const void * message, const uint32_t message_length) {
    sha256_update(&context->sha_context, message, message_length);
}

void hmac_sha256_digest(struct hmac_sha256_context * context, uint8_t digest[SHA256_HASH_SIZE]) {
    uint8_t inner_digest[SHA256_HASH_SIZE];
    sha256_digest(&context->sha_context, inner_digest);

    sha256_init(&context->sha_context);

    sha256_update(&context->sha_context, context->key_opad, SHA256_BLOCK_SIZE);
    sha256_update(&context->sha_context, inner_digest, SHA256_HASH_SIZE);

    sha256_digest(&context->sha_context, digest);

    sha256_explicit_bzero(context->key_opad, SHA256_BLOCK_SIZE);
}