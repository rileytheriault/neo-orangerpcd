//
// Created by Riley J. Theriault (she/her) on 12/15/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_BASE32_H
#define ORANGERPCD_BASE32_H

#include <stddef.h>
#include <stdint.h>

int base32_decode(const char * in, size_t in_len, uint8_t ** out, size_t * out_len);
int base32_encode(const uint8_t * in, size_t in_len, char ** out, size_t * out_len);

#endif //ORANGERPCD_BASE32_H
