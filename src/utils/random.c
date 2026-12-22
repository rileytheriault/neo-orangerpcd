//
// Created by Riley J. Theriault (she/her) on 11/11/26.
// Email: rileyjtheriault@gmail.com
//

#include "../../include/utils/random.h"

#include <stdlib.h>

#include "../../include/crypto/sha256.h"
#include "internal.h"

int generate_random_hex(char * buffer, const size_t bytes, const size_t buffer_size) {
    if (buffer == NULL) {
        ERROR("generate_random_hex: Buffer is null!\n");
        return -1;
    }

    if (buffer_size <= bytes * 2) {
        ERROR("generate_random_hex: Buffer too small!\n");
        return -1;
    }

    uint8_t * temp_buffer = calloc(1, bytes);
    if (temp_buffer == NULL) {
        ERROR("generate_random_hex: Failed to allocate temporary buffer!\n");
        return -1;
    }

    FILE * urandom = fopen("/dev/urandom", "r");
    if (urandom == NULL) {
        ERROR("generate_random_hex: Failed to open /dev/urandom!\n");

        free(temp_buffer);

        return -1;
    }

    if (fread(temp_buffer, 1, bytes, urandom) != bytes) {
        ERROR("generate_random_hex: Failed to read from /dev/urandom!\n");

        fclose(urandom);
        free(temp_buffer);

        return -1;
    }

    fclose(urandom);

    for (uint32_t i = 0; i < bytes; ++i) {
        snprintf(buffer + (i << 1), 3, "%02x", temp_buffer[i]);
    }
    buffer[bytes << 1] = '\0';

    sha256_explicit_bzero(temp_buffer, bytes);
    free(temp_buffer);

    return 0;
}

int generate_random_bytes(uint8_t * buffer, const size_t bytes) {
    if (buffer == NULL) {
        ERROR("generate_random_bytes: Buffer is null!\n");
        return -1;
    }

    FILE * urandom = fopen("/dev/urandom", "r");
    if (urandom == NULL) {
        ERROR("generate_random_bytes: Failed to open /dev/urandom!\n");
        return -1;
    }

    if (fread(buffer, 1, bytes, urandom) != bytes) {
        ERROR("generate_random_hex: Failed to read from /dev/urandom!\n");

        fclose(urandom);

        return -1;
    }

    fclose(urandom);

    return 0;
}