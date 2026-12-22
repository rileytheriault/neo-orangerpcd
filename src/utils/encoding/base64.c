//
// Created by Riley J. Theriault (she/her) on 12/14/26.
// Email: rileyjtheriault@gmail.com
//

#include "utils/encoding/base64.h"

#include <stdlib.h>
#include <string.h>

static const int8_t b64_decode_lut[256] = {
    /* 0x00 - 0x0f */ -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    /* 0x10 - 0x1f */ -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    /* 0x20 - 0x2f */ -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 62, -1, -1, -1, 63,
    /* 0x30 - 0x3f */ 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, -1, -1, -1, -1, -1, -1,
    /* 0x40 - 0x4f */ -1,  0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14,
    /* 0x50 - 0x5f */ 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, -1, -1, -1, -1, -1,
    /* 0x60 - 0x6f */ -1, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40,
    /* 0x70 - 0x7f */ 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, -1, -1, -1, -1, -1,
    /* 0x80 - 0x8f */ -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    /* 0x90 - 0x9f */ -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    /* 0xa0 - 0xaf */ -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    /* 0xb0 - 0xbf */ -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    /* 0xc0 - 0xcf */ -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    /* 0xd0 - 0xdf */ -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    /* 0xe0 - 0xef */ -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    /* 0xf0 - 0xff */ -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1
};

static const char b64_encode_lut[64] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

int base64_decode(const char * in, const size_t in_len, uint8_t ** out, size_t * out_len) {
    if (in_len & 3 || in_len < 4) {
        return -1;
    }

    const size_t pad_chars = in[in_len - 1] == '=' ? (in[in_len - 2] == '=' ? 2 : 1) : 0;
    *out_len = ((in_len / 4) * 3) - pad_chars;
    uint8_t * buffer = malloc(*out_len + 1);
    if (buffer == NULL) {
        return -1;
    }

    const size_t read_chars = in_len - pad_chars;
    size_t i = 0, j = 0;
    for (; i + 3 < read_chars; i += 4, j += 3) {
        const int8_t a = b64_decode_lut[(uint8_t)(in[i])];
        const int8_t b = b64_decode_lut[(uint8_t)(in[i + 1])];
        const int8_t c = b64_decode_lut[(uint8_t)(in[i + 2])];
        const int8_t d = b64_decode_lut[(uint8_t)(in[i + 3])];
        if (a < 0 || b < 0 || c < 0 || d < 0) {
            free(buffer);
            return -1;
        }
        const uint32_t triple = ((uint32_t)(a) << 18) | ((uint32_t)(b) << 12) |
                               ((uint32_t)(c) << 6) | (uint32_t)(d);
        buffer[j] = (uint8_t)((triple >> 16) & 0xff);
        buffer[j + 1] = (uint8_t)((triple >> 8) & 0xff);
        buffer[j + 2] = (uint8_t)(triple & 0xff);
    }

    switch (pad_chars) {
        case 1: {
            const int8_t a = b64_decode_lut[(uint8_t)(in[i])];
            const int8_t b = b64_decode_lut[(uint8_t)(in[i + 1])];
            const int8_t c = b64_decode_lut[(uint8_t)(in[i + 2])];
            if (a < 0 || b < 0 || c < 0) {
                free(buffer);
                return -1;
            }
            const uint32_t triple = ((uint32_t)(a) << 10) | ((uint32_t)(b) << 4) |
                                    ((uint32_t)(c) >> 2);
            buffer[j] = (uint8_t)((triple >> 8) & 0xff);
            buffer[j + 1] = (uint8_t)(triple & 0xff);
            break;
        }
        case 2: {
            const int8_t a = b64_decode_lut[(uint8_t)(in[i])];
            const int8_t b = b64_decode_lut[(uint8_t)(in[i + 1])];
            if (a < 0 || b < 0) {
                free(buffer);
                return -1;
            }
            const uint32_t triple = ((uint32_t)(a) << 2) | ((uint32_t)(b) >> 4);
            buffer[j] = (uint8_t)(triple & 0xff);
            break;
        }
        default: {
            break;
        }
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
    for (; i + 2 < in_len; i += 3, j += 4) {
        const uint32_t triple = ((uint32_t)(in[i]) << 16) | ((uint32_t)(in[i + 1]) << 8) | (uint32_t)(in[i + 2]);
        buffer[j] = b64_encode_lut[(triple >> 18) & 0x3f];
        buffer[j + 1] = b64_encode_lut[(triple >> 12) & 0x3f];
        buffer[j + 2] = b64_encode_lut[(triple >> 6) & 0x3f];
        buffer[j + 3] = b64_encode_lut[triple & 0x3f];
    }

    switch (in_len - i) {
        case 1: {
            const uint32_t triple = (uint32_t)(in[i]);
            buffer[j] = b64_encode_lut[(triple >> 2) & 0x3f];
            buffer[j + 1] = b64_encode_lut[(triple << 4) & 0x3f];
            const char padding[] = "==";
            memcpy(buffer + j + 2, padding, sizeof(padding) - 1);
            break;
        }
        case 2: {
            const uint32_t triple = ((uint32_t)(in[i]) << 8) | (uint32_t)(in[i + 1]);
            buffer[j] = b64_encode_lut[(triple >> 10) & 0x3f];
            buffer[j + 1] = b64_encode_lut[(triple >> 4) & 0x3f];
            buffer[j + 2] = b64_encode_lut[(triple << 2) & 0x3f];
            buffer[j + 3] = '=';
            break;
        }
        default: {
            break;
        }
    }

    buffer[*out_len] = '\0';
    *out = buffer;
    return 0;
}