//
// Created by Riley J. Theriault (she/her) on 11/20/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_ORANGE_BLOB_POLICY_H
#define ORANGERPCD_ORANGE_BLOB_POLICY_H

#include "orange_blob.h"

#define ORANGE_BLOB_POLICY_REQUIRED (uint16_t)(1 << 0)
#define ORANGE_BLOB_POLICY_OPTIONAL (uint16_t)(1 << 1)
#define ORANGE_BLOB_POLICY_FOUND (uint16_t)(1 << 2)
#define ORANGE_BLOB_POLICY_UNSIGNED (uint16_t)(1 << 3)
#define ORANGE_BLOB_POLICY_END_FLAG (uint16_t)(1 << 15)

#define ORANGE_BLOB_POLICY_RESET_MASK (ORANGE_BLOB_POLICY_REQUIRED | ORANGE_BLOB_POLICY_OPTIONAL | \
                                       ORANGE_BLOB_POLICY_UNSIGNED | ORANGE_BLOB_POLICY_END_FLAG);

struct orange_blob_policy {
    const char * name;
    const struct orange_blob_field * value;
    uint8_t type;
    uint16_t flags;
};

#define __ORANGE_BLOB_POLICY_END__ { .name = NULL, .value = NULL, .type = 0x00, .flags = ORANGE_BLOB_POLICY_END_FLAG }

static const char * orange_blob_field_type_to_str(const enum orange_blob_field_type_e type, const uint16_t flags) {
    switch (type) {
        case ORANGE_BLOB_FIELD_STRING: return "string";
        case ORANGE_BLOB_FIELD_BOOL: return "bool";
        case ORANGE_BLOB_FIELD_NULL: return "null";
        case ORANGE_BLOB_FIELD_ARRAY: return "array";
        case ORANGE_BLOB_FIELD_TABLE: return "table";
        case ORANGE_BLOB_FIELD_INT8: return flags & ORANGE_BLOB_POLICY_UNSIGNED ? "uint8" : "int8";
        case ORANGE_BLOB_FIELD_INT16: return flags & ORANGE_BLOB_POLICY_UNSIGNED ? "uint16" : "int16";
        case ORANGE_BLOB_FIELD_INT32: return flags & ORANGE_BLOB_POLICY_UNSIGNED ? "uint32" : "int32";
        case ORANGE_BLOB_FIELD_INT64: return flags & ORANGE_BLOB_POLICY_UNSIGNED ? "uint64" : "int64";
        case ORANGE_BLOB_FIELD_FLOAT32: return "float";
        case ORANGE_BLOB_FIELD_FLOAT64: return "double";
        case ORANGE_BLOB_FIELD_ANY: return "any";
        default: return "<invalid type>";
    }
}

int orange_blob_field_parse_array_values(const struct orange_blob_field * array, struct orange_blob_policy * policy,
                                         size_t policy_size, struct orange_blob /* nullable */ * blob);
int orange_blob_field_parse_table_values(const struct orange_blob_field * table, struct orange_blob_policy * policy,
                                         size_t policy_size, struct orange_blob /* nullable */ * blob);

static void orange_blob_policy_reset(struct orange_blob_policy * policy, const size_t policy_size) {
    for (size_t i = 0; i < policy_size; ++i) {
        policy[i].value = NULL;
        policy[i].flags &= ORANGE_BLOB_POLICY_RESET_MASK;
    }
}

#endif //ORANGERPCD_ORANGE_BLOB_POLICY_H
