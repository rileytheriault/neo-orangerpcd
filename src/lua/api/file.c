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
#include "../../utils/sha256.h"

static int l_file_write_fragment(lua_State * L){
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

static int l_file_read(lua_State * L) {
    const char * directory = luaL_checkstring(L, 1);
    const char * filename = luaL_checkstring(L, 2);

    if (directory == NULL || filename == NULL || strlen(directory) == 0 || strlen(filename) == 0) {
        ERROR("l_file_read: Param is null or empty!\n");
        lua_pushnil(L);
        return 1;
    }

    if (strstr(filename, "/") != NULL || strstr(filename, "..") != NULL) {
        ERROR("l_file_read: Filename cannot contain '/' or '..'! Directory: %s. Filename: %s\n", directory, filename);
        lua_pushnil(L);
        return 1;
    }

    if (strcmp(filename, ".") == 0) {
        ERROR("l_file_read: Can't read current directory! Not a file!\n");
        lua_pushnil(L);
        return 1;
    }

    const size_t dir_size = strlen(directory);
    const size_t filename_size = strlen(filename);
    const size_t path_size = dir_size + filename_size + 2;
    const size_t path_buf_size = path_size + 16;

    char * path = calloc(1, path_buf_size);
    if (path == NULL) {
        ERROR("l_file_read: Failed to allocate buffer for filename!\n");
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
        ERROR("l_file_read: Failed to format path!\n");

        if (path != NULL) {
            sha256_explicit_bzero(path, path_buf_size);
            free(path);
        }

        lua_pushnil(L);
        return 1;
    }

    FILE * file = fopen(path, "r");
    if (file == NULL) {
        ERROR("l_file_read: Failed to open file: %s\n", path);

        if (path != NULL) {
            sha256_explicit_bzero(path, path_buf_size);
            free(path);
        }

        lua_pushnil(L);
        return 1;
    }

    if (fseek(file, 0l, SEEK_END) != 0) {
        ERROR("l_file_read: Failed to seek file: %s\n", path);

        fclose(file);

        if (path != NULL) {
            sha256_explicit_bzero(path, path_buf_size);
            free(path);
        }

        lua_pushnil(L);
        return 1;
    }

    const long ftell_size = ftell(file);
    if (ftell_size < 0) {
        ERROR("l_file_read: Failed to get file size: %s\n", path);

        fclose(file);

        if (path != NULL) {
            sha256_explicit_bzero(path, path_buf_size);
            free(path);
        }

        lua_pushnil(L);
        return 1;
    }
    const size_t size = (size_t)(ftell_size);

    if (fseek(file, 0l, SEEK_SET) != 0) {
        ERROR("l_file_read: Failed to rewind file: %s\n", path);

        fclose(file);

        if (path != NULL) {
            sha256_explicit_bzero(path, path_buf_size);
            free(path);
        }

        lua_pushnil(L);
        return 1;
    }

    char * buffer = calloc(1, size + 1);
    if (buffer == NULL) {
        ERROR("l_file_read: Failed to allocate buffer to open file: %s\n", path);

        fclose(file);

        if (path != NULL) {
            sha256_explicit_bzero(path, path_buf_size);
            free(path);
        }

        lua_pushnil(L);
        return 1;
    }

    const size_t read_bytes = fread(buffer, 1, size, file);
    if (read_bytes != size) {
        ERROR("l_file_read: Failed to read complete file: %s\n", path);
        fclose(file);

        if (buffer != NULL) {
            sha256_explicit_bzero(buffer, size);
            free(buffer);
        }

        if (path != NULL) {
            sha256_explicit_bzero(path, path_buf_size);
            free(path);
        }

        lua_pushnil(L);
        return 1;
    }
    buffer[size] = '\0';

    lua_pushstring(L, buffer);

    fclose(file);

    if (buffer != NULL) {
        sha256_explicit_bzero(buffer, size);
        free(buffer);
    }

    if (path != NULL) {
        sha256_explicit_bzero(path, path_buf_size);
        free(path);
    }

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