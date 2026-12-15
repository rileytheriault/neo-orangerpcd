//
// Created by Riley J. Theriault (she/her) on 10/30/26.
// Email: rileyjtheriault@gmail.com
//

#include "json.h"

#include <lauxlib.h>
#include <stdlib.h>

#include "lua/orange_lua.h"
#include "utils/internal.h"
#include "blobpack/orange_blob_json.h"

static int l_json_parse(lua_State * L) {
    const char * json = luaL_checkstring(L, 1);
    const size_t json_len = strlen(json);

    struct orange_blob blob = { 0 };

    if (orange_blob_init(&blob, json_len) != 0) {
        lua_error(L);
    }

    const int json_ret = orange_blob_put_json(&blob, json, json_len);
    if (json_ret < 0) {
        orange_blob_free(&blob);
        lua_error(L);
    }

    if (json_ret > 0) {
        const char * parse_error = orange_blob_field_get_string(
            orange_blob_field_first_child(orange_blob_head(&blob)));
        ERROR("JSON parse error: %s", parse_error);
        orange_blob_free(&blob);
        lua_pushnil(L);
        return 1;
    }

    const struct orange_blob_field * object = orange_blob_field_first_child(orange_blob_head(&blob));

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

    orange_blob_free(&blob);
    return 1;
}

static int l_json_encode(lua_State * L) {
    luaL_checktype(L, 1, LUA_TTABLE);

    struct orange_blob blob = { 0 };
    if (orange_blob_init(&blob, 0) != 0) {
        lua_error(L);
    }

    if (orange_lua_format_blob_is_array(L)) {
        if (orange_lua_table_to_blob_array(L, &blob) != 0) {
            ERROR("Failed to convert lua array to blob array!\n");
            orange_blob_free(&blob);
            luaL_error(L, "Failed to convert lua array to blob array!");
        }
    } else {
        if (orange_lua_table_to_blob_table(L, &blob) != 0) {
            ERROR("Failed to convert lua table to blob table!\n");
            orange_blob_free(&blob);
            luaL_error(L, "Failed to convert lua table to blob table!");
        }
    }

    char * json = NULL;
    size_t json_len = 0;
    if (orange_blob_field_to_json(orange_blob_field_first_child(orange_blob_head(&blob)), &json, &json_len) != 0) {
        ERROR("Failed to convert binary blob to JSON!\n");
        orange_blob_free(&blob);
        luaL_error(L, "Failed to convert binary blob to JSON!");
    }

    orange_blob_free(&blob);

    lua_pushstring(L, json);
    free(json);
    return 1;
}

void orange_lua_publish_json_api(lua_State * L) {
    lua_newtable(L);

    lua_pushstring(L, "parse");
    lua_pushcfunction(L, l_json_parse);
    lua_settable(L, -3);

    lua_pushstring(L, "encode");
    lua_pushcfunction(L, l_json_encode);
    lua_settable(L, -3);

    lua_setglobal(L, "JSON");
}
