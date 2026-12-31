//
// Created by Riley J. Theriault (she/her) on 11/10/26.
// Email: rileyjtheriault@gmail.com
// Code based off the RFC 3174 and RFC 6234 specifications
//

#include "crypto/sha1.h"

#include <string.h>

#define SHA1_CHOICE_FUNCTION(x, y, z) (((x) & ((y) ^ (z))) ^ (z))
#define SHA1_PARITY_FUNCTION(x, y, z) ((x) ^ (y) ^ (z))
#define SHA1_MAJORITY_FUNCTION(x, y, z) (((x) & ((y) | (z))) | ((y) & (z)))

#define SHA1_ROTATE_LEFT(x, n) (((x) << (n)) | ((x) >> (32 - (n))))

static const uint32_t sha1_constants[4] = {
    0x5a827999ul, 0x6ed9eba1ul, 0x8f1bbcdcul, 0xca62c1d6ul
};

void sha1_explicit_bzero(void * s, const size_t n) {
    memset(s, 0x00, n);
    __asm__ __volatile__ ("" : : "r"(s) : "memory");
}

void sha1_init(struct sha1_context * context) {
    sha1_explicit_bzero(context, sizeof(struct sha1_context));

    context->state[0] = 0x67452301ul;
    context->state[1] = 0xefcdab89ul;
    context->state[2] = 0x98badcfeul;
    context->state[3] = 0x10325476ul;
    context->state[4] = 0xc3d2e1f0ul;
}

static void sha1_encode(uint8_t * output, const uint32_t * input, const uint32_t length) {
    for (uint32_t i = 0, j = 0; j + 3 < length; ++i, j += 4) {
        output[j] = (uint8_t)((input[i] >> 24) & 0xff);
        output[j + 1] = (uint8_t)((input[i] >> 16) & 0xff);
        output[j + 2] = (uint8_t)((input[i] >> 8) & 0xff);
        output[j + 3] = (uint8_t)(input[i] & 0xff);
    }
}

static void sha1_decode(uint32_t * output, const uint8_t * input, const uint32_t length) {
    for (uint32_t i = 0, j = 0; j + 3 < length; ++i, j += 4) {
        output[i] = (((uint32_t)(input[j]) << 24) | ((uint32_t)(input[j + 1]) << 16) |
                    ((uint32_t)(input[j + 2]) << 8) | (uint32_t)(input[j + 3]));
    }
}

static void sha1_transform(struct sha1_context * context, const uint8_t * block) {
    uint32_t a = context->state[0];
    uint32_t b = context->state[1];
    uint32_t c = context->state[2];
    uint32_t d = context->state[3];
    uint32_t e = context->state[4];

    uint8_t aligned_block[SHA1_BLOCK_SIZE];
    memcpy(aligned_block, block, sizeof(aligned_block));

    uint32_t w[80];
    sha1_decode(w, aligned_block, sizeof(aligned_block));

    sha1_explicit_bzero(aligned_block, sizeof(aligned_block));

    for (uint32_t i = 16; i < 80; ++i) {
        w[i] = SHA1_ROTATE_LEFT(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    }

    for (uint32_t i = 0; i < 20; ++i) {
        const uint32_t temp = SHA1_ROTATE_LEFT(a, 5) + SHA1_CHOICE_FUNCTION(b, c, d) + e + w[i] + sha1_constants[0];
        e = d;
        d = c;
        c = SHA1_ROTATE_LEFT(b, 30);
        b = a;
        a = temp;
    }

    for (uint32_t i = 20; i < 40; ++i) {
        const uint32_t temp = SHA1_ROTATE_LEFT(a, 5) + SHA1_PARITY_FUNCTION(b, c, d) + e + w[i] + sha1_constants[1];
        e = d;
        d = c;
        c = SHA1_ROTATE_LEFT(b, 30);
        b = a;
        a = temp;
    }

    for (uint32_t i = 40; i < 60; ++i) {
        const uint32_t temp = SHA1_ROTATE_LEFT(a, 5) + SHA1_MAJORITY_FUNCTION(b, c, d) + e + w[i] + sha1_constants[2];
        e = d;
        d = c;
        c = SHA1_ROTATE_LEFT(b, 30);
        b = a;
        a = temp;
    }

    for (uint32_t i = 60; i < 80; ++i) {
        const uint32_t temp = SHA1_ROTATE_LEFT(a, 5) + SHA1_PARITY_FUNCTION(b, c, d) + e + w[i] + sha1_constants[3];
        e = d;
        d = c;
        c = SHA1_ROTATE_LEFT(b, 30);
        b = a;
        a = temp;
    }

    context->state[0] += a;
    context->state[1] += b;
    context->state[2] += c;
    context->state[3] += d;
    context->state[4] += e;

    sha1_explicit_bzero(w, sizeof(w));
}

void sha1_update(struct sha1_context * context, const void * input, const uint32_t length) {
    const uint8_t * input_bytes = (uint8_t *)(input);
    const uint32_t part_length = 64 - context->buffer_position;

    uint32_t i = 0;

    if (length >= part_length) {
        memcpy(&context->buffer[context->buffer_position], input, part_length);
        sha1_transform(context, context->buffer);

        for (i = part_length; i + 63 < length; i += 64) {
            sha1_transform(context, &input_bytes[i]);
        }

        context->buffer_position = 0;
    }

    memcpy(&context->buffer[context->buffer_position], &input_bytes[i], length - i);

    context->buffer_position += length - i;
    context->length += (uint64_t)(length) << 3;
}

void sha1_digest(struct sha1_context * context, uint8_t digest[SHA1_HASH_SIZE]) {
    context->buffer[context->buffer_position] = (uint8_t)(0x80);
    context->buffer_position++;

    if (context->buffer_position > 56) {
        for (; context->buffer_position < 64; ++context->buffer_position) {
            context->buffer[context->buffer_position] = (uint8_t)(0x00);
        }

        sha1_transform(context, context->buffer);
        context->buffer_position = 0;
    }

    for (; context->buffer_position < 56; ++context->buffer_position) {
        context->buffer[context->buffer_position] = (uint8_t)(0x00);
    }

    context->buffer[56] = (uint8_t)((context->length >> 56) & 0xff);
    context->buffer[57] = (uint8_t)((context->length >> 48) & 0xff);
    context->buffer[58] = (uint8_t)((context->length >> 40) & 0xff);
    context->buffer[59] = (uint8_t)((context->length >> 32) & 0xff);
    context->buffer[60] = (uint8_t)((context->length >> 24) & 0xff);
    context->buffer[61] = (uint8_t)((context->length >> 16) & 0xff);
    context->buffer[62] = (uint8_t)((context->length >> 8) & 0xff);
    context->buffer[63] = (uint8_t)(context->length & 0xff);

    sha1_transform(context, context->buffer);

    sha1_encode(digest, context->state, SHA1_HASH_SIZE);

    sha1_explicit_bzero(context, sizeof(struct sha1_context));
}