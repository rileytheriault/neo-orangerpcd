//
// Created by Riley J. Theriault (she/her) on 10/30/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_UBUS_H
#define ORANGERPCD_UBUS_H

#define UBUS_TIMEOUT 60000

#include <lua.h>

void orange_lua_publish_ubus_api(lua_State * L);
void orange_lua_init_ubus_api();

#endif //ORANGERPCD_UBUS_H
