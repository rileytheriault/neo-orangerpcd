/** :ms-top-comment
*
* REWRITTEN BY: Riley J. Theriault (she/her)
* EMAIL: rileyjtheriault@gmail.com
*
* FILE ............... src/orange_luaobject.h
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
#pragma once

#include <utype/avl.h>
#include "../blobpack/blobpack.h"

#include "../utils/hashmap.h"
#include "../utils/internal.h"

struct orange_session; 

struct orange_luaobject {
	char * name;
	struct orange_blob signature; 
	lua_State * lua;
	pthread_mutex_t lock; 
};

int orange_luaobject_new(struct orange_luaobject * self, const char * name);
int orange_luaobject_free_state(struct orange_luaobject * self);
int orange_luaobject_delete(struct orange_luaobject * self);

int orange_luaobject_load(struct orange_luaobject * self, const char * file,  struct orange_blob * signatures);
int orange_luaobject_call(struct orange_luaobject * self, struct orange_session * ses, const char * method, const struct orange_blob_field * in, struct orange_blob * out);

