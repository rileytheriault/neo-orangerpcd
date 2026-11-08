//
// Created by Riley J. Theriault (she/her) on 10/17/26.
// Email: rileyjtheriault@gmail.com
// Code based off the RFC 1321 specification
//

#ifndef ORANGERPCD_MD5_H
#define ORANGERPCD_MD5_H

#include <stdint.h>
#include <stddef.h>

#define MD5_HASH_SIZE 16

#define UNIX_MD5CRYPT_MINIMUM_HASH_LENGTH 27
#define UNIX_MD5CRYPT_MAXIMUM_HASH_LENGTH 34

#define UNIX_MD5CRYPT_MINIMUM_SALT_LENGTH 1
#define UNIX_MD5CRYPT_MAXIMUM_SALT_LENGTH 8

struct md5_context {
    uint32_t state[4];
    uint32_t count[2];
    uint8_t buffer[64];
};

void md5_explicit_bzero(void * s, size_t n);

void md5_init(struct md5_context * context);
void md5_update(struct md5_context * context, const void * input, uint32_t length);
void md5_digest(struct md5_context * context, uint8_t digest[MD5_HASH_SIZE]);

#endif //ORANGERPCD_MD5_H
