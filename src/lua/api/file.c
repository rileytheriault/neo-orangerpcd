//
// Created by Riley J. Theriault (she/her) on 10/30/26.
// Email: rileyjtheriault@gmail.com
//

#include "file.h"

#include <assert.h>
#include <fcntl.h>
#include <lauxlib.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../../utils/internal.h"
#include "../../utils/base64.h"

static int l_file_write_fragment(lua_State *L){
    int n = lua_gettop(L);
    if(n != 4 || !lua_isstring(L, 1) || !lua_isnumber(L, 2) || !lua_isnumber(L, 3) || !lua_isstring(L, 4)){
        ERROR("invalid arguments to %s\n", __FUNCTION__);
        return -1;
    }
    const char *file = luaL_checkstring(L, 1);
    long unsigned int offset = luaL_checkinteger(L, 2);
    long unsigned int len = lua_tointeger(L, 3);
    const char *data = luaL_checkstring(L, 4);

    // write to the file (note: this is very innefficient but it is mostly just a proof of concept.
    int flags = O_WRONLY | O_CREAT;
    if(offset == 0) flags |= O_TRUNC;
    int fd = open(file, flags, 755);
    if(fd <= 0) {
        ERROR("could not open file '%s' for writing!\n", file);
        lua_pop(L, n);
        return -1;
    }
    lseek(fd, offset, SEEK_SET);
    int in_size = strlen(data);
    int bin_size = in_size * 2;
    char *bin = malloc(bin_size);
    assert(bin);
    int size = base64_decode(data, bin, bin_size);

    TRACE("writing %d bytes at offset %d to file. (supplied length: %lu)\n", (int)size, (int)offset, len);
    if(size != write(fd, bin, size)){
        ERROR("could not write data to file!\n");
        lua_pop(L, n);
        close(fd);
        free(bin);
        return -1;
    }
    free(bin);
    close(fd);
    lua_pop(L, n);
    return 0;
}

void orange_lua_publish_file_api(lua_State *L){
    // add fast json parsing
    lua_newtable(L);
    lua_pushstring(L, "writeFragment");
    lua_pushcfunction(L, l_file_write_fragment);
    lua_settable(L, -3);
    lua_setglobal(L, "fs");
}