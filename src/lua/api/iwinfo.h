//
// Created by Riley J. Theriault (she/her) on 12/1/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_IWINFO_H
#define ORANGERPCD_IWINFO_H

// ReSharper disable once CppUnusedIncludeDirective
#include "config.h"

#ifdef ORANGE_WITH_IWINFO

#include "lua.h"

void orange_lua_publish_iwinfo_api(lua_State * L);

#endif

#endif //ORANGERPCD_IWINFO_H
