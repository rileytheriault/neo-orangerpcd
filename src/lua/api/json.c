//
// Created by Riley J. Theriault (she/her) on 10/30/26.
// Email: rileyjtheriault@gmail.com
//

#include "json.h"

#include <stdbool.h>

#include "../orange_lua.h"
#include "../../blobpack/blobpack.h"

#include "../../utils/internal.h"

static int l_json_parse(lua_State * L) {
    const char * json = lua_tostring(L, 1);

    if (json == NULL) {
        ERROR("l_json_parse: Json input is null!\n");

        lua_pushnil(L);
        return 1;
    }

    struct orange_blob tmp = { 0 };
    orange_blob_init(&tmp, 0, 0);

    if (!orange_blob_put_json(&tmp, json)) {
        ERROR("l_json_parse: Invalid json!\n");

        orange_blob_offset_t b = orange_blob_open_table(&tmp);
        orange_blob_close_table(&tmp, b);
    }

    if(orange_debug_level >= ORANGE_DBG_TRACE){
        TRACE("l_json_parse: Lua blob: ");
        orange_blob_dump_json(&tmp);
    }

    const struct orange_blob_field * object = orange_blob_field_first_child(orange_blob_head(&tmp));

    switch (orange_blob_field_get_type(object)) {
        case BLOB_FIELD_TABLE: {
            if (orange_lua_blob_table_to_table(L, object) != 0) {
                ERROR("l_json_parse: Failed to parse binary blob table to lua object!\n");
            }
            break;
        }
        case BLOB_FIELD_ARRAY: {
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
