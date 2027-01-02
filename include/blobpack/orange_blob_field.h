//
// Created by Riley J. Theriault (she/her) on 11/20/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_ORANGE_BLOB_FIELD_H
#define ORANGERPCD_ORANGE_BLOB_FIELD_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#define ORANGE_BLOB_FIELD_ALIGN 4u
#define ORANGE_BLOB_FIELD_MAX_LENGTH 0xffffff

#define ORANGE_BLOB_FIELD_FLAG_MASK 0x80000000
#define ORANGE_BLOB_FIELD_FLAG_SHIFT 31
#define ORANGE_BLOB_FIELD_TYPE_MASK 0x7f000000
#define ORANGE_BLOB_FIELD_TYPE_SHIFT 24
#define ORANGE_BLOB_FIELD_LENGTH_MASK 0x00ffffff

#define ORANGE_BLOB_FIELD_TYPE_INT_MASK 0x20
#define ORANGE_BLOB_FIELD_TYPE_FLOAT_MASK 0x40

struct orange_blob_field {
    uint32_t meta;
    uint8_t data[];
};

typedef enum {
    ORANGE_BLOB_FIELD_INVALID = 0x00,
    ORANGE_BLOB_FIELD_HEAD = 0x01,
    ORANGE_BLOB_FIELD_STRING = 0x02,
    ORANGE_BLOB_FIELD_BOOL = 0x03,
    ORANGE_BLOB_FIELD_NULL = 0x04,
    ORANGE_BLOB_FIELD_ARRAY = 0x05,
    ORANGE_BLOB_FIELD_TABLE = 0x06,
    ORANGE_BLOB_FIELD_INT8 = 0x21,
    ORANGE_BLOB_FIELD_INT16 = 0x22,
    ORANGE_BLOB_FIELD_INT32 = 0x23,
    ORANGE_BLOB_FIELD_INT64 = 0x24,
    ORANGE_BLOB_FIELD_FLOAT32 = 0x41,
    ORANGE_BLOB_FIELD_FLOAT64 = 0x42,
    ORANGE_BLOB_FIELD_ANY = 0x1f
} orange_blob_field_type_t;

static void orange_blob_field_init(struct orange_blob_field * field, const uint8_t type, const uint32_t length, const uint8_t flag) {
    field->meta = (((uint32_t)(flag) << ORANGE_BLOB_FIELD_FLAG_SHIFT) & ORANGE_BLOB_FIELD_FLAG_MASK) |
                  (((uint32_t)(type) << ORANGE_BLOB_FIELD_TYPE_SHIFT) & ORANGE_BLOB_FIELD_TYPE_MASK) |
                  (length & ORANGE_BLOB_FIELD_LENGTH_MASK);
}

static const void * orange_blob_field_data(const struct orange_blob_field * field) {
    return (const void *)(field->data);
}

static uint8_t orange_blob_field_flag(const struct orange_blob_field * field) {
    return (uint8_t)((field->meta & ORANGE_BLOB_FIELD_FLAG_MASK) >> ORANGE_BLOB_FIELD_FLAG_SHIFT);
}

static orange_blob_field_type_t orange_blob_field_type(const struct orange_blob_field * field) {
    return (orange_blob_field_type_t)((uint8_t)((field->meta & ORANGE_BLOB_FIELD_TYPE_MASK) >> ORANGE_BLOB_FIELD_TYPE_SHIFT));
}

static uint32_t orange_blob_field_data_length(const struct orange_blob_field * field) {
    return field->meta & ORANGE_BLOB_FIELD_LENGTH_MASK;
}

static uint32_t orange_blob_field_raw_length(const struct orange_blob_field * field) {
    return (field->meta & ORANGE_BLOB_FIELD_LENGTH_MASK) + sizeof(struct orange_blob_field);
}

static uint32_t orange_blob_field_padded_length(const struct orange_blob_field * field) {
    const uint32_t raw_length = (field->meta & ORANGE_BLOB_FIELD_LENGTH_MASK) + sizeof(struct orange_blob_field);
    return (raw_length + ORANGE_BLOB_FIELD_ALIGN - 1u) & ~(ORANGE_BLOB_FIELD_ALIGN - 1u);
}

static const char * orange_blob_field_get_string(const struct orange_blob_field * field) {
    return (const char *)(field->data);
}

static bool orange_blob_field_get_bool(const struct orange_blob_field * field) {
    return (bool)(orange_blob_field_flag(field));
}

static int8_t orange_blob_field_get_i8(const struct orange_blob_field * field) {
    return *(int8_t *)(field->data);
}

static uint8_t orange_blob_field_get_u8(const struct orange_blob_field * field) {
    return *(uint8_t *)(field->data);
}

static int16_t orange_blob_field_get_i16(const struct orange_blob_field * field) {
    return *(int16_t *)(field->data);
}

static uint16_t orange_blob_field_get_u16(const struct orange_blob_field * field) {
    return *(uint16_t *)(field->data);
}

static int32_t orange_blob_field_get_i32(const struct orange_blob_field * field) {
    return *(int32_t *)(field->data);
}

static uint32_t orange_blob_field_get_u32(const struct orange_blob_field * field) {
    return *(uint32_t *)(field->data);
}

static int64_t orange_blob_field_get_i64(const struct orange_blob_field * field) {
#if defined(__BYTE_ORDER__) && (__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__)
    return (int64_t)(((uint64_t)(*(uint32_t *)(field->data)) | ((uint64_t)(*(uint32_t *)(field->data + 4)) << 32)));
#else
    return (int64_t)(((uint64_t)(*(uint32_t *)(field->data)) << 32) | (uint64_t)(*(uint32_t *)(field->data + 4)));
#endif
}

static uint64_t orange_blob_field_get_u64(const struct orange_blob_field * field) {
#if defined(__BYTE_ORDER__) && (__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__)
    return (uint64_t)(*(uint32_t *)(field->data)) | ((uint64_t)(*(uint32_t *)(field->data + 4)) << 32);
#else
    return ((uint64_t)(*(uint32_t *)(field->data)) << 32) | (uint64_t)(*(uint32_t *)(field->data + 4));
#endif
}

static int64_t orange_blob_field_get_int(const struct orange_blob_field * field) {
    switch (orange_blob_field_type(field)) {
        case ORANGE_BLOB_FIELD_INT8: return (int64_t)(orange_blob_field_get_i8(field));
        case ORANGE_BLOB_FIELD_INT16: return (int64_t)(orange_blob_field_get_i16(field));
        case ORANGE_BLOB_FIELD_INT32: return (int64_t)(orange_blob_field_get_i32(field));
        case ORANGE_BLOB_FIELD_INT64: return (int64_t)(orange_blob_field_get_i64(field));
        default: return 0;
    }
}

static uint64_t orange_blob_field_get_uint(const struct orange_blob_field * field) {
    switch (orange_blob_field_type(field)) {
        case ORANGE_BLOB_FIELD_INT8: return (uint64_t)(orange_blob_field_get_u8(field));
        case ORANGE_BLOB_FIELD_INT16: return (uint64_t)(orange_blob_field_get_u16(field));
        case ORANGE_BLOB_FIELD_INT32: return (uint64_t)(orange_blob_field_get_u32(field));
        case ORANGE_BLOB_FIELD_INT64: return (uint64_t)(orange_blob_field_get_u64(field));
        default: return 0;
    }
}

static float orange_blob_field_get_f32(const struct orange_blob_field * field) {
    return *(float *)(field->data);
}

static double orange_blob_field_get_f64(const struct orange_blob_field * field) {
#if defined(__BYTE_ORDER__) && (__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__)
    const uint64_t val = (uint64_t)(*(uint32_t *)(field->data)) | ((uint64_t)(*(uint32_t *)(field->data + 4)) << 32);
#else
    const uint64_t val = ((uint64_t)(*(uint32_t *)(field->data)) << 32) | (uint64_t)(*(uint32_t *)(field->data + 4));
#endif
    return *(double *)(&val);
}

static const struct orange_blob_field * orange_blob_field_first_child(const struct orange_blob_field * field) {
    if (field == NULL) return NULL;
    return orange_blob_field_data_length(field) >= sizeof(struct orange_blob_field) ? (const struct orange_blob_field *)(field->data) : NULL;
}

static const struct orange_blob_field * orange_blob_field_next_child(const struct orange_blob_field * field, const struct orange_blob_field * child) {
    if (child == NULL) return NULL;
    const uint8_t * next = (const uint8_t *)(child) + orange_blob_field_padded_length(child);
    const uint8_t * end = (const uint8_t *)(field->data) + orange_blob_field_data_length(field);
    return (size_t)(end - next) >= sizeof(struct orange_blob_field) ? (const struct orange_blob_field *)(next) : NULL;
}

#define orange_blob_field_for_each_child(field, child) \
    for (child = orange_blob_field_first_child(field); child != NULL; child = orange_blob_field_next_child(field, child))

#define orange_blob_field_for_each_kv(field, key, value) \
    for (key = orange_blob_field_first_child(field), value = orange_blob_field_next_child(field, key); \
         key != NULL && value != NULL; \
         key = orange_blob_field_next_child(field, value), value = orange_blob_field_next_child(field, key))

static bool orange_blob_field_is_integer(const struct orange_blob_field * field) {
    return (bool)((orange_blob_field_type(field) & ORANGE_BLOB_FIELD_TYPE_INT_MASK) >> 5);
}

static bool orange_blob_field_is_float(const struct orange_blob_field * field) {
    return (bool)((orange_blob_field_type(field) & ORANGE_BLOB_FIELD_TYPE_FLOAT_MASK) >> 6);
}

#endif //ORANGERPCD_ORANGE_BLOB_FIELD_H
