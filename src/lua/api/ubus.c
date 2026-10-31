//
// Created by Riley J. Theriault (she/her) on 10/30/26.
// Email: rileyjtheriault@gmail.com
//

#include "ubus.h"

#include <lauxlib.h>

#include <libubus.h>
#include <libubox/blobmsg_json.h>

#include "../../utils/internal.h"

static struct ubus_context * context = NULL;

struct ubus_result_data {
    char * json_str;
};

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
    const char * object_id_tmp = luaL_checkstring(L, 1);
    const char * method_name_tmp = luaL_checkstring(L, 2);
    const char * json_args = lua_tostring(L, 3);

    if (object_id_tmp == NULL) {
        ERROR("l_ubus_call: Object id is nulL!\n");
        lua_pushnil(L);
        return 1;
    }

    if (method_name_tmp == NULL) {
        ERROR("l_ubus_call: Method name is nulL!\n");
        lua_pushnil(L);
        return 1;
    }

    char object_id[128];
    char method_name[128];

    snprintf(object_id, sizeof(object_id), "%s", object_id_tmp);
    snprintf(method_name, sizeof(method_name), "%s", method_name_tmp);

    DEBUG("here 1\n");

    DEBUG("object_id: %s, context: %p\n", object_id, context);

    uint32_t id = 0;
    int ret = ubus_lookup_id(context, object_id, &id);

    DEBUG("here 3\n");

    if (ret != 0) {
        ERROR("l_ubus_call: Failed to lookup '%s': %s\n", object_id, ubus_strerror(ret));

        lua_pushnil(L);

        return 1;
    }

    struct blob_buf b = { 0 };
    struct blob_attr * msg_data = NULL;

    DEBUG("here 4\n");

    if (json_args != NULL && strlen(json_args) > 0) {
        memset(&b, 0x00, sizeof(struct blob_buf));
        blob_buf_init(&b, 0);

        if (!blobmsg_add_json_from_string(&b, json_args)) {
            ERROR("l_ubus_call: Failed to parse json arguments!\n");

            blob_buf_free(&b);

            lua_pushnil(L);

            return 1;
        }

        msg_data = b.head;
    }

    DEBUG("here 5\n");

    struct ubus_result_data result = { .json_str = NULL };

    ret = ubus_invoke(context, id, method_name, msg_data, _ubus_lua_cb, &result, UBUS_TIMEOUT);

    DEBUG("here 6\n");

    if (json_args != NULL && strlen(json_args) > 0) {
        blob_buf_free(&b);
    }

    if (ret != 0) {
        if (result.json_str != NULL) {
            free(result.json_str);
        }

        lua_pushstring(L, ubus_strerror(ret));

        return 1;
    }

    DEBUG("here 7\n");

    if (result.json_str != NULL) {
        lua_pushstring(L, result.json_str);
        free(result.json_str);
    } else {
        lua_pushstring(L, "{}");
    }

    DEBUG("here 8\n");

    return 1;
}

void orange_lua_publish_ubus_api(lua_State * L) {
    lua_newtable(L);
    lua_pushstring(L, "call");
    lua_pushcfunction(L, l_ubus_call);
    lua_settable(L, -3);
    lua_setglobal(L, "UBUS");
}

void orange_lua_init_ubus_api() {
    //uloop_init();

    context = ubus_connect(NULL);
    if (context == NULL) {
        ERROR("l_ubus_call: UBUS context is null!\n");
    }

    //ubus_add_uloop(context);
}