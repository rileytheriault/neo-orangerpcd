//
// Created by Riley J. Theriault (she/her) on 12/2/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_ORANGE_RPC_IMPL_H
#define ORANGERPCD_ORANGE_RPC_IMPL_H

#include "internal.h"
#include "utils/hashmap.h"

#include "rpc/orange.h"
#include "rpc/orange_session.h"

#include "blobpack/orange_blob.h"
#include "blobpack/orange_blob_policy.h"

#define orange_blob_check_put_string(blob, key, val, errlabel) \
    if (orange_blob_put_string(blob, key) == NULL || orange_blob_put_string(blob, val) == NULL) { \
        goto errlabel; \
    }

#define orange_blob_check_put_bool(blob, key, val, errlabel) \
    if (orange_blob_put_string(blob, key) == NULL || orange_blob_put_bool(blob, (bool)(val)) == NULL) { \
        goto errlabel; \
    }

#define orange_blob_check_put_null(blob, key, errlabel) \
    if (orange_blob_put_string(blob, key) == NULL || orange_blob_put_null(blob) != 0) { \
        goto errlabel; \
    }

#define orange_blob_check_put_uint(blob, key, val, errlabel) \
    if (orange_blob_put_string(blob, key) == NULL || orange_blob_put_uint(blob, (uint8_t)(val)) == NULL) { \
        goto errlabel; \
    }

#define orange_blob_check_put_u8(blob, key, val, errlabel) \
    if (orange_blob_put_string(blob, key) == NULL || orange_blob_put_u8(blob, (uint8_t)(val)) == NULL) { \
        goto errlabel; \
    }

#define orange_blob_check_put_u16(blob, key, val, errlabel) \
    if (orange_blob_put_string(blob, key) == NULL || orange_blob_put_u16(blob, (uint16_t)(val)) == NULL) { \
        goto errlabel; \
    }

#define orange_blob_check_put_u32(blob, key, val, errlabel) \
    if (orange_blob_put_string(blob, key) == NULL || orange_blob_put_u32(blob, (uint32_t)(val)) == NULL) { \
        goto errlabel; \
    }

#define orange_blob_check_put_u64(blob, key, val, errlabel) \
    if (orange_blob_put_string(blob, key) == NULL || orange_blob_put_u64(blob, (uint64_t)(val)) == NULL) { \
        goto errlabel; \
    }

#define orange_blob_check_put_int(blob, key, val, errlabel) \
    if (orange_blob_put_string(blob, key) == NULL || orange_blob_put_int(blob, (uint8_t)(val)) == NULL) { \
        goto errlabel; \
    }

#define orange_blob_check_put_i8(blob, key, val, errlabel) \
    if (orange_blob_put_string(blob, key) == NULL || orange_blob_put_i8(blob, (int8_t)(val)) == NULL) { \
        goto errlabel; \
    }

#define orange_blob_check_put_i16(blob, key, val, errlabel) \
    if (orange_blob_put_string(blob, key) == NULL || orange_blob_put_i16(blob, (int16_t)(val)) == NULL) { \
        goto errlabel; \
    }

#define orange_blob_check_put_i32(blob, key, val, errlabel) \
    if (orange_blob_put_string(blob, key) == NULL || orange_blob_put_i32(blob, (int32_t)(val)) == NULL) { \
        goto errlabel; \
    }

#define orange_blob_check_put_i64(blob, key, val, errlabel) \
    if (orange_blob_put_string(blob, key) == NULL || orange_blob_put_i64(blob, (int64_t)(val)) == NULL) { \
        goto errlabel; \
    }

#define orange_blob_check_open_array(blob, key, array, errlabel) orange_blob_put_string(blob, key) != NULL ? orange_blob_open_array(blob) : ORANGE_BLOB_INVALID_OFFSET; \
    if (array == ORANGE_BLOB_INVALID_OFFSET) { \
        goto errlabel; \
    }

#define orange_blob_check_open_table(blob, key, table, errlabel) orange_blob_put_string(blob, key) != NULL ? orange_blob_open_table(blob) : ORANGE_BLOB_INVALID_OFFSET; \
    if (table == ORANGE_BLOB_INVALID_OFFSET) { \
        goto errlabel; \
    }

struct orange_rpc_object {
    const char * name;
    struct orange_blob * signatures;
    orange_blob_offset_t name_offset;
    orange_blob_offset_t table;
};

struct orange_rpc_method {
    struct orange_blob * blob;
    orange_blob_offset_t object_name;
    orange_blob_offset_t method_name;
};

struct orange_rpc_impl_policy {
    orange_blob_offset_t name_offset;
    uint8_t type;
    uint16_t flags;
};

struct orange_rpc_impl {
    int (*call)(const struct orange_rpc_method * id, struct orange * ctx, struct orange_session * session,
        const struct orange_blob_policy /* nullable */ * policy, struct orange_blob * blob);
    union {
        struct orange_blob_policy /* nullable */ * policy;
        struct orange_rpc_impl_policy /* nullable */ * impl_policy;
    };
    const uint32_t policy_size;
};

int orange_rpc_impl_publish_apis(struct orange_hashmap * method_map, struct orange_blob * signatures);

static void orange_rpc_impl_start_object(struct orange_rpc_object * object, const char * object_name, struct orange_blob * signatures) {
    const struct orange_blob_field * field = orange_blob_put_string(signatures, object_name);
    object->name = object_name;
    object->name_offset= orange_blob_field_to_offset(signatures, field);
    object->table = orange_blob_open_table(signatures);
    object->signatures = signatures;
}

static void orange_rpc_impl_end_object(const struct orange_rpc_object * object) {
    orange_blob_close_table(object->signatures, object->table);
}

int orange_rpc_impl_publish_method(struct orange_hashmap * method_map, const struct orange_rpc_object * object, const char * method_name,
                                   int (*call)(const struct orange_rpc_method * id, struct orange * ctx, struct orange_session * session,
                                               const struct orange_blob_policy /* nullable */ * policy, struct orange_blob * blob),
                                   const struct orange_blob_policy /* nullable */ * policy);

#endif //ORANGERPCD_ORANGE_RPC_IMPL_H
