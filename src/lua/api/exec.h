//
// Created by Riley J. Theriault (she/her) on 11/8/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_EXEC_H
#define ORANGERPCD_EXEC_H

#include <lua.h>

#define ORANGE_LUA_EXEC_TIMEOUT 5000
#define ORANGE_LUA_EXEC_STDOUT_MAX 8192
#define ORANGE_LUA_EXEC_STDERR_MAX 4096

void orange_lua_publish_exec_api(lua_State * L);

#endif //ORANGERPCD_EXEC_H
