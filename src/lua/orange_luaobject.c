/** :ms-top-comment
*
* REWRITTEN BY: Riley J. Theriault (she/her)
* EMAIL: rileyjtheriault@gmail.com
*
* FILE ............... src/orange_luaobject.c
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

#include "orange_luaobject.h"

#include <lualib.h>
#include <lauxlib.h>

#include <dirent.h>
#include <pthread.h>

// ReSharper disable once CppUnusedIncludeDirective
#include "api/core.h"
#include "api/exec.h"
#include "api/file.h"
#include "api/hash.h"
#include "api/json.h"
#include "api/session.h"
#include "api/ubus.h"
#include "api/uci.h"

#include "utils/internal.h"
#include "orange_lua.h"

#define JUCI_LUA_LIB_PATH "/usr/lib/orange/lib/"

static lua_State * _luaobject_create_lua_state() {
	lua_State * L = luaL_newstate();
	if (L == NULL) {
		ERROR("_luaobject_create_lua_state: Failed to create new lua state!\n");
		return NULL;
	}

	orange_lua_publish_json_api(L);
	orange_lua_publish_file_api(L);
	orange_lua_publish_session_api(L);
#ifdef ORANGE_WITH_DEPRECATED_LUA_API
	orange_lua_publish_core_api(L);
#endif
#ifdef ORANGE_WITH_UBUS
	orange_lua_publish_ubus_api(L);
#endif
	orange_lua_publish_uci_api(L);
	orange_lua_publish_exec_api(L);
	orange_lua_publish_hash_api(L);

	return L; 
}

int orange_luaobject_new(struct orange_luaobject * self, const char * name) {
	if (self == NULL || name == NULL) {
		ERROR("orange_luaobject_new: Param is null!\n");
		return -1;
	}

	self->lua = _luaobject_create_lua_state();
	if (self->lua == NULL) {
		ERROR("orange_luaobject_new: Failed to create new lua state!\n");

		free(self);

		return -1;
	}

	self->name = strdup(name);
	if (self->name == NULL) {
		ERROR("orange_luaobject_new: Failed to strdup plugin name!\n");

		orange_luaobject_free_state(self);
		free(self);

		return -1;
	}

	if (orange_blob_init(&self->signature, 0) != 0) {
		ERROR("orange_luaobject_new: Failed to initialize signature blob!\n");

		free(self->name);
		self->name = NULL;
		orange_luaobject_free_state(self);
		free(self);

		return -1;
	}

	luaL_openlibs(self->lua);

	const char * dirs[] = {
		getenv("JUCI_LUA_LIB_PATH"),
		JUCI_LUA_LIB_PATH
	};

	const char * lua_libs_path = NULL;
	for (size_t i = 0; i < 2; ++i) {
		if (dirs[i] == NULL) {
			continue;
		}

		DIR * lib_directory = opendir(dirs[i]);
		if (lib_directory != NULL) {
			closedir(lib_directory);

			lua_libs_path = dirs[i];

			break;
		}
	}

	if (lua_libs_path != NULL) {
		lua_getglobal(self->lua, "package");
		lua_getfield(self->lua, -1, "path");

		char new_path[PATH_MAX];
		const int snprintf_ret = snprintf(new_path, sizeof(new_path), "%s/?.lua;%s/orange/?.lua;%s;?.lua", lua_libs_path, lua_libs_path, lua_tostring(self->lua, -1));

		if (snprintf_ret < 0 || snprintf_ret > sizeof(new_path)) {
			ERROR("orange_luaobject_new: Failed to format lua library path in buffer!\n");

			orange_blob_free(&self->signature);
			free(self->name);
			self->name = NULL;
			orange_luaobject_free_state(self);
			free(self);

			return -1;
		}

		lua_pop(self->lua, 1);
		lua_pushstring(self->lua, new_path);
		lua_setfield(self->lua, -2, "path");
		lua_pop(self->lua, 1);
	}

	pthread_mutex_init(&self->lock, NULL);

	return 0;
}

int orange_luaobject_free_state(struct orange_luaobject * self) {
	if (self == NULL) {
		ERROR("orange_luaobject_free_state: Self is null!\n");
		return -1;
	}

	if (self->lua == NULL) {
		ERROR("orange_luaobject_free_state: Lua state is null!\n");
		return -1;
	}

	lua_close(self->lua);
	self->lua = NULL;

	return 0;
}

int orange_luaobject_delete(struct orange_luaobject * self){
	if (self == NULL) {
		ERROR("orange_luaobject_delete: Self is null!\n");
		return -1;
	}

	if (orange_luaobject_free_state(self) != 0) {
		ERROR("orange_luaobject_delete: Failed to free lua state!\n");
	}

	if (self->signature.buffer != NULL) { // In case the plugin hasn't been loaded yet
		orange_blob_free(&self->signature);
	}

	free(self->name);
	self->name = NULL;

	pthread_mutex_destroy(&self->lock);

	return 0;
}

int orange_luaobject_load(struct orange_luaobject * self, const char * file, struct orange_blob * signatures) {
	pthread_mutex_lock(&self->lock); 

	if(!self->lua) self->lua = _luaobject_create_lua_state();

	if (luaL_loadfile(self->lua, file) != 0) {
		ERROR("orange_luaobject_load: Failed to load plugin: %s\n", lua_tostring(self->lua, -1));
		pthread_mutex_unlock(&self->lock); 
		return -1; 
	}

	if(lua_pcall(self->lua, 0, 1, 0) != 0){
		ERROR("orange_luaobject_load: Failed to run plugin: %s\n", lua_tostring(self->lua, -1));
		pthread_mutex_unlock(&self->lock); 
		return -1; 
	}

	orange_blob_offset_t method_table = ORANGE_BLOB_INVALID_OFFSET;

	if (signatures != NULL) {
		orange_blob_put_string(signatures, self->name);
		method_table = orange_blob_open_table(signatures);
	}
	// this just dumps the returned object
	lua_pushnil(self->lua);
	const orange_blob_offset_t root = orange_blob_open_table(&self->signature);
	while(lua_next(self->lua, -2)){
		lua_pop(self->lua, 1); 
		const char * k = lua_tostring(self->lua, -1);

		{
			orange_blob_put_string(&self->signature, k);
			const orange_blob_offset_t m = orange_blob_open_array(&self->signature);
			orange_blob_close_array(&self->signature, m);
		}

		if (signatures != NULL) {
			orange_blob_put_string(signatures, k);
			const orange_blob_offset_t m = orange_blob_open_array(signatures);
			orange_blob_close_array(signatures, m);
		}
	}
	orange_blob_close_table(&self->signature, root);

	if (signatures != NULL) {
		orange_blob_close_table(signatures, method_table);
	}

	pthread_mutex_unlock(&self->lock); 
	return 0; 
}

int orange_luaobject_call(struct orange_luaobject *self, struct orange_session *session, const char *method, const struct orange_blob_field *in, struct orange_blob *out){
	if(!self || !self->lua) return -1; 
	
	char errbuf[255];

	pthread_mutex_lock(&self->lock); 
	// set self pointer of the global lua session object to point to current session
	orange_lua_set_session(self->lua, session); 

	// first item on lua stack should always be the table that was returned when the file was run at load time
	if(lua_type(self->lua, -1) != LUA_TTABLE) {
		ERROR("lua state is broken. No table on stack!\n");

		orange_blob_put_string(out, "error"); 
		orange_blob_offset_t t = orange_blob_open_table(out); 
		orange_blob_put_string(out, "str"); 
		snprintf(errbuf, sizeof(errbuf), "Lua backend state is broken! This should never happen!"); // TODO: get some kind of description from lua?
		orange_blob_put_string(out, errbuf);
		orange_blob_put_string(out, "code");
		orange_blob_put_int(out, lua_tointeger(self->lua, -1));
		orange_blob_close_table(out, t); 

		pthread_mutex_unlock(&self->lock); 
		return -1; 
	}

	// we get the field indexed by supplied method from our lua object
	lua_getfield(self->lua, -1, method); 
	if(!lua_isfunction(self->lua, -1)){
		snprintf(errbuf, sizeof(errbuf), "Can not call %s on %s: field is not a function!", method, self->name);
		ERROR("%s\n", errbuf);

		orange_blob_put_string(out, "error"); 
		orange_blob_offset_t t = orange_blob_open_table(out); 
		orange_blob_put_string(out, "str"); 
		orange_blob_put_string(out, errbuf);
		orange_blob_put_string(out, "code"); 
		orange_blob_put_int(out, lua_tointeger(self->lua, -1));
		orange_blob_close_table(out, t); 

		pthread_mutex_unlock(&self->lock); 
		return -1; 
	}

	// arguments are either supplied by the user or an empty table
	if(in) orange_lua_blob_table_to_table(self->lua, in);
	else lua_newtable(self->lua); 

	// call the method that we previously poped out of the table
	if(lua_pcall(self->lua, 1, 1, 0) != 0){
		snprintf(errbuf, sizeof(errbuf), "error calling %s: %s", method, lua_tostring(self->lua, -1));
		ERROR("%s\n", errbuf);

		orange_blob_put_string(out, "error"); 
		orange_blob_offset_t t = orange_blob_open_table(out); 
		orange_blob_put_string(out, "str"); 
		orange_blob_put_string(out, errbuf); 
		orange_blob_put_string(out, "code"); 
		orange_blob_put_int(out, lua_tointeger(self->lua, -1));
		orange_blob_close_table(out, t); 
		pthread_mutex_unlock(&self->lock); 
		return -1; 
	}

	// support both table response and an error code response. 
	// if lua method returns a number then it is always treated as an error code
	if(lua_type(self->lua, -1) == LUA_TTABLE) {
		orange_blob_put_string(out, "result");
		orange_lua_table_to_blob_table(self->lua, out);
	} else if(lua_type(self->lua, -1) == LUA_TNUMBER){
		orange_blob_put_string(out, "error"); 
		const orange_blob_offset_t t = orange_blob_open_table(out);
		orange_blob_put_string(out, "str");
		orange_blob_put_string(out, "Lua function returned error."); // if your intention is to return a success, always return an object. Even an empty one: {}
		orange_blob_put_string(out, "code"); 
		orange_blob_put_int(out, lua_tointeger(self->lua, -1));
		orange_blob_close_table(out, t); 
	} else {
		// for all other return types return an empty object
		orange_blob_put_string(out, "result"); 
		const orange_blob_offset_t t = orange_blob_open_table(out);
		orange_blob_close_table(out, t); 
	}

	lua_pop(self->lua, 1); 	
	
	pthread_mutex_unlock(&self->lock); 
	return 0; 
}


