//
// Created by Riley J. Theriault (she/her) on 10/30/26.
// Email: rileyjtheriault@gmail.com
//

#include "json.h"

#include "lua/orange_lua.h"
#include "utils/internal.h"
#include "blobpack/blob_json_dec_fast.h"

static int l_json_parse(lua_State * L) {
    const char * json = lua_tostring(L, 1);

    if (json == NULL) {
        ERROR("l_json_parse: Json input is null!\n");

        lua_pushnil(L);
        return 1;
    }

    const size_t json_len = strlen(json);

    struct orange_blob tmp = { 0 };
    orange_blob_init(&tmp, json_len);

    if (orange_blob_init(&tmp, json_len) != 0) {
        ERROR("l_json_parse: Failed to allocate new blob buffer!\n");

        lua_pushnil(L);
        return 1;
    }

    if (!orange_blob_put_json_fast(&tmp, json, strlen(json))) {
        ERROR("l_json_parse: Invalid json!\n");

        lua_pushnil(L);
        return 1;
    }

    const struct orange_blob_field * object = orange_blob_field_first_child(orange_blob_head(&tmp));

    switch (orange_blob_field_type(object)) {
        case ORANGE_BLOB_FIELD_TABLE: {
            if (orange_lua_blob_table_to_table(L, object) != 0) {
                ERROR("l_json_parse: Failed to parse binary blob table to lua object!\n");
            }
            break;
        }
        case ORANGE_BLOB_FIELD_ARRAY: {
            if (orange_lua_blob_array_to_table(L, object) != 0) {
                ERROR("l_json_parse: Failed to parse binary blob array to lua object!\n");
            }
            break;
        }
        default: {
            ERROR("l_json_parse: Invalid json!\n");
            break;
        }
    }

    orange_blob_free(&tmp);
    return 1;
}

void orange_lua_publish_json_api(lua_State * L) {
    lua_newtable(L);

    lua_pushstring(L, "parse");
    lua_pushcfunction(L, l_json_parse);
    lua_settable(L, -3);

    lua_setglobal(L, "JSON");
}
