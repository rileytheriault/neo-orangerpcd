//
// Created by Riley J. Theriault (she/her) on 10/30/26.
// Email: rileyjtheriault@gmail.com
//

#include "json.h"

#include <stdbool.h>

#include "../../blobpack/blobpack.h"
#include "../orange_lua.h"

static int l_json_parse(lua_State *L){
    const char *str = lua_tostring(L, 1);
    struct blob tmp;
    blob_init(&tmp, 0, 0);
    if(!blob_put_json(&tmp, str)){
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
    orange_lua_blob_to_table(L, blob_field_first_child(blob_head(&tmp)), true);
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
