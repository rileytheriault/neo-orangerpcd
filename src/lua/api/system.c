//
// Created by Riley J. Theriault (she/her) on 12/4/26.
// Email: rileyjtheriault@gmail.com
//

#include "system.h"

#include <lauxlib.h>
#include <stdbool.h>
#include <unistd.h>
#include <sys/reboot.h>

#include "utils/internal.h"

static int l_system_reboot(lua_State * L) {
    const pid_t pid = fork();
    if (pid < 0) {
        ERROR("Fork failed!\n");
        lua_pushboolean(L, false);
        return 1;
    }

    if (pid == 0) {
        sync();
        sleep(2);
        reboot(RB_AUTOBOOT);
        while (true) {

        }
    }

    lua_pushboolean(L, true);
    return 1;
}

void orange_lua_publish_system_api(lua_State * L) {
    lua_newtable(L);

    lua_pushstring(L, "reboot");
    lua_pushcfunction(L, l_system_reboot);
    lua_settable(L, -3);

    lua_setglobal(L, "SYSTEM");
}