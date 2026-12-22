//
// Created by Riley J. Theriault (she/her) on 12/14/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_UTILS_BASE64_H
#define ORANGERPCD_UTILS_BASE64_H

#include <stddef.h>
#include <stdint.h>

int base64_decode(const char * in, size_t in_len, uint8_t ** out, size_t * out_len);
int base64_encode(const uint8_t * in, size_t in_len, char ** out, size_t * out_len);

#endif //ORANGERPCD_UTILS_BASE64_H
