//
// Created by Riley J. Theriault (she/her) on 10/30/26.
// Email: rileyjtheriault@gmail.com
//

#include "file.h"

#include <lauxlib.h>

#include <assert.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../../../include/utils/encoding/base64.h"
#include "internal.h"
#include "../../../include/crypto/sha256.h"

// TODO: Rewrite this old code and implement a proper filesystem API
static int l_file_write_fragment(lua_State * L){
    int n = lua_gettop(L);
    if(n != 4 || !lua_isstring(L, 1) || !lua_isnumber(L, 2) || !lua_isnumber(L, 3) || !lua_isstring(L, 4)){
        ERROR("invalid arguments to %s\n", __FUNCTION__);
        lua_pushboolean(L, false);
        return 1;
    }
    const char *file = luaL_checkstring(L, 1);
    long unsigned int offset = luaL_checkinteger(L, 2);
    long unsigned int len = lua_tointeger(L, 3);
    const char *data = luaL_checkstring(L, 4);

    uint8_t * decoded = NULL;
    size_t decoded_len = 0;
    if (base64_decode(data, strlen(data), &decoded, &decoded_len) != 0) {
        ERROR("Failed to decode base64!\n");
        lua_pushboolean(L, false);
        return 1;
    }

    int flags = O_WRONLY | O_CREAT;
    if(offset == 0) flags |= O_TRUNC;
    int fd = open(file, flags, 755);
    if(fd <= 0) {
        free(decoded);
        ERROR("could not open file '%s' for writing!\n", file);
        lua_pushboolean(L, false);
        return 1;
    }
    lseek(fd, offset, SEEK_SET);

    TRACE("writing %d bytes at offset %d to file. (supplied length: %lu)\n", (int)decoded_len, (int)offset, len);
    if(write(fd, decoded, decoded_len)){
        ERROR("could not write data to file!\n");
        lua_pop(L, n);
        close(fd);
        return -1;
    }
    close(fd);
    lua_pop(L, n);
    return 0;
}

static int l_file_read(lua_State * L) {
    const char * directory = luaL_checkstring(L, 1);
    const char * filename = luaL_checkstring(L, 2);

    if (directory == NULL || filename == NULL || strlen(directory) == 0 || strlen(filename) == 0) {
        ERROR("Param is null or empty!\n");
        lua_pushnil(L);
        return 1;
    }

    if (strstr(filename, "/") != NULL || strstr(filename, "..") != NULL) {
        ERROR("Filename cannot contain '/' or '..'! Directory: %s. Filename: %s\n", directory, filename);
        lua_pushnil(L);
        return 1;
    }

    if (strcmp(filename, ".") == 0) {
        ERROR("Can't read current directory! Not a file!\n");
        lua_pushnil(L);
        return 1;
    }

    const size_t dir_size = strlen(directory);
    const size_t filename_size = strlen(filename);
    const size_t path_size = dir_size + filename_size + 2;
    const size_t path_buf_size = path_size + 16;

    char * path = calloc(1, path_buf_size);
    if (path == NULL) {
        ERROR("Failed to allocate buffer for filename!\n");
        lua_pushnil(L);
        return 1;
    }

    int snprintf_ret = -1;

    if (directory[dir_size - 1] == '/') {
        snprintf_ret = snprintf(path, path_size, "%s%s", directory, filename);
    } else {
        snprintf_ret = snprintf(path, path_size, "%s/%s", directory, filename);
    }

    if (snprintf_ret < 0 || snprintf_ret > path_size) {
        ERROR("Failed to format path!\n");

        sha256_explicit_bzero(path, path_buf_size);
        free(path);

        lua_pushnil(L);
        return 1;
    }

    FILE * file = fopen(path, "r");
    if (file == NULL) {
        ERROR("Failed to open file: %s\n", path);

        sha256_explicit_bzero(path, path_buf_size);
        free(path);

        lua_pushnil(L);
        return 1;
    }

    sha256_explicit_bzero(path, path_buf_size);
    free(path);

    if (fseek(file, 0l, SEEK_END) != 0) {
        ERROR("Failed to seek file: %s\n", path);

        fclose(file);

        lua_pushnil(L);
        return 1;
    }

    const long ftell_size = ftell(file);
    if (ftell_size < 0) {
        ERROR("Failed to get file size: %s\n", path);

        fclose(file);

        lua_pushnil(L);
        return 1;
    }
    const size_t size = (size_t)(ftell_size);

    if (fseek(file, 0l, SEEK_SET) != 0) {
        ERROR("Failed to rewind file: %s\n", path);

        fclose(file);

        lua_pushnil(L);
        return 1;
    }

    char * buffer = calloc(1, size + 1);
    if (buffer == NULL) {
        ERROR("Failed to allocate buffer to open file: %s\n", path);

        fclose(file);

        lua_pushnil(L);
        return 1;
    }

    const size_t read_bytes = fread(buffer, 1, size, file);
    if (read_bytes != size) {
        ERROR("Failed to read complete file: %s\n", path);

        fclose(file);

        sha256_explicit_bzero(buffer, size);
        free(buffer);

        lua_pushnil(L);
        return 1;
    }
    buffer[size] = '\0';

    lua_pushstring(L, buffer);

    fclose(file);

    sha256_explicit_bzero(buffer, size);
    free(buffer);

    sha256_explicit_bzero(path, path_buf_size);
    free(path);

    return 1;
}

void orange_lua_publish_file_api(lua_State *L){
    // add fast json parsing
    lua_newtable(L);
    lua_pushstring(L, "writeFragment");
    lua_pushcfunction(L, l_file_write_fragment);
    lua_settable(L, -3);
    lua_setglobal(L, "fs");

    lua_newtable(L);
    lua_pushstring(L, "read");
    lua_pushcfunction(L, l_file_read);
    lua_settable(L, -3);
    lua_setglobal(L, "FILE");
}