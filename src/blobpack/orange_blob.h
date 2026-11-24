//
// Created by Riley J. Theriault (she/her) on 11/20/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_ORANGE_BLOB_H
#define ORANGERPCD_ORANGE_BLOB_H

#include <float.h>
#include <string.h>

#include "orange_blob_field.h"

#define ORANGE_BLOB_MAX_SIZE 0x800000

struct orange_blob {
    void * buffer;
    size_t buf_size;
};

typedef uint32_t orange_blob_offset_t;
#define ORANGE_BLOB_INVALID_OFFSET 0xffffffff

int orange_blob_init(struct orange_blob * blob, size_t size);
void orange_blob_free(struct orange_blob * blob);

void orange_blob_reset(const struct orange_blob * blob);
int orange_blob_resize(struct orange_blob * blob, size_t new_size);

static struct orange_blob_field * orange_blob_head(const struct orange_blob * blob) {
    return (struct orange_blob_field *)(blob->buffer);
}

static orange_blob_offset_t orange_blob_field_to_offset(const struct orange_blob * blob, const struct orange_blob_field * field) {
    return (orange_blob_offset_t)((const uint8_t *)(field) - (const uint8_t *)(blob->buffer));
}

static struct orange_blob_field * orange_blob_offset_to_field(const struct orange_blob * blob, const orange_blob_offset_t offset) {
    return (struct orange_blob_field *)((const uint8_t *)(blob->buffer) + offset);
}

struct orange_blob_field * orange_blob_put(struct orange_blob * blob, const void * data, uint8_t type, uint32_t length, uint8_t flag);

struct orange_blob_field * orange_blob_put_field(struct orange_blob * blob, const struct orange_blob_field * field);

static struct orange_blob_field * orange_blob_put_string(struct orange_blob * blob, const char * string) {
    return orange_blob_put(blob, string, ORANGE_BLOB_FIELD_STRING, strlen(string) + 1, 0);
}

static struct orange_blob_field * orange_blob_put_string_section(struct orange_blob * blob, const char * start, const char * end) {
    const size_t length = end - start;
    struct orange_blob_field * field = orange_blob_put(blob, NULL, ORANGE_BLOB_FIELD_STRING, length + 1, 0);
    if (field != NULL) {
        memcpy(field->data, start, length);
    }
    return field;
}

static struct orange_blob_field * orange_blob_put_bool(struct orange_blob * blob, const bool val) {
    return orange_blob_put(blob, &val, ORANGE_BLOB_FIELD_BOOL, sizeof(bool), 0);
}

static struct orange_blob_field * orange_blob_put_null(struct orange_blob * blob) {
    return orange_blob_put(blob, NULL, ORANGE_BLOB_FIELD_NULL, sizeof(uint8_t), 0);
}

static orange_blob_offset_t orange_blob_open_array(struct orange_blob * blob) {
    const struct orange_blob_field * array = orange_blob_put(blob, NULL, ORANGE_BLOB_FIELD_ARRAY, 0, 0);
    return array != NULL ? orange_blob_field_to_offset(blob, array) : ORANGE_BLOB_INVALID_OFFSET;
}

static void orange_blob_close_array(const struct orange_blob * blob, const orange_blob_offset_t offset) {
    const uint32_t blob_size = orange_blob_field_raw_length(orange_blob_head(blob));
    if (blob_size < offset + sizeof(struct orange_blob_field)) {
        return;
    }
    struct orange_blob_field * array = orange_blob_offset_to_field(blob, offset);
    if (orange_blob_field_flag(array)) {
        return;
    }
    const uint32_t length = blob_size - offset - sizeof(struct orange_blob_field);
    orange_blob_field_init(array, ORANGE_BLOB_FIELD_ARRAY, length, 1);
}

static orange_blob_offset_t orange_blob_open_table(struct orange_blob * blob) {
    const struct orange_blob_field * table = orange_blob_put(blob, NULL, ORANGE_BLOB_FIELD_ARRAY, 0, 0);
    return table != NULL ? orange_blob_field_to_offset(blob, table) : ORANGE_BLOB_INVALID_OFFSET;
}

static void orange_blob_close_table(const struct orange_blob * blob, const orange_blob_offset_t offset) {
    const uint32_t blob_size = orange_blob_field_raw_length(orange_blob_head(blob));
    if (blob_size < offset + sizeof(struct orange_blob_field)) {
        return;
    }
    struct orange_blob_field * table = orange_blob_offset_to_field(blob, offset);
    if (orange_blob_field_flag(table)) {
        return;
    }
    const uint32_t length = blob_size - offset - sizeof(struct orange_blob_field);
    orange_blob_field_init(table, ORANGE_BLOB_FIELD_TABLE, length, 1);
}

static struct orange_blob_field * orange_blob_put_i8(struct orange_blob * blob, const int8_t val) {
    return orange_blob_put(blob, &val, ORANGE_BLOB_FIELD_INT8, sizeof(int8_t), 0);
}

static struct orange_blob_field * orange_blob_put_u8(struct orange_blob * blob, const uint8_t val) {
    return orange_blob_put(blob, &val, ORANGE_BLOB_FIELD_INT8, sizeof(uint8_t), 1);
}

static struct orange_blob_field * orange_blob_put_i16(struct orange_blob * blob, const int16_t val) {
    return orange_blob_put(blob, &val, ORANGE_BLOB_FIELD_INT16, sizeof(int16_t), 0);
}

static struct orange_blob_field * orange_blob_put_u16(struct orange_blob * blob, const uint16_t val) {
    return orange_blob_put(blob, &val, ORANGE_BLOB_FIELD_INT16, sizeof(uint16_t), 1);
}

static struct orange_blob_field * orange_blob_put_i32(struct orange_blob * blob, const int32_t val) {
    return orange_blob_put(blob, &val, ORANGE_BLOB_FIELD_INT32, sizeof(int32_t), 0);
}

static struct orange_blob_field * orange_blob_put_u32(struct orange_blob * blob, const uint32_t val) {
    return orange_blob_put(blob, &val, ORANGE_BLOB_FIELD_INT32, sizeof(uint32_t), 1);
}

static struct orange_blob_field * orange_blob_put_i64(struct orange_blob * blob, const int64_t val) {
    return orange_blob_put(blob, &val, ORANGE_BLOB_FIELD_INT64, sizeof(int64_t), 0);
}

static struct orange_blob_field * orange_blob_put_u64(struct orange_blob * blob, const uint64_t val) {
    return orange_blob_put(blob, &val, ORANGE_BLOB_FIELD_INT64, sizeof(uint64_t), 1);
}

static struct orange_blob_field * orange_blob_put_int(struct orange_blob * blob, const int64_t val) {
    if (val >= INT8_MIN && val <= INT8_MAX) {
        return orange_blob_put(blob, &val, ORANGE_BLOB_FIELD_INT8, sizeof(int8_t), 0);
    }
    if (val >= INT16_MIN && val <= INT16_MAX) {
        return orange_blob_put(blob, &val, ORANGE_BLOB_FIELD_INT16, sizeof(int16_t), 0);
    }
    if (val >= INT32_MIN && val <= INT32_MAX) {
        return orange_blob_put(blob, &val, ORANGE_BLOB_FIELD_INT32, sizeof(int32_t), 0);
    }
    return orange_blob_put(blob, &val, ORANGE_BLOB_FIELD_INT64, sizeof(int64_t), 0);
}

static struct orange_blob_field * orange_blob_put_uint(struct orange_blob * blob, const uint64_t val) {
    if (val <= UINT8_MAX) {
        return orange_blob_put(blob, &val, ORANGE_BLOB_FIELD_INT8, sizeof(uint8_t), 1);
    }
    if (val <= UINT16_MAX) {
        return orange_blob_put(blob, &val, ORANGE_BLOB_FIELD_INT16, sizeof(uint16_t), 1);
    }
    if (val <= UINT32_MAX) {
        return orange_blob_put(blob, &val, ORANGE_BLOB_FIELD_INT32, sizeof(uint32_t), 1);
    }
    return orange_blob_put(blob, &val, ORANGE_BLOB_FIELD_INT64, sizeof(uint64_t), 1);
}

static struct orange_blob_field * orange_blob_put_f32(struct orange_blob * blob, const float val) {
    return orange_blob_put(blob, &val, ORANGE_BLOB_FIELD_FLOAT32, sizeof(float), 0);
}

static struct orange_blob_field * orange_blob_put_f64(struct orange_blob * blob, const double val) {
    return orange_blob_put(blob, &val, ORANGE_BLOB_FIELD_FLOAT64, sizeof(double), 0);
}

static struct orange_blob_field * orange_blob_put_real(struct orange_blob * blob, const double val) {
    if (val - (float)(val) < DBL_EPSILON && val >= FLT_MIN && val <= FLT_MAX) {
        const float f = (float)(val);
        return orange_blob_put(blob, &f, ORANGE_BLOB_FIELD_FLOAT32, sizeof(float), 0);
    }
    return orange_blob_put(blob, &val, ORANGE_BLOB_FIELD_FLOAT64, sizeof(double), 0);
}

#endif //ORANGERPCD_ORANGE_BLOB_H
