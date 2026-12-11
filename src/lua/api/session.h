//
// Created by Riley J. Theriault (she/her) on 10/30/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_LUA_SESSION_H
#define ORANGERPCD_LUA_SESSION_H

#include <lua.h>

#include "../../rpc/orange_session.h"

void orange_lua_publish_session_api(lua_State *L);
void orange_lua_set_session(lua_State *L, struct orange_session * self);

#endif //ORANGERPCD_LUA_SESSION_H
