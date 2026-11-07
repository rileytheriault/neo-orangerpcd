/*
Developed by ESN, an Electronic Arts Inc. studio. 
Copyright (c) 2014, Electronic Arts Inc.
All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:
* Redistributions of source code must retain the above copyright
notice, this list of conditions and the following disclaimer.
* Redistributions in binary form must reproduce the above copyright
notice, this list of conditions and the following disclaimer in the
documentation and/or other materials provided with the distribution.
* Neither the name of ESN, Electronic Arts Inc. nor the
names of its contributors may be used to endorse or promote products
derived from this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL ELECTRONIC ARTS INC. BE LIABLE 
FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
(INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

Added blob parsing code: 
Copyright (C) 2016 Martin K. Schröder <mkschreder.uk@gmail.com>

Portions of code from MODP_ASCII - Ascii transformations (upper/lower, etc)
http://code.google.com/p/stringencoders/
Copyright (c) 2007	Nick Galbreath -- nickg [at] modp [dot] com. All rights reserved.

Numeric decoder derived from from TCL library
http://www.opensource.apple.com/source/tcl/tcl-14/tcl/license.terms
 * Copyright (c) 1988-1993 The Regents of the University of California.
 * Copyright (c) 1994 Sun Microsystems, Inc.
*/

#include "blobpack.h"
#include "ujson.h"

#include <stdlib.h>
#include <string.h>

#include "../utils/internal.h"

#define JSON_TRACE(...) do { } while (false)

static void Object_objectAddKey(void *prv, JSOBJ obj, JSOBJ name, JSOBJ value) {
	JSON_TRACE("new key %p %p %p\n", obj, name, value); 
	//blob_put_string(prv, name); 
}

static void Object_arrayAddItem(void *prv, JSOBJ obj, JSOBJ value) {
	JSON_TRACE("new array item \n"); 
}

static JSOBJ Object_newString(void * prv, char * start, char * end) {
	JSON_TRACE("new string %s\n", start);
	return (JSOBJ)(orange_blob_put_string_section(prv, start, end));
}

static JSOBJ Object_newTrue(void * prv) {
	JSON_TRACE("new true\n"); 
	return (JSOBJ)(orange_blob_put_bool(prv, true));
}

static JSOBJ Object_newFalse(void * prv) {
	JSON_TRACE("new false\n"); 
	return (JSOBJ)(orange_blob_put_bool(prv, false));
}

static JSOBJ Object_newNull(void * prv) {
	JSON_TRACE("new null\n"); 
	return (JSOBJ)(orange_blob_put_int(prv, 0));
}

static JSOBJ Object_newObject(void * prv) {
	JSON_TRACE("new object\n"); 
	return (JSOBJ)(orange_blob_open_table(prv));
}

static JSOBJ Object_newArray(void * prv) {
	JSON_TRACE("new array\n"); 
	return (JSOBJ)(orange_blob_open_array(prv));
}

static JSOBJ Object_newInteger(void * prv, const JSINT32 value) {
	JSON_TRACE("new int\n"); 
	return orange_blob_put_i32(prv, value);
}

static JSOBJ Object_newLong(void * prv, const JSINT64 value) {
	JSON_TRACE("new long\n");
	return orange_blob_put_i64(prv, value);
}

static JSOBJ Object_newUnsignedLong(void * prv, const JSUINT64 value) {
	JSON_TRACE("new ulong\n"); 
	return orange_blob_put_u64(prv, value);
}

static JSOBJ Object_newDouble(void * prv, double value) {
	JSON_TRACE("new double\n"); 
	return orange_blob_put_real(prv, value);
}

static void Object_releaseObject(void * prv, JSOBJ obj) {
	JSON_TRACE("close array\n"); 
	// with blobs close_table and close_array is the same function
	orange_blob_close_table(prv, (orange_blob_offset_t)(obj));
}

static void * Object_Malloc(const size_t size) {
	JSON_TRACE("alloc %lu bytes\n", size); 
	return malloc(size); 
}

static void Object_Free(void * ptr) {
	JSON_TRACE("free object\n"); 
	free(ptr); 
}

static void * Object_Realloc(void * ptr, const size_t size) {
	JSON_TRACE("Object realloc\n"); 
	return realloc(ptr, size); 
}

bool orange_blob_put_json(struct orange_blob * self, const char * json) {
	JSONObjectDecoder decoder = {
		.newString = Object_newString,
		.objectAddKey = Object_objectAddKey,
		.arrayAddItem = Object_arrayAddItem,
		.newTrue = Object_newTrue,
		.newFalse = Object_newFalse,
		.newNull = Object_newNull,
		.newObject = Object_newObject,
		.newArray = Object_newArray,
		.newInt = Object_newInteger,
		.newLong = Object_newLong,
		.newUnsignedLong = Object_newUnsignedLong,
		.newDouble = Object_newDouble,
		.releaseObject = Object_releaseObject,
		.malloc = Object_Malloc,
		.free = Object_Free,
		.realloc = Object_Realloc,
		.errorStr = 0,
		.errorOffset = 0,
		.preciseFloat = 1,
		.prv = self
	};

	JSON_DecodeObject(&decoder, json, strlen(json));

	if (decoder.errorStr) {
		ERROR("orange_blob_put_json: Json parsing failed: %s\n", decoder.errorStr);
		return false;
	}

	return true;
}

bool orange_blob_init_from_json(struct orange_blob * self, const char * json) {
	struct orange_blob b;
	orange_blob_init(&b, 0, 0);
	bool r = orange_blob_put_json(&b, json);
	if(!r) {
		orange_blob_free(&b);
		return false; 
	}
	orange_blob_init(self, 0, 0);
	const struct orange_blob_field *child;
	orange_blob_field_for_each_child(orange_blob_field_first_child(orange_blob_head(&b)), child){
		orange_blob_put_attr(self, child);
	}
	orange_blob_free(&b);
	return true; 
}

#ifdef HAVE_UNISTD_H
#include <unistd.h>
#include <fcntl.h>
bool blob_put_json_from_file(struct orange_blob *self, const char *file){
	// this is a rather simplistic approach where we just load the whole file into memory and then parse the buffer. 
	// there can probably be better ways where we parse data in place.. 
	// TODO: solve if this becomes a problem later
	size_t file_size = 0; 
	int fd = open(file, O_RDONLY); 
	if(fd < 0) return false; 
	file_size = lseek(fd, SEEK_END, 0); 
	if(file_size > 1000000UL) { close(fd); return false; }
	lseek(fd, SEEK_SET, 0); 	
	char *buffer = malloc(file_size + 1); // allocate on stack
	memset(buffer, 0, file_size + 1); 
	int ret = 0; 
	if((ret = read(fd, buffer, file_size)) > 0 && (size_t)ret != file_size){
		close(fd); 
		return false; 
	}
	close(fd); 
	ret = orange_blob_put_json(self, buffer);
	free(buffer); 
	return ret; 
}
#endif
