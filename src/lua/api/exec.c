//
// Created by Riley J. Theriault (she/her) on 11/8/26.
// Email: rileyjtheriault@gmail.com
//

#include "exec.h"
#include "shared/exec.h"

#include <lauxlib.h>

#include <errno.h>
#include <stdbool.h>
#include <stdlib.h>

#include "blobpack/orange_blob.h"
#include "lua/orange_lua.h"
#include "internal.h"
#include "../../../include/crypto/sha256.h"

static int l_exec(lua_State * L) {
    const char * path = luaL_checkstring(L, 1);
    luaL_checktype(L, 2, LUA_TTABLE);

    struct orange_blob argv_blob = { 0 };
    if (orange_blob_init(&argv_blob, 0) != 0) {
        ERROR("Failed to initialize blob buffer!\n");

        lua_pushnil(L);
        return 1;
    }

    if (orange_lua_table_to_blob_array(L, &argv_blob) != 0) {
        ERROR("Failed to put args into blob array!\n");

        orange_blob_free(&argv_blob);

        lua_pushnil(L);
        return 1;
    }

    const struct orange_blob_field * argv_array = orange_blob_field_first_child(orange_blob_head(&argv_blob));

    int argc = 0;
    const struct orange_blob_field * arg = NULL;

    orange_blob_field_for_each_child(argv_array, arg) {
        if (orange_blob_field_type(arg) != ORANGE_BLOB_FIELD_STRING) {
            ERROR("Arguments must be strings!\n");

            orange_blob_free(&argv_blob);

            lua_pushnil(L);
            return 1;
        }

        argc++;
    }

    char ** argv = calloc(argc + 2, sizeof(char *));
    if (argv == NULL) {
        ERROR("Failed to allocate argument list!\n");

        orange_blob_free(&argv_blob);

        lua_pushnil(L);
        return 1;
    }

    int i = 0;
    orange_blob_field_for_each_child(argv_array, arg) {
        argv[i] = (char *)(orange_blob_field_get_string(arg));
        i++;
    }
    argv[i] = NULL;

    char * const envp[] = {
        "PATH=/usr/bin:/bin:/usr/sbin:/sbin",
        NULL
    };

    char stdout_buf[ORANGE_EXEC_STDOUT_MAX];
    char stderr_buf[ORANGE_EXEC_STDERR_MAX];
    stdout_buf[0] = '\0';
    stderr_buf[0] = '\0';

    const int exit_code = orange_exec(path, argv, (char * const *)(envp), stdout_buf,
        sizeof(stdout_buf), stderr_buf, sizeof(stderr_buf));

    free(argv);
    orange_blob_free(&argv_blob);

    lua_pushinteger(L, exit_code);
    lua_pushstring(L, stdout_buf);
    lua_pushstring(L, stderr_buf);

    sha256_explicit_bzero(stdout_buf, ORANGE_EXEC_STDOUT_MAX);
    sha256_explicit_bzero(stderr_buf, ORANGE_EXEC_STDERR_MAX);

    return 3;
}

void orange_lua_publish_exec_api(lua_State * L) {
    lua_newtable(L);

    lua_pushstring(L, "run");
    lua_pushcfunction(L, l_exec);
    lua_settable(L, -3);

    lua_setglobal(L, "EXEC");
}