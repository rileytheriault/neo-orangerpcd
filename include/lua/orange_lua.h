/** :ms-top-comment
*
* REWRITTEN BY: Riley J. Theriault (she/her) in 2026
* EMAIL: rileyjtheriault@gmail.com
*
*          Copyright (C) 2014-2019 Martin Schröder. All rights reserved.
*
* Permission is hereby granted, free of charge, to any person obtaining a copy of
* this software and associated documentation files (the "Software"), to deal in
* the Software without restriction, including without limitation the rights to
* use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
* the Software, and to permit persons to whom the Software is furnished to do so,
* subject to the following conditions:
*
* The above copyright notice and this text, in full, shall be included in all
* copies or substantial portions of the Software.
*
* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
* IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS
* FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
* COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
* IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
* CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
**/
#ifndef ORANGERPCD_ORANGE_LUA_H
#define ORANGERPCD_ORANGE_LUA_H

#include <lua.h>

#include "blobpack/orange_blob.h"

int orange_lua_blob_table_to_table(lua_State * L, const struct orange_blob_field * table);
int orange_lua_blob_array_to_table(lua_State * L, const struct orange_blob_field * array);

bool orange_lua_format_blob_is_array(lua_State * L);

int orange_lua_table_to_blob_table(lua_State * L, struct orange_blob * blob);
int orange_lua_table_to_blob_array(lua_State * L, struct orange_blob * blob);

struct orange_session * orange_lua_get_session(lua_State * L);

#endif