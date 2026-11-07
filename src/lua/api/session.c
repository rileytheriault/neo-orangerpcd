//
// Created by Riley J. Theriault (she/her) on 10/30/26.
// Email: rileyjtheriault@gmail.com
//

#include "session.h"

#include <lauxlib.h>
#include <lua.h>
#include <stdbool.h>

#include "../../utils/internal.h"
#include "../../utils/string.h"

static struct orange_session * l_get_session_ptr(lua_State * L){
    lua_getglobal(L, "SESSION");
    luaL_checktype(L, -1, LUA_TTABLE);
    lua_getfield(L, -1, "_self");
    struct orange_session * self = (struct orange_session *)lua_touserdata(L, -1);
    lua_pop(L, 2); // pop JUCI and _self
    if(!self){
        ERROR("Invalid SESSION._self pointer!\n");
        return NULL;
    }
    return self;
}

// SESSION.access(scope, object, method, permission)
static int l_session_access(lua_State * L){
    struct orange_session * self = l_get_session_ptr(L);
    if(!self){
        lua_pushboolean(L, false);
        return 1;
    }
    const char * scope = luaL_checkstring(L, 1);
    const char * obj = luaL_checkstring(L, 2);
    const char * method = luaL_checkstring(L, 3);
    const char * perm = luaL_checkstring(L, 4);

    if (scope == NULL || obj == NULL || method == NULL || perm == NULL) {
        lua_pushboolean(L, false);
        return 1;
    }

    TRACE("checking access to %s %s %s %s\n", scope, obj, method, perm);

    bool has_access = false;

    if (orange_session_access(self, scope, obj, method, perm, &has_access) != 0) {
        lua_pushboolean(L, false);
        return 1;
    }

    lua_pushboolean(L, has_access);
    return 1;
}

static int l_session_get(lua_State *L){
    struct orange_session *self = l_get_session_ptr(L);
    lua_newtable(L);
    if(!self) return 1;
    lua_pushstring(L, "username"); lua_pushstring(L, self->user->username->ptr); lua_settable(L, -3);
    return 1;
}

void orange_lua_publish_session_api(lua_State *L){
    lua_newtable(L);
    lua_pushstring(L, "access"); lua_pushcfunction(L, l_session_access); lua_settable(L, -3);
    lua_pushstring(L, "get"); lua_pushcfunction(L, l_session_get); lua_settable(L, -3);
    lua_setglobal(L, "SESSION");
}

void orange_lua_set_session(lua_State *L, struct orange_session *self){
    lua_getglobal(L, "SESSION");
    luaL_checktype(L, -1, LUA_TTABLE);
    lua_pushstring(L, "_self"); lua_pushlightuserdata(L, self); lua_settable(L, -3);
    lua_pop(L, 1);
}