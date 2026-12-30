//
// Created by Riley J. Theriault (she/her) on 12/13/26.
// Email: rileyjtheriault@gmail.com
//

#include "shared/ubus.h"

#include <libubox/blobmsg.h>

#ifdef ORANGE_WITH_UBUS

int orange_blob_field_to_ubox_blob(const struct orange_blob_field * field, struct blob_buf * blob, const char * name) {
    switch (orange_blob_field_type(field)) {
        case ORANGE_BLOB_FIELD_STRING: return blobmsg_add_string(blob, name, orange_blob_field_get_string(field));
        case ORANGE_BLOB_FIELD_BOOL: return blobmsg_add_u8(blob, name, orange_blob_field_get_bool(field));
        case ORANGE_BLOB_FIELD_NULL: return blobmsg_add_field(blob, BLOBMSG_TYPE_UNSPEC, name, NULL, 0);
        case ORANGE_BLOB_FIELD_ARRAY: {
            void * array = blobmsg_open_array(blob, name);
            const struct orange_blob_field * item;
            orange_blob_field_for_each_child(field, item) {
                if (orange_blob_field_to_ubox_blob(item, blob, NULL) != 0) {
                    return -1;
                }
            }
            blobmsg_close_array(blob, array);
            break;
        }
        case ORANGE_BLOB_FIELD_TABLE: {
            void * table = blobmsg_open_table(blob, name);
            const struct orange_blob_field * key;
            const struct orange_blob_field * value;
            orange_blob_field_for_each_kv(field, key, value) {
                if (orange_blob_field_type(key) != ORANGE_BLOB_FIELD_STRING) {
                    return -1;
                }
                if (orange_blob_field_to_ubox_blob(value, blob, orange_blob_field_get_string(key)) != 0) {
                    return -1;
                }
            }
            blobmsg_close_table(blob, table);
            break;
        }
        case ORANGE_BLOB_FIELD_INT8: return blobmsg_add_u8(blob, name, orange_blob_field_get_u8(field));
        case ORANGE_BLOB_FIELD_INT16: return blobmsg_add_u16(blob, name, orange_blob_field_get_u16(field));
        case ORANGE_BLOB_FIELD_INT32: return blobmsg_add_u32(blob, name, orange_blob_field_get_u32(field));
        case ORANGE_BLOB_FIELD_INT64: return blobmsg_add_u64(blob, name, orange_blob_field_get_u64(field));
        case ORANGE_BLOB_FIELD_FLOAT32: return blobmsg_add_double(blob, name, (double)(orange_blob_field_get_f32(field)));
        case ORANGE_BLOB_FIELD_FLOAT64: return blobmsg_add_double(blob, name, orange_blob_field_get_f64(field));
        default: return -1;
    }
    return 0;
}

int orange_ubox_blob_attr_to_blob(struct blob_attr * attr, struct orange_blob * blob) {
    switch (blobmsg_type(attr)) {
        case BLOBMSG_TYPE_ARRAY: {
            const orange_blob_offset_t array = orange_blob_open_array(blob);
            struct blob_attr * pos;
            size_t len = blobmsg_data_len(attr);
            __blob_for_each_attr(pos, blobmsg_data(attr), len) {
                if (orange_ubox_blob_attr_to_blob(pos, blob) != 0) {
                    return -1;
                }
            }
            orange_blob_close_array(blob, array);
            break;
        }
        case BLOBMSG_TYPE_TABLE: {
            const orange_blob_offset_t table = orange_blob_open_table(blob);
            struct blob_attr * pos;
            size_t len = blobmsg_data_len(attr);
            __blob_for_each_attr(pos, blobmsg_data(attr), len) {
                if (orange_blob_put_string(blob, blobmsg_name(pos)) == NULL) {
                    return -1;
                }
                if (orange_ubox_blob_attr_to_blob(pos, blob) != 0) {
                    return -1;
                }
            }
            orange_blob_close_table(blob, table);
            break;
        }
        case BLOBMSG_TYPE_STRING: return orange_blob_put_string(blob, blobmsg_get_string(attr)) == NULL;
        case BLOBMSG_TYPE_INT64: return orange_blob_put_i64(blob, blobmsg_get_u64(attr)) == NULL;
        case BLOBMSG_TYPE_INT32: return orange_blob_put_i32(blob, blobmsg_get_u32(attr)) == NULL;
        case BLOBMSG_TYPE_INT16: return orange_blob_put_i16(blob, blobmsg_get_u16(attr)) == NULL;
        case BLOBMSG_TYPE_BOOL: return orange_blob_put_bool(blob, blobmsg_get_u8(attr)) == NULL;
        case BLOBMSG_TYPE_DOUBLE: return orange_blob_put_f64(blob, blobmsg_get_double(attr)) == NULL;
        default: return orange_blob_put_null(blob) == NULL;
    }
    return 0;
}

#endif