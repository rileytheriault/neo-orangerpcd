//
// Created by Riley J. Theriault (she/her) on 12/1/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_LUA_API_IWINFO_H
#define ORANGERPCD_LUA_API_IWINFO_H

// ReSharper disable once CppUnusedIncludeDirective
#include "config.h"

#ifdef ORANGE_WITH_IWINFO
#ifdef ORANGE_WITH_LUA_IWINFO_API

#include "lua.h"

void orange_lua_publish_iwinfo_api(lua_State * L);

#endif
#endif

#endif //ORANGERPCD_LUA_API_IWINFO_H
