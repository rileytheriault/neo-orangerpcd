//
// Created by Riley J. Theriault (she/her) on 11/8/26.
// Email: rileyjtheriault@gmail.com
// Code based off the RFC 6234 specification
//

#include "crypto/sha256.h"

#include <string.h>

#define SHA256_CHOICE_FUNCTION(x, y, z) (((x) & ((y) ^ (z))) ^ (z))
#define SHA256_MAJORITY_FUNCTION(x, y, z) (((x) & ((y) | (z))) | ((y) & (z)))

#define SHA256_SHIFT_RIGHT(x, n) ((x) >> (n))
#define SHA256_ROTATE_RIGHT(x, n) (((x) >> (n)) | ((x) << (32 - (n))))

#define SHA256_SIGMA0(x) (SHA256_ROTATE_RIGHT(x, 2) ^ SHA256_ROTATE_RIGHT(x, 13) ^ SHA256_ROTATE_RIGHT(x, 22))
#define SHA256_SIGMA1(x) (SHA256_ROTATE_RIGHT(x, 6) ^ SHA256_ROTATE_RIGHT(x, 11) ^ SHA256_ROTATE_RIGHT(x, 25))

#define SHA256_GAMMA0(x) (SHA256_ROTATE_RIGHT(x, 7) ^ SHA256_ROTATE_RIGHT(x, 18) ^ SHA256_SHIFT_RIGHT(x, 3))
#define SHA256_GAMMA1(x) (SHA256_ROTATE_RIGHT(x, 17) ^ SHA256_ROTATE_RIGHT(x, 19) ^ SHA256_SHIFT_RIGHT(x, 10))

static const uint32_t sha256_constants[64] = {
    0x428a2f98ul, 0x71374491ul, 0xb5c0fbcful, 0xe9b5dba5ul, 0x3956c25bul, 0x59f111f1ul, 0x923f82a4ul, 0xab1c5ed5ul,
    0xd807aa98ul, 0x12835b01ul, 0x243185beul, 0x550c7dc3ul, 0x72be5d74ul, 0x80deb1feul, 0x9bdc06a7ul, 0xc19bf174ul,
    0xe49b69c1ul, 0xefbe4786ul, 0x0fc19dc6ul, 0x240ca1ccul, 0x2de92c6ful, 0x4a7484aaul, 0x5cb0a9dcul, 0x76f988daul,
    0x983e5152ul, 0xa831c66dul, 0xb00327c8ul, 0xbf597fc7ul, 0xc6e00bf3ul, 0xd5a79147ul, 0x06ca6351ul, 0x14292967ul,
    0x27b70a85ul, 0x2e1b2138ul, 0x4d2c6dfcul, 0x53380d13ul, 0x650a7354ul, 0x766a0abbul, 0x81c2c92eul, 0x92722c85ul,
    0xa2bfe8a1ul, 0xa81a664bul, 0xc24b8b70ul, 0xc76c51a3ul, 0xd192e819ul, 0xd6990624ul, 0xf40e3585ul, 0x106aa070ul,
    0x19a4c116ul, 0x1e376c08ul, 0x2748774cul, 0x34b0bcb5ul, 0x391c0cb3ul, 0x4ed8aa4aul, 0x5b9cca4ful, 0x682e6ff3ul,
    0x748f82eeul, 0x78a5636ful, 0x84c87814ul, 0x8cc70208ul, 0x90befffaul, 0xa4506cebul, 0xbef9a3f7ul, 0xc67178f2ul
};

void sha256_explicit_bzero(void * s, const size_t n) {
    memset(s, 0x00, n);
    __asm__ __volatile__ ("" : : "r"(s) : "memory");
}

void sha256_init(struct sha256_context * context) {
    sha256_explicit_bzero(context, sizeof(struct sha256_context));

    context->state[0] = 0x6a09e667ul;
    context->state[1] = 0xbb67ae85ul;
    context->state[2] = 0x3c6ef372ul;
    context->state[3] = 0xa54ff53aul;
    context->state[4] = 0x510e527ful;
    context->state[5] = 0x9b05688cul;
    context->state[6] = 0x1f83d9abul;
    context->state[7] = 0x5be0cd19ul;
}

static void sha256_encode(uint8_t * output, const uint32_t * input, const uint32_t length) {
    for (uint32_t i = 0, j = 0; j < length; ++i, j += 4) {
        output[j] = (uint8_t)((input[i] >> 24) & 0xff);
        output[j + 1] = (uint8_t)((input[i] >> 16) & 0xff);
        output[j + 2] = (uint8_t)((input[i] >> 8) & 0xff);
        output[j + 3] = (uint8_t)(input[i] & 0xff);
    }
}

static void sha256_decode(uint32_t * output, const uint8_t * input, const uint32_t length) {
    for (uint32_t i = 0, j = 0; j < length; ++i, j += 4) {
        output[i] = (((uint32_t)(input[j]) << 24) | ((uint32_t)(input[j + 1]) << 16) |
                    ((uint32_t)(input[j + 2]) << 8) | (uint32_t)(input[j + 3]));
    }
}

static void sha256_transform(struct sha256_context * context, const uint8_t * block) {
    uint32_t a = context->state[0];
    uint32_t b = context->state[1];
    uint32_t c = context->state[2];
    uint32_t d = context->state[3];
    uint32_t e = context->state[4];
    uint32_t f = context->state[5];
    uint32_t g = context->state[6];
    uint32_t h = context->state[7];

    uint8_t aligned_block[SHA256_BLOCK_SIZE];
    memcpy(aligned_block, block, sizeof(aligned_block));

    uint32_t w[64];
    sha256_decode(w, aligned_block, sizeof(aligned_block));

    sha256_explicit_bzero(aligned_block, sizeof(aligned_block));

    for (uint32_t i = 16; i < 64; ++i) {
        w[i] = SHA256_GAMMA1(w[i - 2]) + w[i - 7] + SHA256_GAMMA0(w[i - 15]) + w[i - 16];
    }

    for (uint32_t i = 0; i < 64; ++i) {
        const uint32_t temp1 = h + SHA256_SIGMA1(e) + SHA256_CHOICE_FUNCTION(e, f, g) + sha256_constants[i] + w[i];
        const uint32_t temp2 = SHA256_SIGMA0(a) + SHA256_MAJORITY_FUNCTION(a, b, c);
        h = g;
        g = f;
        f = e;
        e = d + temp1;
        d = c;
        c = b;
        b = a;
        a = temp1 + temp2;
    }

    context->state[0] += a;
    context->state[1] += b;
    context->state[2] += c;
    context->state[3] += d;
    context->state[4] += e;
    context->state[5] += f;
    context->state[6] += g;
    context->state[7] += h;

    sha256_explicit_bzero(w, sizeof(w));
}

void sha256_update(struct sha256_context * context, const void * input, const uint32_t length) {
    const uint8_t * input_bytes = (uint8_t *)(input);
    const uint32_t part_length = 64 - context->buffer_position;

    uint32_t i = 0;

    if (length >= part_length) {
        memcpy(&context->buffer[context->buffer_position], input, part_length);
        sha256_transform(context, context->buffer);

        for (i = part_length; i + 63 < length; i += 64) {
            sha256_transform(context, &input_bytes[i]);
        }

        context->buffer_position = 0;
    }

    memcpy(&context->buffer[context->buffer_position], &input_bytes[i], length - i);

    context->buffer_position += length - i;
    context->length += (uint64_t)(length) << 3;
}

void sha256_digest(struct sha256_context * context, uint8_t digest[SHA256_HASH_SIZE]) {
    context->buffer[context->buffer_position] = (uint8_t)(0x80);
    context->buffer_position++;

    if (context->buffer_position > 56) {
        for (; context->buffer_position < 64; ++context->buffer_position) {
            context->buffer[context->buffer_position] = (uint8_t)(0x00);
        }

        sha256_transform(context, context->buffer);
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

    sha256_transform(context, context->buffer);

    sha256_encode(digest, context->state, SHA256_HASH_SIZE);

    sha256_explicit_bzero(context, sizeof(struct sha256_context));
}