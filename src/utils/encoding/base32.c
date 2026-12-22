//
// Created by Riley J. Theriault (she/her) on 12/15/26.
// Email: rileyjtheriault@gmail.com
//

#include "../../../include/utils/encoding/base32.h"

#include <stdlib.h>
#include <string.h>

static const int8_t b32_decode_lut[256] = {
    /* 0x00 - 0x0f */ -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    /* 0x10 - 0x1f */ -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    /* 0x20 - 0x2f */ -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    /* 0x30 - 0x3f */ -1, -1, 26, 27, 28, 29, 30, 31, -1, -1, -1, -1, -1,  0, -1, -1,
    /* 0x40 - 0x4f */ -1,  0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14,
    /* 0x50 - 0x5f */ 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, -1, -1, -1, -1, -1,
    /* 0x60 - 0x6f */ -1,  0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14,
    /* 0x70 - 0x7f */ 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, -1, -1, -1, -1, -1,
    /* 0x80 - 0x8f */ -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    /* 0x90 - 0x9f */ -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    /* 0xa0 - 0xaf */ -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    /* 0xb0 - 0xbf */ -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    /* 0xc0 - 0xcf */ -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    /* 0xd0 - 0xdf */ -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    /* 0xe0 - 0xef */ -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    /* 0xf0 - 0xff */ -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1
};

static const char b32_encode_lut[32] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";
static const char b32_padding[6] = "======";

static const int8_t b32_padding_lut[] = {
    0, 1, -1, 2, 3, -1, 4
};

static const int8_t b32_mod8_len_lut[] = {
    0, -1, 4, -1, 3, 2, -1, 1
};

int base32_decode(const char * in, const size_t in_len, uint8_t ** out, size_t * out_len) {
    if (in_len == 0) {
        return -1;
    }

    size_t pad_chars = 0;
    for (; pad_chars < in_len && in[in_len - pad_chars - 1] == '='; ++pad_chars) {

    }
    if (pad_chars > 6) {
        return -1;
    }
    int8_t padding = b32_padding_lut[pad_chars];
    if (padding < 0) {
        return -1;
    }
    const int8_t len_mod8 = in_len & 7;
    if (len_mod8) {
        if (padding != 0) {
            return -1;
        }
        padding = b32_mod8_len_lut[len_mod8];
    }

    const size_t read_chars = in_len - pad_chars;
    *out_len = read_chars * 5 / 8;
    uint8_t * buffer = malloc(*out_len + 1);
    if (buffer == NULL) {
        return -1;
    }

    size_t i = 0, j = 0;
    for (; i + 7 < read_chars; i += 8, j += 5) {
        const int8_t a = b32_decode_lut[(uint8_t)(in[i])];
        const int8_t b = b32_decode_lut[(uint8_t)(in[i + 1])];
        const int8_t c = b32_decode_lut[(uint8_t)(in[i + 2])];
        const int8_t d = b32_decode_lut[(uint8_t)(in[i + 3])];
        const int8_t e = b32_decode_lut[(uint8_t)(in[i + 4])];
        const int8_t f = b32_decode_lut[(uint8_t)(in[i + 5])];
        const int8_t g = b32_decode_lut[(uint8_t)(in[i + 6])];
        const int8_t h = b32_decode_lut[(uint8_t)(in[i + 7])];
        if (a < 0 || b < 0 || c < 0 || d < 0 || e < 0 || f < 0 || g < 0 || h < 0) {
            free(buffer);
            return -1;
        }
        const uint64_t quintuple = ((uint64_t)(a) << 35) | ((uint64_t)(b) << 30) |
                                   ((uint64_t)(c) << 25) | ((uint64_t)(d) << 20) |
                                   ((uint64_t)(e) << 15) | ((uint64_t)(f) << 10) |
                                   ((uint64_t)(g) << 5) | (uint64_t)(h);
        buffer[j] = (uint8_t)((quintuple >> 32) & 0xff);
        buffer[j + 1] = (uint8_t)((quintuple >> 24) & 0xff);
        buffer[j + 2] = (uint8_t)((quintuple >> 16) & 0xff);
        buffer[j + 3] = (uint8_t)((quintuple >> 8) & 0xff);
        buffer[j + 4] = (uint8_t)(quintuple & 0xff);
    }

    switch (padding) {
        case 1: {
            const int8_t a = b32_decode_lut[(uint8_t)(in[i])];
            const int8_t b = b32_decode_lut[(uint8_t)(in[i + 1])];
            const int8_t c = b32_decode_lut[(uint8_t)(in[i + 2])];
            const int8_t d = b32_decode_lut[(uint8_t)(in[i + 3])];
            const int8_t e = b32_decode_lut[(uint8_t)(in[i + 4])];
            const int8_t f = b32_decode_lut[(uint8_t)(in[i + 5])];
            const int8_t g = b32_decode_lut[(uint8_t)(in[i + 6])];
            if (a < 0 || b < 0 || c < 0 || d < 0 || e < 0 || f < 0 || g < 0) {
                free(buffer);
                return -1;
            }
            const uint32_t quintuple = ((uint32_t)(a) << 27) | ((uint32_t)(b) << 22) |
                                       ((uint32_t)(c) << 17) | ((uint32_t)(d) << 12) |
                                       ((uint32_t)(e) << 7) | ((uint32_t)(f) << 2) |
                                       ((uint32_t)(g) >> 3);
            buffer[j] = (uint8_t)((quintuple >> 24) & 0xff);
            buffer[j + 1] = (uint8_t)((quintuple >> 16) & 0xff);
            buffer[j + 2] = (uint8_t)((quintuple >> 8) & 0xff);
            buffer[j + 3] = (uint8_t)(quintuple & 0xff);
            break;
        }
        case 2: {
            const int8_t a = b32_decode_lut[(uint8_t)(in[i])];
            const int8_t b = b32_decode_lut[(uint8_t)(in[i + 1])];
            const int8_t c = b32_decode_lut[(uint8_t)(in[i + 2])];
            const int8_t d = b32_decode_lut[(uint8_t)(in[i + 3])];
            const int8_t e = b32_decode_lut[(uint8_t)(in[i + 4])];
            if (a < 0 || b < 0 || c < 0 || d < 0 || e < 0) {
                free(buffer);
                return -1;
            }
            const uint32_t quintuple = ((uint32_t)(a) << 19) | ((uint32_t)(b) << 14) |
                                       ((uint32_t)(c) << 9) | ((uint32_t)(d) << 4) |
                                       ((uint32_t)(e) >> 1);
            buffer[j] = (uint8_t)((quintuple >> 16) & 0xff);
            buffer[j + 1] = (uint8_t)((quintuple >> 8) & 0xff);
            buffer[j + 2] = (uint8_t)(quintuple & 0xff);
            break;
        }
        case 3: {
            const int8_t a = b32_decode_lut[(uint8_t)(in[i])];
            const int8_t b = b32_decode_lut[(uint8_t)(in[i + 1])];
            const int8_t c = b32_decode_lut[(uint8_t)(in[i + 2])];
            const int8_t d = b32_decode_lut[(uint8_t)(in[i + 3])];
            if (a < 0 || b < 0 || c < 0 || d < 0) {
                free(buffer);
                return -1;
            }
            const uint32_t quintuple = ((uint32_t)(a) << 11) | ((uint32_t)(b) << 6) |
                                       ((uint32_t)(c) << 1) | ((uint32_t)(d) >> 4);
            buffer[j] = (uint8_t)((quintuple >> 8) & 0xff);
            buffer[j + 1] = (uint8_t)(quintuple & 0xff);
            break;
        }
        case 4: {
            const int8_t a = b32_decode_lut[(uint8_t)(in[i])];
            const int8_t b = b32_decode_lut[(uint8_t)(in[i + 1])];
            if (a < 0 || b < 0) {
                free(buffer);
                return -1;
            }
            const uint64_t quintuple = ((uint64_t)(a) << 3) | ((uint64_t)(b) >> 2);
            buffer[j] = (uint8_t)(quintuple & 0xff);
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

int base32_encode(const uint8_t * in, const size_t in_len, char ** out, size_t * out_len) {
    if (in_len == 0) {
        return -1;
    }

    *out_len = (in_len + 4) / 5 * 8;
    char * buffer = malloc(*out_len + 1);
    if (buffer == NULL) {
        return -1;
    }

    size_t i = 0, j = 0;
    for (; i + 4 < in_len; i += 5, j += 8) {
        const uint64_t quintuple = ((uint64_t)(in[i]) << 32) | ((uint64_t)(in[i + 1]) << 24) |
                                   ((uint64_t)(in[i + 2]) << 16) | ((uint64_t)(in[i + 3]) << 8) |
                                   (uint64_t)(in[i + 4]);
        buffer[j] = b32_encode_lut[(quintuple >> 35) & 0x1f];
        buffer[j + 1] = b32_encode_lut[(quintuple >> 30) & 0x1f];
        buffer[j + 2] = b32_encode_lut[(quintuple >> 25) & 0x1f];
        buffer[j + 3] = b32_encode_lut[(quintuple >> 20) & 0x1f];
        buffer[j + 4] = b32_encode_lut[(quintuple >> 15) & 0x1f];
        buffer[j + 5] = b32_encode_lut[(quintuple >> 10) & 0x1f];
        buffer[j + 6] = b32_encode_lut[(quintuple >> 5) & 0x1f];
        buffer[j + 7] = b32_encode_lut[quintuple & 0x1f];
    }

    switch (in_len - i) {
        case 1: {
            const uint32_t quintuple = (uint32_t)(in[i]);
            buffer[j] = b32_encode_lut[(quintuple >> 3) & 0x1f];
            buffer[j + 1] = b32_encode_lut[(quintuple << 2) & 0x1f];
            memcpy(buffer + j + 2, b32_padding, 6);
            break;
        }
        case 2: {
            const uint32_t quintuple = ((uint32_t)(in[i]) << 8) | (uint32_t)(in[i + 1]);
            buffer[j] = b32_encode_lut[(quintuple >> 11) & 0x1f];
            buffer[j + 1] = b32_encode_lut[(quintuple >> 6) & 0x1f];
            buffer[j + 2] = b32_encode_lut[(quintuple >> 1) & 0x1f];
            buffer[j + 3] = b32_encode_lut[(quintuple << 4) & 0x1f];
            memcpy(buffer + j + 4, b32_padding, 4);
            break;
        }
        case 3: {
            const uint32_t quintuple = ((uint32_t)(in[i]) << 16) | ((uint32_t)(in[i + 1]) << 8) |
                                       (uint32_t)(in[i + 2]);
            buffer[j] = b32_encode_lut[(quintuple >> 19) & 0x1f];
            buffer[j + 1] = b32_encode_lut[(quintuple >> 14) & 0x1f];
            buffer[j + 2] = b32_encode_lut[(quintuple >> 9) & 0x1f];
            buffer[j + 3] = b32_encode_lut[(quintuple >> 4) & 0x1f];
            buffer[j + 4] = b32_encode_lut[(quintuple << 1) & 0x1f];
            memcpy(buffer + j + 5, b32_padding, 3);
            break;
        }
        case 4: {
            const uint32_t quintuple = ((uint32_t)(in[i]) << 24) | ((uint32_t)(in[i + 1]) << 16) |
                ((uint32_t)(in[i + 2]) << 8) | (uint32_t)(in[i + 3]);
            buffer[j] = b32_encode_lut[(quintuple >> 27) & 0x1f];
            buffer[j + 1] = b32_encode_lut[(quintuple >> 22) & 0x1f];
            buffer[j + 2] = b32_encode_lut[(quintuple >> 17) & 0x1f];
            buffer[j + 3] = b32_encode_lut[(quintuple >> 12) & 0x1f];
            buffer[j + 4] = b32_encode_lut[(quintuple >> 7) & 0x1f];
            buffer[j + 5] = b32_encode_lut[(quintuple >> 2) & 0x1f];
            buffer[j + 6] = b32_encode_lut[(quintuple << 3) & 0x1f];
            buffer[j + 7] = '=';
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