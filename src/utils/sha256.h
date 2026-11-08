//
// Created by Riley J. Theriault (she/her) on 11/8/26.
// Email: rileyjtheriault@gmail.com
// Code based off the RFC 6234 specification
//

#ifndef ORANGERPCD_SHA256_H
#define ORANGERPCD_SHA256_H

#include <stdint.h>
#include <stddef.h>

#define SHA256_HASH_SIZE 32
#define SHA256_BLOCK_SIZE 64

struct sha256_context {
    uint32_t state[SHA256_HASH_SIZE / sizeof(uint32_t)];
    uint64_t length;

    uint8_t buffer[SHA256_BLOCK_SIZE];
    uint32_t buffer_position;
};

void sha256_explicit_bzero(void * s, size_t n);

void sha256_init(struct sha256_context * context);
void sha256_update(struct sha256_context * context, const void * input, uint32_t length);
void sha256_digest(struct sha256_context * context, uint8_t digest[SHA256_HASH_SIZE]);

#endif //ORANGERPCD_SHA256_H
