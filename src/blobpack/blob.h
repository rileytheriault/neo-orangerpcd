/*
	Copyright (C) 2010 Felix Fietkau <nbd@openwrt.org>
 	Copyright (C) 2015 Martin Schröder <mkschreder.uk@gmail.com>

	MODIFIED BY: Riley J. Theriault (she/her) in 2026
	EMAIL: rileyjtheriault@gmail.com

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/
#pragma once

#include "orange_blob.h"

/*
#include <endian.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <errno.h>
#include <assert.h>

#include "blob_field.h"

// arbitrary max size just to make sure we don't try to resize to a crazy value (should be something large yet reasonable!)
#define ORANGE_BLOB_MAX_SIZE (0x800000)
*/
/*
Blob attributes can have any of the following types. 
*/ 
/*
enum {
	BLOB_FIELD_INVALID, 
	BLOB_FIELD_BINARY, // a binary blob. We don't care about content. 
	BLOB_FIELD_STRING, // a null terminated string
	BLOB_FIELD_INT8, // an 8 bit signed/unsigned integer 
	BLOB_FIELD_INT16, // a 16 bit signed/unsigned integer
	BLOB_FIELD_INT32, // a 32 bit signed/unsigned int
	BLOB_FIELD_INT64, // a 64 bit signed/unsigned int
	BLOB_FIELD_FLOAT32, // a packed 32 bit float
	BLOB_FIELD_FLOAT64, // a packed 64 bit float
	BLOB_FIELD_ARRAY, // only unnamed elements
	BLOB_FIELD_TABLE, // only named elements
	BLOB_FIELD_ANY, // to be used only as a wildcard
	BLOB_FIELD_NULL,
	BLOB_FIELD_LAST
};

struct orange_blob {
	size_t memlen; // total length of the allocated memory area 
	void *buf; // raw buffer data
};

struct orange_blob_policy {
	const char *name; 
	int type; 
	const struct orange_blob_field *value;
}; 

//! Initializes a blob structure. Optionally takes memory area to be copied into the buffer which must represent a valid blob buf. 
//void blob_init(struct blob *buf, const char *data, size_t size);
//! Frees the memory allocated with the buffer
void orange_blob_free(struct orange_blob *buf);
//! Resets header but does not deallocate any memory.  
void orange_blob_reset(struct orange_blob *buf);
//! Resizes the buffer. Can only be used to increase size.  
bool orange_blob_resize(struct orange_blob *buf, uint32_t newsize);

#define BLOB_BUFFER_PADDING 16

int orange_blob_init(struct orange_blob * buf, const char * data, size_t size);

//! Returns pointer to header attribute (the first element) which is also raw buffer
static struct orange_blob_field * orange_blob_head(const struct orange_blob * self) {
	return (struct orange_blob_field *)(self->buf);
}

static const struct orange_blob_field * blob_head_const(const struct orange_blob * self) {
	return (const struct orange_blob_field *)(self->buf);
}

//! returns size of the whole buffer (including header element and padding)
static uint32_t orange_blob_size(const struct orange_blob * self) {
	return orange_blob_field_raw_pad_len(orange_blob_head(self));
}

#ifdef __AVR
typedef uint16_t orange_blob_offset_t;
#else
typedef void* orange_blob_offset_t;
#endif
*/
/********************************
** NESTED ELEMENTS 
********************************/
/*
//! opens an array element
orange_blob_offset_t orange_blob_open_array(struct orange_blob * buf);
//! closes an array element
void orange_blob_close_array(const struct orange_blob * buf, orange_blob_offset_t);
//! opens an table element
orange_blob_offset_t orange_blob_open_table(struct orange_blob * buf);
//! closes an table element
void orange_blob_close_table(const struct orange_blob * buf, orange_blob_offset_t);
*/
/********************************
** WRITING FUNCTIONS
********************************/

//! Write a string at the end of the buffer 
/*
struct blob_field *blob_put_u8(struct blob *buf, uint8_t val); 
struct blob_field *blob_put_u16(struct blob *buf, uint16_t val); 
struct blob_field *blob_put_u32(struct blob *buf, uint32_t val); 
struct blob_field *blob_put_u64(struct blob *buf, uint64_t val); 

#define blob_put_i8		blob_put_u8
#define blob_put_i16	blob_put_u16
#define blob_put_i32	blob_put_u32
#define blob_put_i64	blob_put_u64
*/
/*
struct orange_blob_field * orange_blob_put(struct orange_blob * buf, int id, const void * ptr, size_t length);

struct orange_blob_field * orange_blob_put_i8(struct orange_blob * buf, int8_t val);
struct orange_blob_field * orange_blob_put_u8(struct orange_blob * buf, uint8_t val);

struct orange_blob_field * orange_blob_put_i16(struct orange_blob * buf, int16_t val);
struct orange_blob_field * orange_blob_put_u16(struct orange_blob * buf, uint16_t val);

struct orange_blob_field * orange_blob_put_i32(struct orange_blob * buf, int32_t val);
struct orange_blob_field * orange_blob_put_u32(struct orange_blob * buf, uint32_t val);

struct orange_blob_field * orange_blob_put_i64(struct orange_blob * buf, int64_t val);
struct orange_blob_field * orange_blob_put_u64(struct orange_blob * buf, uint64_t val);

//! write a boolean into the buffer
struct orange_blob_field * orange_blob_put_bool(struct orange_blob * buf, bool val);

struct orange_blob_field * orange_blob_put_null(struct orange_blob * buf);

//! write a string into the buffer
struct orange_blob_field * orange_blob_put_string(struct orange_blob * buf, const char * str);

struct orange_blob_field * orange_blob_put_string_section(struct orange_blob * buf, const char * start, const char * end);

//! write binary data into the buffer
// NOTE: binary no longer supported because it is not representable in json and also because for binary data we actually need a whole new field type since we need to use size and our blob size is always padded. 
// for binary use an array with integers instead
//struct blob_field *blob_put_binary(struct blob *buf, const void *data, unsigned int size); 

//! write a number into the buffer
struct orange_blob_field * orange_blob_put_int(struct orange_blob * buf, long long val);

//! write a real into the buffer
struct orange_blob_field * orange_blob_put_real(struct orange_blob * buf, double value);

//! write a raw attribute into the buffer
struct orange_blob_field * orange_blob_put_attr(struct orange_blob * buf, const struct orange_blob_field * attr);
*/
//! print out the whole buffer 
void orange_blob_dump(const struct orange_blob *self);
