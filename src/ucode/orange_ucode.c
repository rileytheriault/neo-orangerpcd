//
// Created by Riley J. Theriault (she/her) on 12/7/26.
// Email: rileyjtheriault@gmail.com
//

#include "orange_ucode.h"

#include <errno.h>

#include "utils/internal.h"

int orange_ucode_ucv_to_blob(struct uc_value * val, struct orange_blob * blob) {
    switch (ucv_type(val)) {
        case UC_NULL: {
            if (orange_blob_put_null(blob) == NULL) {
                goto error;
            }
            break;
        }
        case UC_INTEGER: {
            errno = 0;
            const int64_t n = ucv_int64_get(val);

            if (errno == ERANGE) {
                if (orange_blob_put_u64(blob, ucv_uint64_get(val)) == NULL) {
                    goto error;
                }
                break;
            }

            if (orange_blob_put_int(blob, n) == NULL) {
                goto error;
            }

            break;
        }
        case UC_BOOLEAN: {
            if (orange_blob_put_bool(blob, ucv_boolean_get(val)) == NULL) {
                goto error;
            }
            break;
        }
        case UC_STRING: {
            if (orange_blob_put_string(blob, ucv_string_get(val)) == NULL) {
                goto error;
            }
            break;
        }
        case UC_DOUBLE: {
            if (orange_blob_put_f64(blob, ucv_double_get(val)) == NULL) {
                goto error;
            }
            break;
        }
        case UC_ARRAY: {
            const orange_blob_offset_t o = orange_blob_open_array(blob);
            if (o == ORANGE_BLOB_INVALID_OFFSET) {
                goto error;
            }

            for (size_t i = 0; i < ucv_array_length(val); ++i) {
                if (orange_ucode_ucv_to_blob(ucv_array_get(val, i), blob) != 0) {
                    goto error;
                }
            }

            orange_blob_close_array(blob, o);
            break;
        }
        case UC_OBJECT: {
            const orange_blob_offset_t o = orange_blob_open_table(blob);
            if (o == ORANGE_BLOB_INVALID_OFFSET) {
                goto error;
            }

            ucv_object_foreach(val, k, v) {
                if (orange_blob_put_string(blob, k) == NULL) {
                    goto error;
                }
                if (orange_ucode_ucv_to_blob(v, blob) != 0) {
                    goto error;
                }
            }

            orange_blob_close_table(blob, o);
            break;
        }
        default: {
            ERROR("Unsupported ucode type!\n");
            if (orange_blob_put_null(blob) == NULL) {
                goto error;
            }
            break;
        }
    }

    return 0;
error:
    return -1;
}

int orange_ucode_blob_field_to_ucv(uc_vm_t * vm, const struct orange_blob_field * field, uc_value_t ** out) {
    switch (orange_blob_field_type(field)) {
        case ORANGE_BLOB_FIELD_STRING: {
            *out = ucv_string_new(orange_blob_field_get_string(field));
            if (*out == NULL) {
                goto error;
            }
            break;
        }
        case ORANGE_BLOB_FIELD_BOOL: {
            *out = ucv_boolean_new(orange_blob_field_get_bool(field));
            if (*out == NULL) {
                goto error;
            }
            break;
        }
        case ORANGE_BLOB_FIELD_NULL: {
            *out = NULL;
            break;
        }
        case ORANGE_BLOB_FIELD_ARRAY: {
            uc_value_t * array = ucv_array_new(vm);
            if (array == NULL) {
                goto error;
            }

            const struct orange_blob_field * item = NULL;
            orange_blob_field_for_each_child(field, item) {
                uc_value_t * uc_item = NULL;
                if (orange_ucode_blob_field_to_ucv(vm, item, &uc_item) != 0) {
                    goto error;
                }

                ucv_array_push(array, uc_item);
            }

            *out = array;

            break;
        }
        case ORANGE_BLOB_FIELD_TABLE: {
            uc_value_t * table = ucv_object_new(vm);
            if (table == NULL) {
                goto error;
            }

            const struct orange_blob_field * key = NULL;
            const struct orange_blob_field * value = NULL;
            orange_blob_field_for_each_kv(field, key, value) {
                if (orange_blob_field_type(key) != ORANGE_BLOB_FIELD_STRING) {
                    ERROR("Blob table keys must be strings!\n");
                    goto error;
                }

                const char * name = orange_blob_field_get_string(key);
                uc_value_t * uc_item = NULL;
                if (orange_ucode_blob_field_to_ucv(vm, value, &uc_item) != 0) {
                    goto error;
                }

                ucv_object_add(table, name, uc_item);
            }

            *out = table;

            break;
        }
        case ORANGE_BLOB_FIELD_INT8: {
            if (orange_blob_field_flag(field)) {
                *out = ucv_int64_new(orange_blob_field_get_u8(field));
            } else {
                *out = ucv_int64_new(orange_blob_field_get_i8(field));
            }
            if (*out == NULL) {
                goto error;
            }
            break;
        }
        case ORANGE_BLOB_FIELD_INT16: {
            if (orange_blob_field_flag(field)) {
                *out = ucv_int64_new(orange_blob_field_get_u16(field));
            } else {
                *out = ucv_int64_new(orange_blob_field_get_i16(field));
            }
            if (*out == NULL) {
                goto error;
            }
            break;
        }
        case ORANGE_BLOB_FIELD_INT32: {
            if (orange_blob_field_flag(field)) {
                *out = ucv_int64_new(orange_blob_field_get_u32(field));
            } else {
                *out = ucv_int64_new(orange_blob_field_get_i32(field));
            }
            if (*out == NULL) {
                goto error;
            }
            break;
        }
        case ORANGE_BLOB_FIELD_INT64: {
            if (orange_blob_field_flag(field)) {
                *out = ucv_uint64_new(orange_blob_field_get_u64(field));
            } else {
                *out = ucv_int64_new(orange_blob_field_get_i64(field));
            }
            if (*out == NULL) {
                goto error;
            }
            break;
        }
        case ORANGE_BLOB_FIELD_FLOAT32: {
            *out = ucv_double_new((double)(orange_blob_field_get_f32(field)));
            if (*out == NULL) {
                goto error;
            }
            break;
        }
        case ORANGE_BLOB_FIELD_FLOAT64: {
            *out = ucv_double_new((double)(orange_blob_field_get_f64(field)));
            if (*out == NULL) {
                goto error;
            }
            break;
        }
        default: {
            ERROR("Unsupported blob field type!\n");
            *out = NULL;
            break;
        }
    }

    return 0;
error:
    return -1;
}

struct orange_session * orange_ucode_get_session(uc_vm_t * vm) {
    uc_value_t * scope = uc_vm_scope_get(vm);
    if (scope == NULL || ucv_type(scope) != UC_OBJECT) {
        return NULL;
    }

    uc_value_t * val = ucv_object_get(scope, "__orangerpcd_session_ptr", NULL);
    if (ucv_type(val) != UC_INTEGER) {
        ERROR("__orangerpcd_session_ptr not found in vm scope!\n");
        return NULL;
    }

    const int64_t iptr = ucv_int64_get(val);
    if (iptr == 0) {
        ERROR("__orangerpcd_session_ptr is null!\n");
        return NULL;
    }

    struct orange_session * ptr = (struct orange_session *)((uintptr_t)(iptr));
    return ptr;
}