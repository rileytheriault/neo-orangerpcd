//
// Created by Riley J. Theriault (she/her) on 10/30/26.
// Email: rileyjtheriault@gmail.com
//

#include "ubus.h"

#ifdef ORANGE_WITH_UBUS

#include <lauxlib.h>

#include <libubus.h>
#include <libubox/blobmsg_json.h>

#include "blobpack/orange_blob.h"
#include "blobpack/blob_json_enc_fast.h"
#include "blobpack/blob_json_dec_fast.h"

#include "utils/internal.h"
#include "lua/orange_lua.h"

static int _json_to_lua_object(lua_State * L, const char * json) {
    const size_t json_len = strlen(json);

    struct orange_blob blob_table = { 0 };
    if (orange_blob_init(&blob_table, json_len) != 0) {
        return -1;
    }

    if (!orange_blob_put_json_fast(&blob_table, json, json_len)) {
        orange_blob_free(&blob_table);
        return -1;
    }

    const struct orange_blob_field * object = orange_blob_field_first_child(orange_blob_head(&blob_table));

    switch (orange_blob_field_type(object)) {
        case ORANGE_BLOB_FIELD_TABLE: {
            if (orange_lua_blob_table_to_table(L, object) != 0) {
                ERROR("_json_to_lua_object: Failed to parse binary blob table to lua object!\n");
            }
            break;
        }
        case ORANGE_BLOB_FIELD_ARRAY: {
            if (orange_lua_blob_array_to_table(L, object) != 0) {
                ERROR("_json_to_lua_object: Failed to parse binary blob array to lua object!\n");
            }
            break;
        }
        default: {
            ERROR("_json_to_lua_object: Invalid json!\n");
            break;
        }
    }

    orange_blob_free(&blob_table);

    return 0;
}

struct ubus_result_data {
    char * json_str;
};

// ReSharper disable once CppParameterMayBeConstPtrOrRef
static void _ubus_lua_cb(struct ubus_request * request, int type, struct blob_attr * message) {
    if (request == NULL || message == NULL) {
        ERROR("_ubus_lua_cb: Param is null!\n");
        return;
    }

    struct ubus_result_data * res = (struct ubus_result_data *)(request->priv);

    char * json = blobmsg_format_json(message, true);
    if (json != NULL) {
        res->json_str = json;
    }
}

static int l_ubus_call(lua_State * L) {
    const char * object_id = luaL_checkstring(L, 1);
    const char * method_name = luaL_checkstring(L, 2);

    if (object_id == NULL) {
        ERROR("l_ubus_call: Object id is nulL!\n");

        lua_pushnil(L);
        return 1;
    }

    if (method_name == NULL) {
        ERROR("l_ubus_call: Method name is nulL!\n");

        lua_pushnil(L);
        return 1;
    }

    struct orange_blob args = { 0 };
    if (orange_blob_init(&args, 0) != 0) {
        ERROR("l_ubus_call: Failed to init blob buffer!\n");

        lua_pushnil(L);
        return 1;
    }

    if (orange_lua_table_to_blob_table(L, &args) != 0) {
        ERROR("l_ubus_call: Failed to parse arguments!\n");

        orange_blob_free(&args);

        lua_pushnil(L);
        return 1;
    }

    char * json_args = NULL;
    size_t json_length = 0;
    if (orange_blob_field_to_json_fast(orange_blob_field_first_child(orange_blob_head(&args)), args.buf_size, &json_args, &json_length) != 0) {
        ERROR("l_ubus_call: Failed to parse arguments to JSON string!\n");

        orange_blob_free(&args);

        lua_pushnil(L);
        return 1;
    }

    orange_blob_free(&args);

    struct ubus_context * context = ubus_connect(NULL);
    if (context == NULL) {
        ERROR("l_ubus_call: Failed to connect to ubus!\n");

        free(json_args);

        lua_pushnil(L);
        return 1;
    }

    uint32_t id = 0;
    int ret = ubus_lookup_id(context, object_id, &id);

    if (ret != 0) {
        ERROR("l_ubus_call: Failed to lookup '%s': %s\n", object_id, ubus_strerror(ret));

        ubus_free(context);
        free(json_args);

        lua_pushnil(L);
        return 1;
    }

    struct blob_buf b = { 0 };
    struct blob_attr * msg_data = NULL;

    blob_buf_init(&b, 0);

    if (!blobmsg_add_json_from_string(&b, json_args)) {
        ERROR("l_ubus_call: Failed to parse json arguments!\n");

        blob_buf_free(&b);
        ubus_free(context);
        free(json_args);

        lua_pushnil(L);
        return 1;
    }

    msg_data = b.head;

    struct ubus_result_data result = { .json_str = NULL };

    ret = ubus_invoke(context, id, method_name, msg_data, _ubus_lua_cb, &result, UBUS_TIMEOUT);

    blob_buf_free(&b);

    ubus_free(context);
    free(json_args);

    if (ret != 0) {
        if (result.json_str != NULL) {
            free(result.json_str);
        }

        lua_pushstring(L, ubus_strerror(ret));

        return 1;
    }

    if (result.json_str != NULL) {
        _json_to_lua_object(L, result.json_str);
        free(result.json_str);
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