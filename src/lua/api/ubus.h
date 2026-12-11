//
// Created by Riley J. Theriault (she/her) on 10/30/26.
// Email: rileyjtheriault@gmail.com
//


#ifndef ORANGERPCD_UBUS_H
#define ORANGERPCD_UBUS_H

#include "config.h"

#ifdef ORANGE_WITH_UBUS

#ifndef UBUS_TIMEOUT
#define UBUS_TIMEOUT 5000
#endif

#include <lua.h>

void orange_lua_publish_ubus_api(lua_State * L);

#endif //ORANGE_WITH_UBUS

#endif //ORANGERPCD_UBUS_H

