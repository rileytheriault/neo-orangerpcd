//
// Created by Riley J. Theriault (she/her) on 10/30/26.
// Email: rileyjtheriault@gmail.com
//

#include "ubus.h"

#ifdef ORANGE_WITH_UBUS

#include "shared/ubus.h"

#include <lauxlib.h>

#include <libubus.h>
#include <libubox/blobmsg_json.h>

#include "blobpack/orange_blob.h"
#include "blobpack/orange_blob_json.h"

#include "utils/internal.h"
#include "lua/orange_lua.h"

struct ubus_result_data {
    struct orange_blob blob;
};

// ReSharper disable once CppParameterMayBeConstPtrOrRef
static void _ubus_cb(struct ubus_request * request, // ReSharper disable once CppParameterMayBeConstPtrOrRef
    int type, struct blob_attr * message) {
    if (request == NULL || message == NULL) {
        return;
    }

    struct ubus_result_data * res = (struct ubus_result_data *)(request->priv);

    if (orange_blob_init(&res->blob, 0) != 0) {
        return;
    }

    struct blob_attr * attr = blobmsg_data(message);

    const orange_blob_offset_t table = orange_blob_open_table(&res->blob);
    struct blob_attr * pos;
    size_t len = blobmsg_data_len(message);
    __blob_for_each_attr(pos, attr, len) {
        if (orange_blob_put_string(&res->blob, blobmsg_name(pos)) == NULL) {
            return;
        }
        if (orange_ubox_blob_attr_to_blob(pos, &res->blob) != 0) {
            ERROR("Failed to convert libubox blob to orange blob!\n");
            orange_blob_reset(&res->blob);
            orange_blob_free(&res->blob);
            return;
        }
    }
    orange_blob_close_table(&res->blob, table);
}

static int l_ubus_call(lua_State * L) {
    const char * object_id = luaL_checkstring(L, 1);
    const char * method_name = luaL_checkstring(L, 2);

    struct orange_blob blob = { 0 };
    if (orange_blob_init(&blob, 0) != 0) {
        ERROR("Failed to init blob buffer!\n");
        lua_pushnil(L);
        return 1;
    }

    if (orange_lua_table_to_blob_table(L, &blob) != 0) {
        orange_blob_free(&blob);
        ERROR("Failed to parse arguments!\n");
        lua_pushnil(L);
        return 1;
    }

    struct ubus_context * context = ubus_connect(NULL);
    if (context == NULL) {
        orange_blob_free(&blob);
        ERROR("Failed to connect to ubus!\n");
        lua_pushnil(L);
        return 1;
    }

    uint32_t id = 0;
    int ret = ubus_lookup_id(context, object_id, &id);

    if (ret != 0) {
        ubus_free(context);
        orange_blob_free(&blob);
        ERROR("Failed to lookup '%s': %s\n", object_id, ubus_strerror(ret));
        lua_pushnil(L);
        return 1;
    }

    struct blob_buf b = { 0 };
    struct blob_attr * msg_data = NULL;

    if (blob_buf_init(&b, 0) != 0) {
        ubus_free(context);
        orange_blob_free(&blob);
        ERROR("Failed to init libubox blob!\n");
        lua_pushnil(L);
        return 1;
    }

    const struct orange_blob_field * key;
    const struct orange_blob_field * value;
    orange_blob_field_for_each_kv(orange_blob_field_first_child(orange_blob_head(&blob)), key, value) {
        if (orange_blob_field_to_ubox_blob(value, &b, orange_blob_field_get_string(key)) != 0) {
            blob_buf_free(&b);
            ubus_free(context);
            orange_blob_free(&blob);
            ERROR("Failed to parse arguments!\n");
            lua_pushnil(L);
            return 1;
        }
    }
    orange_blob_free(&blob);

    msg_data = b.head;

    struct ubus_result_data result = { 0 };

    ret = ubus_invoke(context, id, method_name, msg_data, _ubus_cb, &result, UBUS_TIMEOUT);

    blob_buf_free(&b);

    ubus_free(context);

    if (ret != 0) {
        orange_blob_free(&result.blob);
        lua_pushstring(L, ubus_strerror(ret));
        return 1;
    }

    if (result.blob.buffer != NULL) {
        const struct orange_blob_field * object = orange_blob_field_first_child(orange_blob_head(&result.blob));

        switch (orange_blob_field_type(object)) {
            case ORANGE_BLOB_FIELD_TABLE: {
                if (orange_lua_blob_table_to_table(L, object) != 0) {
                    ERROR("Failed to parse binary blob table to lua object!\n");
                }
                break;
            }
            case ORANGE_BLOB_FIELD_ARRAY: {
                if (orange_lua_blob_array_to_table(L, object) != 0) {
                    ERROR("Failed to parse binary blob array to lua object!\n");
                }
                break;
            }
            default: {
                ERROR("Invalid json!\n");
                break;
            }
        }

        orange_blob_reset(&result.blob);
        orange_blob_free(&result.blob);
    } else {
        lua_pushboolean(L, true);
    }

    return 1;
}

void orange_lua_publish_ubus_api(lua_State * L) {
    lua_newtable(L);

    lua_pushstring(L, "call");
    lua_pushcfunction(L, l_ubus_call);
    lua_settable(L, -3);

    lua_setglobal(L, "UBUS");
}

#endif