//
// Created by Riley J. Theriault (she/her) on 10/30/26.
// Email: rileyjtheriault@gmail.com
//

#include "json.h"

#include <stdbool.h>

#include "../orange_lua.h"
#include "../../blobpack/blobpack.h"

#include "../../utils/internal.h"

static int l_json_parse(lua_State *L){
    const char *str = lua_tostring(L, 1);
    struct blob tmp;
    blob_init(&tmp, 0, 0);
    if (!blob_put_json(&tmp, str)) {
        ERROR("l_json_parse: Invalid json!\n");

        // put emtpy object if json was invalid!
        blob_offset_t b = blob_open_table(&tmp);
        blob_close_table(&tmp, b);
    }
    /*
    if(orange_debug_level >= JUCI_DBG_TRACE){
        TRACE("lua blob: ");
        blob_dump_json(&tmp);
    }
    */

    const struct blob_field * object = blob_field_first_child(blob_head(&tmp));

    switch (blob_field_get_type(object)) {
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

    blob_free(&tmp);
    return 1;
}

void orange_lua_publish_json_api(lua_State *L){
    // add fast json parsing
    lua_newtable(L);
    lua_pushstring(L, "parse");
    lua_pushcfunction(L, l_json_parse);
    lua_settable(L, -3);
    lua_setglobal(L, "JSON");
}
