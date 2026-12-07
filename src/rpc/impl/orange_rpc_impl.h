//
// Created by Riley J. Theriault (she/her) on 12/2/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_ORANGE_RPC_IMPL_H
#define ORANGERPCD_ORANGE_RPC_IMPL_H

#include "utils/string.h"
#include "utils/hashmap.h"
#include "utils/internal.h"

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

struct orange_rpc_id {
    struct orange_string object_name;
    struct orange_string method_name;
};

struct orange_rpc_impl {
    int (*call)(const struct orange_rpc_id * id, struct orange * ctx, struct orange_session * session,
        const struct orange_blob_field * args, struct orange_blob * blob);
};

static int orange_rpc_impl_publish_method(struct orange_hashmap * method_map, const char * object_name, const char * method_name,
    int (*call)(const struct orange_rpc_id * id, struct orange * ctx, struct orange_session * session,
        const struct orange_blob_field * args, struct orange_blob * blob)) {

    struct orange_rpc_id id = { 0 };
    if (orange_string_init(&id.object_name, object_name) != 0) {
        return -1;
    }
    if (orange_string_init(&id.method_name, method_name) != 0) {
        return -1;
    }

    const struct orange_rpc_impl impl = { .call = call };

    size_t idx;
    if (orange_hashmap_emplace(method_map, &id, &impl, &idx) != 0) {
        ERROR("Failed to add %s %s to C implementation hashmap!\n", object_name, method_name);
        return -1;
    }

    return 0;
}

int orange_rpc_impl_publish_apis(struct orange_hashmap * method_map);

#endif //ORANGERPCD_ORANGE_RPC_IMPL_H
