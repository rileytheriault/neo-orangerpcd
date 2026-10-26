//
// Created by Riley J. Theriault (she/her) on 10/17/26.
// Email: rileyjtheriault@gmail.com
//

#include "md5.h"

#include <string.h>

#define F(x, y, z) (((x) & (y)) | ((~x) & (z)))
#define G(x, y, z) (((x) & (z)) | ((y) & (~z)))
#define H(x, y, z) ((x) ^ (y) ^ (z))
#define I(x, y, z) ((y) ^ ((x) | (~z)))

#define ROTATE_LEFT(x, n) (((x) << (n)) | ((x) >> (32 - (n))))

#define STEP_F(a, b, c, d, x, s, ac) \
    (a) += F((b), (c), (d)) + (x) + (ac); \
    (a) = ROTATE_LEFT((a), (s)) + (b);

#define STEP_G(a, b, c, d, x, s, ac) \
    (a) += G((b), (c), (d)) + (x) + (ac); \
    (a) = ROTATE_LEFT((a), (s)) + (b);

#define STEP_H(a, b, c, d, x, s, ac) \
    (a) += H((b), (c), (d)) + (x) + (ac); \
    (a) = ROTATE_LEFT((a), (s)) + (b);

#define STEP_I(a, b, c, d, x, s, ac) \
    (a) += I((b), (c), (d)) + (x) + (ac); \
    (a) = ROTATE_LEFT((a), (s)) + (b);

#define S11 7
#define S12 12
#define S13 17
#define S14 22
#define S21 5
#define S22 9
#define S23 14
#define S24 20
#define S31 4
#define S32 11
#define S33 16
#define S34 23
#define S41 6
#define S42 10
#define S43 15
#define S44 21

static const uint8_t k_md5_padding[] = {
    0x80, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
};

void md5_explicit_bzero(void * s, uint32_t n) {
    memset(s, 0, n);
    __asm__ __volatile__ ("" : : "r"(s) : "memory");
}

void md5_init(struct md5_context * context) {
    md5_explicit_bzero(context, sizeof(struct md5_context));

    context->state[0] = 0x67452301;
    context->state[1] = 0xefcdab89;
    context->state[2] = 0x98badcfe;
    context->state[3] = 0x10325476;
}

static void md5_encode(uint8_t * output, const uint32_t * input, const uint32_t length) {
    for (uint32_t i = 0, j = 0; j < length; ++i, j += 4) {
        output[j] = (uint8_t)(input[i] & 0xff);
        output[j + 1] = (uint8_t)((input[i] >> 8) & 0xff);
        output[j + 2] = (uint8_t)((input[i] >> 16) & 0xff);
        output[j + 3] = (uint8_t)((input[i] >> 24) & 0xff);
    }
}

static void md5_decode(uint32_t * output, const uint8_t * input, const uint32_t length) {
    for (uint32_t i = 0, j = 0; j < length; ++i, j += 4) {
        output[i] = ((uint32_t)(input[j]) | ((uint32_t)(input[j + 1]) << 8) |
                    ((uint32_t)(input[j + 2]) << 16) | ((uint32_t)(input[j + 3]) << 24));
    }
}

static void md5_transform(uint32_t state[4], const uint8_t block[64]) {
    uint32_t a = state[0], b = state[1], c = state[2], d = state[3], x[16];

    uint8_t aligned_block[64];
    memcpy(aligned_block, block, 64);

    md5_decode(x, aligned_block, 64);

    // Round 1
    STEP_F(a, b, c, d, x[ 0], S11, 0xd76aa478); /* 1 */
    STEP_F(d, a, b, c, x[ 1], S12, 0xe8c7b756); /* 2 */
    STEP_F(c, d, a, b, x[ 2], S13, 0x242070db); /* 3 */
    STEP_F(b, c, d, a, x[ 3], S14, 0xc1bdceee); /* 4 */
    STEP_F(a, b, c, d, x[ 4], S11, 0xf57c0faf); /* 5 */
    STEP_F(d, a, b, c, x[ 5], S12, 0x4787c62a); /* 6 */
    STEP_F(c, d, a, b, x[ 6], S13, 0xa8304613); /* 7 */
    STEP_F(b, c, d, a, x[ 7], S14, 0xfd469501); /* 8 */
    STEP_F(a, b, c, d, x[ 8], S11, 0x698098d8); /* 9 */
    STEP_F(d, a, b, c, x[ 9], S12, 0x8b44f7af); /* 10 */
    STEP_F(c, d, a, b, x[10], S13, 0xffff5bb1); /* 11 */
    STEP_F(b, c, d, a, x[11], S14, 0x895cd7be); /* 12 */
    STEP_F(a, b, c, d, x[12], S11, 0x6b901122); /* 13 */
    STEP_F(d, a, b, c, x[13], S12, 0xfd987193); /* 14 */
    STEP_F(c, d, a, b, x[14], S13, 0xa679438e); /* 15 */
    STEP_F(b, c, d, a, x[15], S14, 0x49b40821); /* 16 */

    // Round 2
    STEP_G(a, b, c, d, x[ 1], S21, 0xf61e2562); /* 17 */
    STEP_G(d, a, b, c, x[ 6], S22, 0xc040b340); /* 18 */
    STEP_G(c, d, a, b, x[11], S23, 0x265e5a51); /* 19 */
    STEP_G(b, c, d, a, x[ 0], S24, 0xe9b6c7aa); /* 20 */
    STEP_G(a, b, c, d, x[ 5], S21, 0xd62f105d); /* 21 */
    STEP_G(d, a, b, c, x[10], S22, 0x02441453); /* 22 */
    STEP_G(c, d, a, b, x[15], S23, 0xd8a1e681); /* 23 */
    STEP_G(b, c, d, a, x[ 4], S24, 0xe7d3fbc8); /* 24 */
    STEP_G(a, b, c, d, x[ 9], S21, 0x21e1cde6); /* 25 */
    STEP_G(d, a, b, c, x[14], S22, 0xc33707d6); /* 26 */
    STEP_G(c, d, a, b, x[ 3], S23, 0xf4d50d87); /* 27 */
    STEP_G(b, c, d, a, x[ 8], S24, 0x455a14ed); /* 28 */
    STEP_G(a, b, c, d, x[13], S21, 0xa9e3e905); /* 29 */
    STEP_G(d, a, b, c, x[ 2], S22, 0xfcefa3f8); /* 30 */
    STEP_G(c, d, a, b, x[ 7], S23, 0x676f02d9); /* 31 */
    STEP_G(b, c, d, a, x[12], S24, 0x8d2a4c8a); /* 32 */

    // Round 3
    STEP_H(a, b, c, d, x[ 5], S31, 0xfffa3942); /* 33 */
    STEP_H(d, a, b, c, x[ 8], S32, 0x8771f681); /* 34 */
    STEP_H(c, d, a, b, x[11], S33, 0x6d9d6122); /* 35 */
    STEP_H(b, c, d, a, x[14], S34, 0xfde5380c); /* 36 */
    STEP_H(a, b, c, d, x[ 1], S31, 0xa4beea44); /* 37 */
    STEP_H(d, a, b, c, x[ 4], S32, 0x4bdecfa9); /* 38 */
    STEP_H(c, d, a, b, x[ 7], S33, 0xf6bb4b60); /* 39 */
    STEP_H(b, c, d, a, x[10], S34, 0xbebfbc70); /* 40 */
    STEP_H(a, b, c, d, x[13], S31, 0x289b7ec6); /* 41 */
    STEP_H(d, a, b, c, x[ 0], S32, 0xeaa127fa); /* 42 */
    STEP_H(c, d, a, b, x[ 3], S33, 0xd4ef3085); /* 43 */
    STEP_H(b, c, d, a, x[ 6], S34, 0x04881d05); /* 44 */
    STEP_H(a, b, c, d, x[ 9], S31, 0xd9d4d039); /* 45 */
    STEP_H(d, a, b, c, x[12], S32, 0xe6db99e5); /* 46 */
    STEP_H(c, d, a, b, x[15], S33, 0x1fa27cf8); /* 47 */
    STEP_H(b, c, d, a, x[ 2], S34, 0xc4ac5665); /* 48 */

    // Round 4
    STEP_I(a, b, c, d, x[ 0], S41, 0xf4292244); /* 49 */
    STEP_I(d, a, b, c, x[ 7], S42, 0x432aff97); /* 50 */
    STEP_I(c, d, a, b, x[14], S43, 0xab9423a7); /* 51 */
    STEP_I(b, c, d, a, x[ 5], S44, 0xfc93a039); /* 52 */
    STEP_I(a, b, c, d, x[12], S41, 0x655b59c3); /* 53 */
    STEP_I(d, a, b, c, x[ 3], S42, 0x8f0ccc92); /* 54 */
    STEP_I(c, d, a, b, x[10], S43, 0xffeff47d); /* 55 */
    STEP_I(b, c, d, a, x[ 1], S44, 0x85845dd1); /* 56 */
    STEP_I(a, b, c, d, x[ 8], S41, 0x6fa87e4f); /* 57 */
    STEP_I(d, a, b, c, x[15], S42, 0xfe2ce6e0); /* 58 */
    STEP_I(c, d, a, b, x[ 6], S43, 0xa3014314); /* 59 */
    STEP_I(b, c, d, a, x[13], S44, 0x4e0811a1); /* 60 */
    STEP_I(a, b, c, d, x[ 4], S41, 0xf7537e82); /* 61 */
    STEP_I(d, a, b, c, x[11], S42, 0xbd3af235); /* 62 */
    STEP_I(c, d, a, b, x[ 2], S43, 0x2ad7d2bb); /* 63 */
    STEP_I(b, c, d, a, x[ 9], S44, 0xeb86d391); /* 64 */

    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;

    md5_explicit_bzero(x, sizeof(x));
}

void md5_update(struct md5_context * context, const uint8_t * input, const uint32_t length) {
    uint32_t index = (context->count[0] >> 3) & 0x3f;

    if ((context->count[0] += (length << 3)) < (length << 3)) {
        context->count[1]++;
    }
    context->count[1] += ((uint32_t)(length) >> 29);

    uint32_t i, part_length = 64 - index;

    if (length >= part_length) {
        memcpy(&context->buffer[index], input, part_length);
        md5_transform(context->state, context->buffer);

        for (i = part_length; i + 63 < length; i += 64) {
            md5_transform(context->state, &input[i]);
        }

        index = 0;
    } else {
        i = 0;
    }

    memcpy(&context->buffer[index], &input[i], length - i);
}

void md5_digest(uint8_t digest[16], struct md5_context * context) {
    uint8_t bits[8];
    md5_encode(bits, context->count, 8);

    uint32_t index = (context->count[0] >> 3) & 0x3f;
    uint32_t pad_length = index < 56 ? 56 - index : 120 - index;
    md5_update(context, k_md5_padding, pad_length);

    md5_update(context, bits, 8);
    md5_encode(digest, context->state, 16);

    md5_explicit_bzero(context, sizeof(struct md5_context));
}

#undef S44
#undef S43
#undef S42
#undef S41
#undef S34
#undef S33
#undef S32
#undef S31
#undef S24
#undef S23
#undef S22
#undef S21
#undef S14
#undef S13
#undef S12
#undef S11

#undef STEP_I
#undef STEP_H
#undef STEP_G
#undef STEP_F

#undef ROTATE_LEFT

#undef I
#undef H
#undef G
#undef F
