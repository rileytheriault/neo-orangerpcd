//
// Created by Riley J. Theriault (she/her) on 11/20/26.
// Email: rileyjtheriault@gmail.com
//

#include "blobpack/orange_blob.h"

#include <stdlib.h>
#include <string.h>

int orange_blob_init(struct orange_blob * blob, const size_t size) {
    blob->buf_size = size > 512 ? size : 512;
    blob->buffer = calloc(1, blob->buf_size);
    if (blob->buffer == NULL) {
        return -1;
    }
    orange_blob_field_init(orange_blob_head(blob), ORANGE_BLOB_FIELD_HEAD, 0, 1);
    return 0;
}

void orange_blob_free(struct orange_blob * blob) {
    memset(blob->buffer, 0x00, blob->buf_size);
    __asm__ __volatile__ ("" : : "r"(blob->buffer) : "memory");
    free(blob->buffer);
    blob->buffer = NULL;
    blob->buf_size = 0;
}

void orange_blob_reset(const struct orange_blob * blob) {
    memset(blob->buffer, 0x00, blob->buf_size);
    __asm__ __volatile__ ("" : : "r"(blob->buffer) : "memory");
    orange_blob_field_init(orange_blob_head(blob), ORANGE_BLOB_FIELD_HEAD, 0, 1);
}

int orange_blob_resize(struct orange_blob * blob, const size_t new_size) {
    if (new_size < blob->buf_size) {
        return -1;
    }

    char * new_buffer = realloc(blob->buffer, new_size);
    if (new_buffer == NULL) {
        return -1;
    }
    blob->buffer = new_buffer;

    memset(blob->buffer + blob->buf_size, 0x00, new_size - blob->buf_size);
    blob->buf_size = new_size;

    return 0;
}

static struct orange_blob_field * orange_blob_new_field(struct orange_blob * blob, const uint8_t type, const uint32_t length, const uint8_t flag) {
    if (length > ORANGE_BLOB_FIELD_MAX_LENGTH) {
        return NULL;
    }

    const uint32_t raw_length = length + sizeof(struct orange_blob_field);
    const uint32_t padded_length = (raw_length + ORANGE_BLOB_FIELD_ALIGN - 1u) & ~(ORANGE_BLOB_FIELD_ALIGN - 1u);

    struct orange_blob_field * head = orange_blob_head(blob);
    const uint32_t data_length = orange_blob_field_data_length(head);
    const uint64_t new_data_length = data_length + padded_length;

    if (new_data_length > ORANGE_BLOB_MAX_SIZE) {
        return NULL;
    }

    const size_t current_length = data_length + sizeof(struct orange_blob_field);
    const size_t new_length = current_length + padded_length;

    if (blob->buf_size < new_length) {
        if (orange_blob_resize(blob, new_length << 1) != 0) {
            return NULL;
        }
        head = orange_blob_head(blob);
    }

    struct orange_blob_field * field = (struct orange_blob_field *)((uint8_t *)(blob->buffer) + current_length);
    orange_blob_field_init(field, type, length, flag);

    head->meta = (head->meta & ~ORANGE_BLOB_FIELD_LENGTH_MASK) | (new_data_length & ORANGE_BLOB_FIELD_LENGTH_MASK);

    return field;
}

struct orange_blob_field * orange_blob_put(struct orange_blob * blob, const void * data, const uint8_t type, const uint32_t length, const uint8_t flag) {
    struct orange_blob_field * field = orange_blob_new_field(blob, type, length, flag);

    if (data != NULL && field != NULL) {
        memcpy(field->data, data, length);
    }

    return field;
}

struct orange_blob_field * orange_blob_put_field(struct orange_blob * blob, const struct orange_blob_field * field) {
    const size_t padded_length = orange_blob_field_padded_length(field);

    struct orange_blob_field * head = orange_blob_head(blob);
    const uint32_t data_length = orange_blob_field_data_length(head);
    const uint64_t new_data_length = data_length + padded_length;

    if (new_data_length > ORANGE_BLOB_MAX_SIZE) {
        return NULL;
    }

    const size_t current_length = data_length + sizeof(struct orange_blob_field);
    const size_t new_length = current_length + padded_length;

    if (blob->buf_size < new_length) {
        if (orange_blob_resize(blob, new_length << 1) != 0) {
            return NULL;
        }
        head = orange_blob_head(blob);
    }

    struct orange_blob_field * new_field = (struct orange_blob_field *)((uint8_t *)(blob->buffer) + current_length);
    new_field->meta = field->meta;
    memcpy(new_field->data, field->data, orange_blob_field_data_length(field));

    head->meta = (head->meta & ~ORANGE_BLOB_FIELD_LENGTH_MASK) | (new_data_length & ORANGE_BLOB_FIELD_LENGTH_MASK);

    return new_field;
}

