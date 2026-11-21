/** :ms-top-comment
*
* REWRITTEN BY: Riley J. Theriault (she/her)
* EMAIL: rileyjtheriault@gmail.com
*
* FILE ............... src/orange_lua.c
* AUTHOR ............. Martin K. Schröder
* VERSION ............ Not tagged
* DATE ............... 2019-05-26
* GIT ................ https://github.com/mkschreder/orangerpcd
* WEBSITE ............ http://swedishembedded.com
* LICENSE ............ Swedish Embedded Open Source License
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

#include "orange_lua.h"

#include <lauxlib.h>

#include <math.h>
#include <float.h>
#include <sys/types.h>

#include "utils/internal.h"
#include "blobpack/blobpack.h"

static int _lua_put_blob_item(lua_State * L, const struct orange_blob_field * value) {
	switch (orange_blob_field_type(value)) {
		case ORANGE_BLOB_FIELD_STRING: {
			const char * string = orange_blob_field_get_string(value);
			if (string == NULL) {
				ERROR("_lua_put_blob_item: Null string!\n");
				lua_pushnil(L);
				return -1;
			}

			lua_pushstring(L, string);
			break;
		}
		case ORANGE_BLOB_FIELD_INT8: {
			lua_pushinteger(L, orange_blob_field_get_i8(value));
			break;
		}
		case ORANGE_BLOB_FIELD_INT16: {
			if (sizeof(lua_Integer) < sizeof(int16_t)) {
				ERROR("_lua_put_blob_item: This lua implementation does not support 16 bit integers!\n");
				lua_pushnil(L);
				break;
			}

			lua_pushinteger(L, orange_blob_field_get_i16(value));
			break;
		}
		case ORANGE_BLOB_FIELD_INT32: {
			if (sizeof(lua_Integer) < sizeof(int32_t)) {
				ERROR("_lua_put_blob_item: This lua implementation does not support 32 bit integers!\n");
				lua_pushnil(L);
				break;
			}

			lua_pushinteger(L, orange_blob_field_get_i32(value));
			break;
		}
		case ORANGE_BLOB_FIELD_INT64: {
			if (sizeof(lua_Integer) < sizeof(int64_t)) {
				ERROR("_lua_put_blob_item: This lua implementation does not support 64 bit integers!\n");
				lua_pushnil(L);
				break;
			}

			lua_pushinteger(L, orange_blob_field_get_i64(value));
			break;
		}
		case ORANGE_BLOB_FIELD_ARRAY: {
			if (orange_lua_blob_array_to_table(L, value) != 0) {
				ERROR("_lua_put_blob_item: Failed to put blob array in lua table!\n");
				return -1;
			}
			break;
		}
		case ORANGE_BLOB_FIELD_TABLE: {
			if (orange_lua_blob_table_to_table(L, value) != 0) {
				ERROR("_lua_put_blob_item: Failed to put blob table in lua table!\n");
				return -1;
			}
			break;
		}
		default: {
			ERROR("_lua_put_blob_item: Unsupported table value type!\n");
			lua_pushnil(L);
			break;
		}
	}

	return 0;
}

int orange_lua_blob_table_to_table(lua_State * L, const struct orange_blob_field * table) {
	if (L == NULL || table == NULL) {
		ERROR("orange_lua_blob_table_to_table: Param is null!\n");
		return -1;
	}

	if (orange_blob_field_type(table) != ORANGE_BLOB_FIELD_TABLE) {
		ERROR("orange_lua_blob_table_to_table: Not a table!\n");
		return -1;
	}

	lua_newtable(L);

	const struct orange_blob_field * key = NULL;
	const struct orange_blob_field * value = NULL;

	orange_blob_field_for_each_kv(table, key, value) {
		if (orange_blob_field_type(key) != ORANGE_BLOB_FIELD_STRING) {
			ERROR("orange_lua_blob_table_to_table: Table keys must be strings!\n");
			continue;
		}

		const char * key_string = orange_blob_field_get_string(key);
		if (key_string == NULL || strlen(key_string) == 0) {
			ERROR("orange_lua_blob_table_to_table: Null or empty table key!\n");
			continue;
		}

		if (lua_checkstack(L, 2 + LUA_STACK_PADDING) != 1) {
			ERROR("orange_lua_blob_table_to_table: Failed to grow lua stack!\n");
			return -1;
		}

		lua_pushstring(L, key_string);
		_lua_put_blob_item(L, value);

		lua_settable(L, -3);
	}

	return 0;
}

int orange_lua_blob_array_to_table(lua_State * L, const struct orange_blob_field * array) {
	if (L == NULL || array == NULL) {
		ERROR("orange_lua_blob_array_to_table: Param is null!\n");
		return -1;
	}

	if (orange_blob_field_type(array) != ORANGE_BLOB_FIELD_ARRAY) {
		ERROR("orange_lua_blob_array_to_table: Not an array!\n");
		return -1;
	}

	lua_newtable(L);

	const struct orange_blob_field * item = NULL;

	lua_Integer index = 1;

	orange_blob_field_for_each_child(array, item) {
		if (lua_checkstack(L, LUA_STACK_PADDING) != 1) {
			ERROR("orange_lua_blob_array_to_table: Failed to grow lua stack!\n");
			return -1;
		}

		lua_pushnumber(L, index);
		_lua_put_blob_item(L, item);

		lua_settable(L, -3);

		index++;
	}

	return 0;
}

static bool _lua_format_blob_is_array(lua_State * L) {
	lua_Integer prv = 0;
	lua_Integer cur = 0;

	lua_pushnil(L); 
	while (lua_next(L, -2)) {
		if (lua_type(L, -2) != LUA_TNUMBER && lua_type(L, -2) != LUA_TINT) {
			lua_pop(L, 2);
			return false;
		}

		cur = lua_tointeger(L, -2);

		if ((cur - 1) != prv) {
			lua_pop(L, 2);
			return false;
		}

		prv = cur;
		lua_pop(L, 1); 
	}

	return true;
}

static int _blob_put_lua_item(lua_State * L, struct orange_blob * buf) {
	switch (lua_type(L, -2)) {
		case LUA_TBOOLEAN: {
			orange_blob_put_bool(buf, lua_toboolean(L, -2));
			break;
		}
		case LUA_TINT: {
			orange_blob_put_int(buf, lua_tointeger(L, -2));
			break;
		}
		case LUA_TNUMBER: {
			if (fabs((lua_Number)(lua_tointeger(L, -2)) - lua_tonumber(L, -2)) < FLT_EPSILON) {
				orange_blob_put_int(buf, lua_tointeger(L, -2));
			} else {
				orange_blob_put_real(buf, (double)(lua_tonumber(L, -2)));
			}

			break;
		}
		case LUA_TSTRING: {
			// fallthrough
		}
		case LUA_TUSERDATA: {
			// fallthrough
		}
		case LUA_TLIGHTUSERDATA: {
			const char * string = lua_tostring(L, -2);
			if (string == NULL) {
				ERROR("_blob_put_lua_item: Null lua string!\n");
				orange_blob_put_string(buf, "");
				break;
			}

			orange_blob_put_string(buf, string);
			break;
		}
		case LUA_TTABLE: {
			lua_pushvalue(L, -2);

			if (_lua_format_blob_is_array(L)) {
				if (orange_lua_table_to_blob_array(L, buf) != 0) {
					ERROR("_blob_put_lua_item: Failed to put lua array-table in blob!\n");
					return -1;
				}
			} else {
				if (orange_lua_table_to_blob_table(L, buf) != 0) {
					ERROR("_blob_put_lua_item: Failed to put lua table in blob!\n");
					return -1;
				}
			}

			lua_pop(L, 1);
			break;
		}
		default: {
			break;
		}
	}

	return 0;
}

int orange_lua_table_to_blob_table(lua_State * L, struct orange_blob * buf) {
	if (lua_type(L, -1) != LUA_TTABLE) {
		ERROR("orange_lua_table_to_blob_table: Not a lua table!\n");
		return -1;
	}

	const orange_blob_offset_t table = orange_blob_open_table(buf);

	lua_pushnil(L);
	while (lua_next(L, -2)) {
		lua_pushvalue(L, -2);

		const char * key = luaL_checkstring(L, -1);
		if (key == NULL) {
			ERROR("orange_lua_table_to_blob_table: Key is null!\n");
			return -1;
		}

		orange_blob_put_string(buf, key);

		if (_blob_put_lua_item(L, buf) != 0) {
			ERROR("orange_lua_table_to_blob_table: Failed to put lua item in blob buffer!\n");
			return -1;
		}

		lua_pop(L, 2);
	}

	orange_blob_close_table(buf, table);

	return 0;
}

int orange_lua_table_to_blob_array(lua_State * L, struct orange_blob * buf) {
	if (lua_type(L, -1) != LUA_TTABLE) {
		ERROR("orange_lua_table_to_blob_array: Not a lua table!\n");
		return -1;
	}

	const orange_blob_offset_t array = orange_blob_open_array(buf);

	lua_pushnil(L);
	while (lua_next(L, -2) != 0) {
		lua_pushvalue(L, -2);

		if (_blob_put_lua_item(L, buf) != 0) {
			ERROR("orange_lua_table_to_blob_array: Failed to put lua item in blob buffer!\n");
			return -1;
		}

		lua_pop(L, 2);
	}

	orange_blob_close_array(buf, array);

	return 0;
}
