//
// Created by Riley J. Theriault (she/her) on 12/14/26.
// Email: rileyjtheriault@gmail.com
//

#include "base64.h"

#include "stdlib.h"

static const int8_t b64_decode_lut[256] = {
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 62, -1, -1, -1, 63,
    52, 53, 54, 55, 56, 57, 58, 59, 60, 61, -1, -1, -1,  0, -1, -1,
    -1,  0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14,
    15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, -1, -1, -1, -1, -1,
    -1, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40,
    41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1
};

static const char b64_encode_lut[64] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

int base64_decode(const char * in, const size_t in_len, uint8_t ** out, size_t * out_len) {
    if (in_len & 3) {
        return -1;
    }

    *out_len = (in_len / 4) * 3;
    if (in_len >= 1 && in[in_len - 1] == '=') (*out_len)--;
    if (in_len >= 2 && in[in_len - 2] == '=') (*out_len)--;
    uint8_t * buffer = malloc(*out_len + 1);
    if (buffer == NULL) {
        return -1;
    }

    size_t i = 0, j = 0;
    for (; i < in_len && j + 2 < *out_len; i += 4) {
        const int8_t a = b64_decode_lut[(uint8_t)in[i]];
        const int8_t b = b64_decode_lut[(uint8_t)in[i + 1]];
        const int8_t c = b64_decode_lut[(uint8_t)in[i + 2]];
        const int8_t d = b64_decode_lut[(uint8_t)in[i + 3]];
        if (a < 0 || b < 0 || c < 0 || d < 0) {
            free(buffer);
            return -1;
        }
        const uint32_t bytes = (a << 18) | (b << 12) | (c << 6) | d;
        buffer[j++] = (bytes >> 16) & 0xff;
        buffer[j++] = (bytes >> 8) & 0xff;
        buffer[j++] = bytes & 0xff;
    }

    if (i < in_len) {
        const int8_t a = b64_decode_lut[(uint8_t)in[i]];
        const int8_t b = b64_decode_lut[(uint8_t)in[i + 1]];
        const int8_t c = b64_decode_lut[(uint8_t)in[i + 2]];
        const int8_t d = b64_decode_lut[(uint8_t)in[i + 3]];
        if (a < 0 || b < 0 || c < 0 || d < 0) {
            free(buffer);
            return -1;
        }
        const uint32_t triple = ((uint8_t)(a) << 18) | ((uint8_t)(b) << 12) | ((uint8_t)(c) << 6) | (uint8_t)(d);
        if (j < *out_len) buffer[j++] = (triple >> 16) & 0xff;
        if (j < *out_len) buffer[j++] = (triple >> 8) & 0xff;
        if (j < *out_len) buffer[j++] = triple & 0xff;
    }

    buffer[*out_len] = '\0';
    *out = buffer;
    return 0;
}

int base64_encode(const uint8_t * in, const size_t in_len, char ** out, size_t * out_len) {
    *out_len = ((in_len + 2) / 3) * 4;
    char * buffer = malloc(*out_len + 1);
    if (buffer == NULL) {
        return -1;
    }

    size_t i = 0, j = 0;
    for (; i + 2 < in_len; i += 3) {
        const uint32_t triple = ((uint32_t)(in[i]) << 16) | ((uint32_t)(in[i + 1]) << 8) | (uint32_t)(in[i + 2]);
        buffer[j++] = b64_encode_lut[(triple >> 18) & 0x3f];
        buffer[j++] = b64_encode_lut[(triple >> 12) & 0x3f];
        buffer[j++] = b64_encode_lut[(triple >> 6) & 0x3f];
        buffer[j++] = b64_encode_lut[triple & 0x3f];
    }

    if (i < in_len) {
        const uint32_t a = (uint32_t)(in[i]);
        const uint32_t b = i + 1 < in_len ? (uint32_t)(in[i + 1]) : 0;
        const uint32_t triple = (a << 16) | (b << 8) | 0;
        buffer[j++] = b64_encode_lut[(triple >> 18) & 0x3f];
        buffer[j++] = b64_encode_lut[(triple >> 12) & 0x3f];
        buffer[j++] = b64_encode_lut[(triple >> 6) & 0x3f];
        if (in_len - i == 1) {
            buffer[*out_len - 1] = '=';
            buffer[*out_len - 2] = '=';
        } else {
            buffer[*out_len - 1] = '=';
        }
    }

    buffer[*out_len] = '\0';
    *out = buffer;
    return 0;
}