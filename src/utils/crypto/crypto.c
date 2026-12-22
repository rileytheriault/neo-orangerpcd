//
// Created by Riley J. Theriault (she/her) on 11/16/26.
// Email: rileyjtheriault@gmail.com
//

#include "crypto/crypto.h"

#include "stdint.h"

int crypto_memcmp(const void * left, const void * right, const size_t length) {
    const volatile uint8_t * left_bytes = (const volatile uint8_t *)(left);
    const volatile uint8_t * right_bytes = (const volatile uint8_t *)(right);
    uint8_t x = 0;

    for (size_t i = 0; i < length; ++i) {
        x |= left_bytes[i] ^ right_bytes[i];
    }

    return (int)(x);
}