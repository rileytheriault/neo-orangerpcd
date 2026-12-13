//
// Created by Riley J. Theriault (she/her) on 11/11/26.
// Email: rileyjtheriault@gmail.com
// Code based off the RFC 6238 specification
//

#include "totp.h"

#include <time.h>
#include <stdio.h>
#include <string.h>

#include "hmac_sha1.h"

static const uint32_t digits_power[9] = {
    1, 10, 100, 1000, 10000, 100000, 1000000, 10000000, 100000000
};

static void totp_encode_counter(uint8_t * output, const uint64_t input) {
    output[0] = (uint8_t)((input >> 56) & 0xff);
    output[1] = (uint8_t)((input >> 48) & 0xff);
    output[2] = (uint8_t)((input >> 40) & 0xff);
    output[3] = (uint8_t)((input >> 32) & 0xff);
    output[4] = (uint8_t)((input >> 24) & 0xff);
    output[5] = (uint8_t)((input >> 16) & 0xff);
    output[6] = (uint8_t)((input >> 8) & 0xff);
    output[7] = (uint8_t)(input & 0xff);
}

int totp_base32_to_bytes(const char * encoded, uint8_t * result, size_t * result_size) {
    const size_t input_length = strlen(encoded);
    const size_t result_buf_size = *result_size;
    size_t out_len = 0;

    uint32_t buffer = 0;
    int bits_left = 0;

    for (size_t i = 0; i < input_length; ++i) {
        const char c = encoded[i];

        if (c == '=') {
            break;
        }

        if (c == ' ') {
            continue;
        }

        int val = -1;
        if (c >= 'A' && c <= 'Z') {
            val = c - 'A';
        } else if (c >= 'a' && c <= 'z') {
            val = c - 'a';
        } else if (c >= '2' && c <= '7') {
            val = c - '2' + 26;
        } else {
            return -1;
        }

        buffer = (buffer << 5) | val;
        bits_left += 5;

        if (bits_left >= 8) {
            bits_left -= 8;
            if (out_len >= result_buf_size) {
                return -1;
            }
            result[out_len++] = (uint8_t)(buffer >> bits_left);
        }
    }

    *result_size = out_len;
    return 0;
}

int totp_generate_hmac_sha1(const void * key, const uint32_t key_length, const uint64_t time_step, const size_t digits, char * out_totp, const size_t out_totp_buf_size) {
    if (digits > 8) {
        return -1;
    }

    const time_t current_timestamp = time(NULL);
    const uint64_t counter = (uint64_t)(current_timestamp) / time_step;

    uint8_t counter_message[8];
    totp_encode_counter(counter_message, counter);

    struct hmac_sha1_context context;
    hmac_sha1_init(&context, key, key_length);
    hmac_sha1_update(&context, counter_message, sizeof(counter_message));

    uint8_t digest[SHA1_HASH_SIZE];
    hmac_sha1_digest(&context, digest);

    const uint8_t offset = digest[SHA1_HASH_SIZE - 1] & 0xf;

    const uint32_t output = (((uint32_t)(digest[offset] & 0x7f) << 24) | ((uint32_t)(digest[offset + 1]) << 16) |
                            ((uint32_t)(digest[offset + 2]) << 8) | ((uint32_t)(digest[offset + 3])));

    const uint32_t otp = output % digits_power[digits];

    const int snprintf_ret = snprintf(out_totp, out_totp_buf_size, "%0*u", (int)(digits), otp);

    if (snprintf_ret < 0 || snprintf_ret >= out_totp_buf_size) {
        return -1;
    }

    return 0;
}