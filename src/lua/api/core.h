//
// Created by Riley J. Theriault (she/her) on 10/30/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_CORE_H
#define ORANGERPCD_CORE_H

#include "config.h"

#ifdef ORANGE_WITH_DEPRECATED_LUA_API

#include <lua.h>

void orange_lua_publish_core_api(lua_State * L);

#endif //ORANGE_WITH_DEPRECATED_LUA_API

#endif //ORANGERPCD_CORE_H
