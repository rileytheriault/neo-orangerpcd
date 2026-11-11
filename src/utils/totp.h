//
// Created by Riley J. Theriault (she/her) on 11/11/26.
// Email: rileyjtheriault@gmail.com
// Code based off the RFC 6238 specification
//

#ifndef ORANGERPCD_TOTP_H
#define ORANGERPCD_TOTP_H

#include <stdint.h>
#include <stddef.h>

int totp_base32_to_bytes(const char * encoded, uint8_t * result, size_t * result_size);

int totp_generate_hmac_sha1(const void * key, uint32_t key_length, uint64_t time_step, size_t digits, char * out_totp, size_t out_totp_buf_size);

#endif //ORANGERPCD_TOTP_H
