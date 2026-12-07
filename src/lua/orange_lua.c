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

#include "orange_lua.h"

#include <lauxlib.h>

#include <math.h>
#include <float.h>
#include <sys/types.h>

#include "utils/internal.h"
#include "blobpack/orange_blob.h"

static int _lua_put_blob_item(lua_State * L, const struct orange_blob_field * value) {
	switch (orange_blob_field_type(value)) {
		case ORANGE_BLOB_FIELD_STRING: {
			const char * string = orange_blob_field_get_string(value);
			if (string == NULL) {
				ERROR("Null string!\n");
				lua_pushnil(L);
				return -1;
			}

			lua_pushstring(L, string);
			break;
		}
		case ORANGE_BLOB_FIELD_BOOL: {
			lua_pushboolean(L, orange_blob_field_get_bool(value));
			break;
		}
		case ORANGE_BLOB_FIELD_INT8: {
			lua_pushinteger(L, orange_blob_field_get_i8(value));
			break;
		}
		case ORANGE_BLOB_FIELD_INT16: {
			if (orange_blob_field_flag(value)) {
				const uint16_t val = orange_blob_field_get_u16(value);

				if (sizeof(lua_Integer) < sizeof(int32_t)) {
					if (val <= INT16_MAX) {
						lua_pushinteger(L, (lua_Integer)(val));
						break;
					}

					ERROR("This lua implementation does not support 16 bit unsigned integers! Value would overflow a 16 bit signed integer (max supported)!\n");
					lua_pushnil(L);
					break;
				}

				lua_pushinteger(L, (lua_Integer)(val));
				break;
			}

			lua_pushinteger(L, orange_blob_field_get_i16(value));
			break;
		}
		case ORANGE_BLOB_FIELD_INT32: {
			if (orange_blob_field_flag(value)) {
				const uint32_t val = orange_blob_field_get_u32(value);

				if (sizeof(lua_Integer) < sizeof(int64_t)) {
					if (sizeof(lua_Integer) < sizeof(int32_t)) {
						if (val <= INT16_MAX) {
							lua_pushinteger(L, (lua_Integer)(val));
							break;
						}

						ERROR("This lua implementation does not support 32 bit unsigned integers! Value would overflow a 16 bit signed integer (max supported)!\n");
						lua_pushnil(L);
						break;
					}

					if (val <= INT32_MAX) {
						lua_pushinteger(L, (lua_Integer)(val));
						break;
					}

					ERROR("This lua implementation does not support 32 bit unsigned integers! Value would overflow a 32 bit signed integer (max supported)!\n");
					lua_pushnil(L);
					break;
				}

				lua_pushinteger(L, (lua_Integer)(val));
				break;
			}

			const int32_t val = orange_blob_field_get_i32(value);

			if (sizeof(lua_Integer) < sizeof(int32_t)) {
				if (val <= INT16_MAX && val >= INT16_MIN) {
					lua_pushinteger(L, (lua_Integer)(val));
					break;
				}

				ERROR("This lua implementation does not support 32 bit signed integers! Value would overflow a 16 bit signed integer (max supported)!\n");
				lua_pushnil(L);
				break;
			}

			lua_pushinteger(L, val);
			break;
		}
		case ORANGE_BLOB_FIELD_INT64: {
			if (orange_blob_field_flag(value)) {
				const uint64_t val = orange_blob_field_get_u64(value);

				if (sizeof(lua_Integer) < sizeof(int64_t)) {
					if (sizeof(lua_Integer) < sizeof(int32_t)) {
						if (val <= INT16_MAX) {
							lua_pushinteger(L, (lua_Integer)(val));
							break;
						}

						ERROR("This lua implementation does not support 64 bit unsigned integers! Value would overflow a 16 bit signed integer (max supported)!\n");
						lua_pushnil(L);
						break;
					}

					if (val <= INT32_MAX) {
						lua_pushinteger(L, (lua_Integer)(val));
						break;
					}

					ERROR("This lua implementation does not support 64 bit unsigned integers! Value would overflow a 32 bit signed integer (max supported)!\n");
					lua_pushnil(L);
					break;
				}

				if (val <= INT64_MAX) {
					lua_pushinteger(L, (lua_Integer)(val));
					break;
				}

				ERROR("64 bit unsigned integer value would overflow a 64 bit signed integer (max supported)!\n");
				lua_pushnil(L);
				break;
			}

			const int64_t val = orange_blob_field_get_i64(value);

			if (sizeof(lua_Integer) < sizeof(int64_t)) {
				if (sizeof(lua_Integer) < sizeof(int32_t)) {
					if (val <= INT16_MAX && val >= INT16_MIN) {
						lua_pushinteger(L, (lua_Integer)(val));
						break;
					}

					ERROR("This lua implementation does not support 64 bit signed integers! Value would overflow a 16 bit signed integer (max supported)!\n");
					lua_pushnil(L);
					break;
				}

				if (val <= INT32_MAX && val >= INT32_MIN) {
					lua_pushinteger(L, (lua_Integer)(val));
					break;
				}

				ERROR("This lua implementation does not support 64 bit signed integers! Value would overflow a 32 bit signed integer (max supported)!\n");
				lua_pushnil(L);
				break;
			}

			lua_pushinteger(L, val);
			break;
		}
		case ORANGE_BLOB_FIELD_ARRAY: {
			if (orange_lua_blob_array_to_table(L, value) != 0) {
				ERROR("Failed to put blob array in lua table!\n");
				return -1;
			}
			break;
		}
		case ORANGE_BLOB_FIELD_TABLE: {
			if (orange_lua_blob_table_to_table(L, value) != 0) {
				ERROR("Failed to put blob table in lua table!\n");
				return -1;
			}
			break;
		}
		case ORANGE_BLOB_FIELD_NULL: {
			lua_pushnil(L);
			break;
		}
		default: {
			ERROR("Unsupported table value type!\n");
			lua_pushnil(L);
			break;
		}
	}
	
	return 0;
}

int orange_lua_blob_table_to_table(lua_State * L, const struct orange_blob_field * table) {
	if (L == NULL || table == NULL) {
		ERROR("Param is null!\n");
		return -1;
	}

	if (orange_blob_field_type(table) != ORANGE_BLOB_FIELD_TABLE) {
		ERROR("Not a table!\n");
		return -1;
	}

	lua_newtable(L);

	const struct orange_blob_field * key = NULL;
	const struct orange_blob_field * value = NULL;

	orange_blob_field_for_each_kv(table, key, value) {
		if (orange_blob_field_type(key) != ORANGE_BLOB_FIELD_STRING) {
			ERROR("Table keys must be strings!\n");
			continue;
		}

		const char * key_string = orange_blob_field_get_string(key);
		if (key_string == NULL || strlen(key_string) == 0) {
			ERROR("Null or empty table key!\n");
			continue;
		}

		if (lua_checkstack(L, 32) != 1) {
			ERROR("Failed to grow lua stack!\n");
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
		ERROR("Param is null!\n");
		return -1;
	}

	if (orange_blob_field_type(array) != ORANGE_BLOB_FIELD_ARRAY) {
		ERROR("Not an array!\n");
		return -1;
	}

	lua_newtable(L);

	const struct orange_blob_field * item = NULL;

	lua_Integer index = 1;

	orange_blob_field_for_each_child(array, item) {
		if (lua_checkstack(L, 32) != 1) {
			ERROR("Failed to grow lua stack!\n");
			return -1;
		}

		lua_pushinteger(L, index);
		_lua_put_blob_item(L, item);

		lua_settable(L, -3);

		index++;
	}

	return 0;
}

bool orange_lua_format_blob_is_array(lua_State * L) {
	lua_Integer prv = 0;
	lua_Integer cur = 0;

	lua_pushnil(L); 
	while (lua_next(L, -2)) {
		if (lua_type(L, -2) != LUA_TINT && lua_type(L, -2) != LUA_TNUMBER) {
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

static int _blob_put_lua_item(lua_State * L, struct orange_blob * blob) {
	switch (lua_type(L, -2)) {
		case LUA_TBOOLEAN: {
			if (orange_blob_put_bool(blob, lua_toboolean(L, -2)) == NULL) {
				return -1;
			}
			break;
		}
		case LUA_TINT: {
			if (orange_blob_put_int(blob, lua_tointeger(L, -2)) == NULL) {
				return -1;
			}
			break;
		}
		case LUA_TNUMBER: {
			if (fabs((lua_Number)(lua_tointeger(L, -2)) - lua_tonumber(L, -2)) < FLT_EPSILON) {
				if (orange_blob_put_int(blob, lua_tointeger(L, -2)) == NULL) {
					return -1;
				}
			} else {
				if (orange_blob_put_real(blob, (double)(lua_tonumber(L, -2))) == NULL) {
					return -1;
				}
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
				if (orange_blob_put_string(blob, "") == NULL) {
					return -1;
				}
				break;
			}

			if (orange_blob_put_string(blob, string) == NULL) {
				return -1;
			}
			break;
		}
		case LUA_TTABLE: {
			lua_pushvalue(L, -2);

			if (orange_lua_format_blob_is_array(L)) {
				if (orange_lua_table_to_blob_array(L, blob) != 0) {
					ERROR("Failed to put lua array-table in blob!\n");
					return -1;
				}
			} else {
				if (orange_lua_table_to_blob_table(L, blob) != 0) {
					ERROR("Failed to put lua table in blob!\n");
					return -1;
				}
			}

			lua_pop(L, 1);
			break;
		}
		case LUA_TNIL: {
			if (orange_blob_put_null(blob) == NULL) {
				return -1;
			}

			break;
		}
		default: {
			break;
		}
	}

	return 0;
}

int orange_lua_table_to_blob_table(lua_State * L, struct orange_blob * blob) {
	if (lua_type(L, -1) != LUA_TTABLE) {
		ERROR("Not a lua table!\n");
		return -1;
	}

	const orange_blob_offset_t table = orange_blob_open_table(blob);

	lua_pushnil(L);
	while (lua_next(L, -2)) {
		lua_pushvalue(L, -2);

		const char * key = luaL_checkstring(L, -1);
		if (key == NULL) {
			ERROR("Key is null!\n");
			return -1;
		}

		orange_blob_put_string(blob, key);

		if (_blob_put_lua_item(L, blob) != 0) {
			ERROR("Failed to put lua item in blob buffer!\n");
			return -1;
		}

		lua_pop(L, 2);
	}

	orange_blob_close_table(blob, table);

	return 0;
}

int orange_lua_table_to_blob_array(lua_State * L, struct orange_blob * blob) {
	if (lua_type(L, -1) != LUA_TTABLE) {
		ERROR("Not a lua table!\n");
		return -1;
	}

	const orange_blob_offset_t array = orange_blob_open_array(blob);
	if (array == ORANGE_BLOB_INVALID_OFFSET) {
		return -1;
	}

	lua_pushnil(L);
	while (lua_next(L, -2) != 0) {
		lua_pushvalue(L, -2);

		if (_blob_put_lua_item(L, blob) != 0) {
			ERROR("Failed to put lua item in blob buffer!\n");
			return -1;
		}

		lua_pop(L, 2);
	}

	orange_blob_close_array(blob, array);

	return 0;
}

struct orange_session * orange_lua_get_session(lua_State * L) {
	lua_getglobal(L, "SESSION");
	luaL_checktype(L, -1, LUA_TTABLE);

	lua_getfield(L, -1, "_self");
	struct orange_session * self = (struct orange_session *)(lua_touserdata(L, -1));
	lua_pop(L, 2);

	if (self == NULL) {
		ERROR("Invalid SESSION._self pointer!\n");
		return NULL;
	}

	return self;
}
