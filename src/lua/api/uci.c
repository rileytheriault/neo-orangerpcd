//
// Created by Riley J. Theriault (she/her) on 11/1/26.
// Email: rileyjtheriault@gmail.com
//

#include "uci.h"
#include "../../../include/shared/uci.h"

#include <uci.h>
#include <lauxlib.h>

#include "lua/orange_lua.h"
#include "internal.h"
#include "blobpack/orange_blob.h"

static int _orange_uci_get_modified_config(lua_State * L, struct orange_blob * modified_config_blob) {
    if (orange_blob_init(modified_config_blob, 0) != 0) {
        ERROR("Failed to create new blob buffer!\n");
        return -1;
    }

    if (orange_lua_table_to_blob_table(L, modified_config_blob) != 0) {
        ERROR("Failed to put modified config in blob buffer!\n");

        orange_blob_free(modified_config_blob);

        return -1;
    }

    return 0;
}

static int l_uci_configs(lua_State * L) {
    struct orange_session * session = orange_lua_get_session(L);
    if (session == NULL) {
        ERROR("Failed to get session!\n");
        lua_pushnil(L);
        return 1;
    }

    struct orange_blob buf = { 0 };
    if (orange_blob_init(&buf, 0) != 0) {
        ERROR("Failed to create new blob buffer!\n");
        lua_pushnil(L);
        return 1;
    }

    if (orange_uci_configs(&buf, session) != 0) {
        ERROR("Failed to get uci config list!\n");

        orange_blob_free(&buf);

        lua_pushnil(L);
        return 1;
    }

    if (orange_lua_blob_table_to_table(L, orange_blob_field_first_child(orange_blob_head(&buf))) != 0) {
        ERROR("Failed to put config list in lua table!\n");
    }

    orange_blob_free(&buf);

    return 1;
}

static int l_uci_get(lua_State * L) {
    const char * config_name = luaL_checkstring(L, 1);

    struct orange_session * session = orange_lua_get_session(L);
    if (session == NULL) {
        ERROR("Failed to get session!\n");
        lua_pushnil(L);
        return 1;
    }

    struct orange_blob buf = { 0 };
    if (orange_blob_init(&buf, 0) != 0) {
        ERROR("Failed to create new blob buffer!\n");
        lua_pushnil(L);
        return 1;
    }

    if (orange_uci_load_config(config_name, &buf, session) != 0) {
        ERROR("Failed to get config for: %s!\n", config_name);

        orange_blob_free(&buf);

        lua_pushnil(L);
        return 1;
    }

    if (orange_lua_blob_table_to_table(L, orange_blob_field_first_child(orange_blob_head(&buf))) != 0) {
        ERROR("Failed to put config in lua table!\n");
    }

    orange_blob_free(&buf);

    return 1;
}

static int l_uci_set(lua_State * L) {
    const char * config_name = luaL_checkstring(L, 1);
    luaL_checktype(L, 2, LUA_TTABLE);

    struct orange_session * session = orange_lua_get_session(L);
    if (session == NULL) {
        ERROR("Failed to get session!\n");
        lua_pushboolean(L, false);
        return 1;
    }

    struct orange_blob modified_config_blob = { 0 };
    if (_orange_uci_get_modified_config(L, &modified_config_blob) != 0) {
        ERROR("Failed to get modified config!\n");
        lua_pushboolean(L, false);
        return 1;
    }

    const struct orange_blob_field * modified_config_table = orange_blob_field_first_child(orange_blob_head(&modified_config_blob));
    if (modified_config_table == NULL || orange_blob_field_type(modified_config_table) != ORANGE_BLOB_FIELD_TABLE) {
        ERROR("Modified config must be passed as a table!\n");
        orange_blob_free(&modified_config_blob);
        lua_pushboolean(L, false);
        return 1;
    }

    if (orange_uci_modify_sections(config_name, modified_config_table, true, false, session) != 0) {
        ERROR("Failed to modify uci config!\n");

        orange_blob_free(&modified_config_blob);

        lua_pushboolean(L, false);
        return 1;
    }

    orange_blob_free(&modified_config_blob);

    lua_pushboolean(L, true);
    return 1;
}

static int l_uci_add(lua_State * L) {
    const char * config_name = luaL_checkstring(L, 1);
    luaL_checktype(L, 2, LUA_TBOOLEAN);
    const bool exist_ok = (bool)(lua_toboolean(L, 2));
    luaL_checktype(L, 3, LUA_TTABLE);

    struct orange_session * session = orange_lua_get_session(L);
    if (session == NULL) {
        ERROR("Failed to get session!\n");
        lua_pushboolean(L, false);
        return 1;
    }

    struct orange_blob modified_config_blob = { 0 };
    if (_orange_uci_get_modified_config(L, &modified_config_blob) != 0) {
        ERROR("Failed to get modified config!\n");
        lua_pushboolean(L, false);
        return 1;
    }

    const struct orange_blob_field * modified_config_table = orange_blob_field_first_child(orange_blob_head(&modified_config_blob));
    if (modified_config_table == NULL || orange_blob_field_type(modified_config_table) != ORANGE_BLOB_FIELD_TABLE) {
        ERROR("Modified config must be passed as a table!\n");
        orange_blob_free(&modified_config_blob);
        lua_pushboolean(L, false);
        return 1;
    }

    if (orange_uci_modify_sections(config_name, modified_config_table, exist_ok, true, session) != 0) {
        ERROR("Failed to modify uci config!\n");

        orange_blob_free(&modified_config_blob);

        lua_pushboolean(L, false);
        return 1;
    }

    orange_blob_free(&modified_config_blob);

    lua_pushboolean(L, true);
    return 1;
}

static int l_uci_commit(lua_State * L) {
    const char * config_name = luaL_checkstring(L, 1);
    luaL_checktype(L, 2, LUA_TBOOLEAN);
    const bool overwrite = (bool)(lua_toboolean(L, 2));

    struct orange_session * session = orange_lua_get_session(L);
    if (session == NULL) {
        ERROR("Failed to get session!\n");
        lua_pushboolean(L, false);
        return 1;
    }

    if (orange_uci_commit(config_name, overwrite, session) != 0) {
        lua_pushboolean(L, false);
        return 1;
    }

    lua_pushboolean(L, true);
    return 1;
}

static int l_uci_delete(lua_State * L) {
    const char * config_name = luaL_checkstring(L, 1);
    luaL_checktype(L, 2, LUA_TTABLE);

    struct orange_session * session = orange_lua_get_session(L);
    if (session == NULL) {
        ERROR("Failed to get session!\n");
        lua_pushboolean(L, false);
        return 1;
    }

    struct orange_blob deleted_config_blob = { 0 };
    if (orange_blob_init(&deleted_config_blob, 0) != 0) {
        ERROR("Failed to create new blob buffer!\n");

        lua_pushboolean(L, false);
        return 1;
    }

    if (orange_lua_table_to_blob_table(L, &deleted_config_blob) != 0) {
        ERROR("Failed to put deleted config in blob buffer!\n");

        orange_blob_free(&deleted_config_blob);

        lua_pushboolean(L, false);
        return 1;
    }

    const struct orange_blob_field * deleted_config = orange_blob_field_first_child(orange_blob_head(&deleted_config_blob));
    if (deleted_config == NULL || orange_blob_field_type(deleted_config) != ORANGE_BLOB_FIELD_TABLE) {
        ERROR("Deletions must be passed as a table!\n");

        orange_blob_free(&deleted_config_blob);

        lua_pushboolean(L, false);
        return 1;
    }


    if (orange_uci_delete_sections(config_name, deleted_config, session) != 0) {
        ERROR("Failed to modify uci config!\n");

        orange_blob_free(&deleted_config_blob);

        lua_pushboolean(L, false);
        return 1;
    }

    orange_blob_free(&deleted_config_blob);

    lua_pushboolean(L, true);
    return 1;
}

void orange_lua_publish_uci_api(lua_State * L) {
    lua_newtable(L);

    lua_pushstring(L, "configs");
    lua_pushcfunction(L, l_uci_configs);
    lua_settable(L, -3);

    lua_pushstring(L, "get");
    lua_pushcfunction(L, l_uci_get);
    lua_settable(L, -3);

    lua_pushstring(L, "set");
    lua_pushcfunction(L, l_uci_set);
    lua_settable(L, -3);

    lua_pushstring(L, "add");
    lua_pushcfunction(L, l_uci_add);
    lua_settable(L, -3);

    lua_pushstring(L, "commit");
    lua_pushcfunction(L, l_uci_commit);
    lua_settable(L, -3);

    lua_pushstring(L, "delete");
    lua_pushcfunction(L, l_uci_delete);
    lua_settable(L, -3);

    lua_setglobal(L, "UCI");
}