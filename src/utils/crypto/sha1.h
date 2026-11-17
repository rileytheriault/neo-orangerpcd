//
// Created by Riley J. Theriault (she/her) on 11/10/26.
// Email: rileyjtheriault@gmail.com
// Code based off the RFC 3174 specification
//

#ifndef ORANGERPCD_SHA1_H
#define ORANGERPCD_SHA1_H

#include <stdint.h>
#include <stddef.h>

#define SHA1_HASH_SIZE 20
#define SHA1_BLOCK_SIZE 64

struct sha1_context {
    uint32_t state[SHA1_HASH_SIZE / sizeof(uint32_t)];
    uint64_t length;

    uint8_t buffer[SHA1_BLOCK_SIZE];
    uint32_t buffer_position;
};

void sha1_explicit_bzero(void * s, size_t n);

void sha1_init(struct sha1_context * context);
void sha1_update(struct sha1_context * context, const void * input, uint32_t length);
void sha1_digest(struct sha1_context * context, uint8_t digest[SHA1_HASH_SIZE]);

#endif //ORANGERPCD_SHA1_H
