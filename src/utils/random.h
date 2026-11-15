//
// Created by Riley J. Theriault (she/her) on 11/11/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_RANDOM_H
#define ORANGERPCD_RANDOM_H

#include <stdint.h>
#include <stddef.h>

int generate_random_hex(char * buffer, size_t bytes, size_t buffer_size);
int generate_random_bytes(uint8_t * buffer, size_t bytes);

#endif //ORANGERPCD_RANDOM_H
